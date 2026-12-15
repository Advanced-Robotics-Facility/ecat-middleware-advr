#pragma once

#include <chrono>
#include <functional>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <utility>
#include <vector>
#include "advrf_middleware_core/utils/log.hpp"

namespace advrf::middleware::watchdog {

namespace options {
enum class Repeat { Once, Periodic };
enum class OnTrigger { KeepActive, EnterFault };
}

class CommandWatchdog {
public:
    using Clock = std::chrono::steady_clock;
    struct TimeoutInfo {
        std::chrono::milliseconds timeout;
        Clock::duration elapsed;
    };
    using Callback = std::function<void(const TimeoutInfo&)>;
    enum class State { WaitingFirstMessage, Active, Fault };

    void register_action(std::chrono::milliseconds timeout, Callback callback,
                         options::Repeat repeat = options::Repeat::Once,
                         options::OnTrigger on_trigger = options::OnTrigger::KeepActive) {
        if (timeout.count() <= 0 || !callback) throw std::invalid_argument("invalid watchdog action");
        std::lock_guard<std::mutex> lock(mutex_);
        if (state_ != State::WaitingFirstMessage) throw std::logic_error("register actions before monitoring starts");
        actions_.push_back({timeout, std::move(callback), repeat, on_trigger, std::nullopt});
    }

    std::chrono::microseconds check_period() {
        std::lock_guard<std::mutex> lock(mutex_);
        if (actions_.empty()) throw std::logic_error("watchdog requires at least one action");
        auto shortest = actions_.front().timeout;
        for (const auto& action : actions_) if (action.timeout < shortest) shortest = action.timeout;
        return std::chrono::duration_cast<std::chrono::microseconds>(shortest) / 2;
    }

    State state() {
        std::lock_guard<std::mutex> lock(mutex_);
        return state_;
    }

    bool reset() {
        std::lock_guard<std::mutex> lock(mutex_);
        if (state_ != State::Fault) return false;
        state_ = State::WaitingFirstMessage;
        ++generation_;
        for (auto& action : actions_) action.last_called.reset();
        LOG_INFO("Watchdog reset: waiting for first TX command");
        return true;
    }

    template<class Push>
    bool push(Push&& forward, Clock::time_point now = Clock::now()) {
        std::lock_guard<std::mutex> lock(mutex_);
        if (state_ == State::Fault || !forward()) return false;
        if (state_ == State::WaitingFirstMessage) LOG_INFO("Watchdog armed: first TX command received");
        state_ = State::Active;
        last_ = now;
        ++generation_;
        for (auto& action : actions_) action.last_called.reset();
        return true;
    }

    void check(Clock::time_point now = Clock::now()) {
        struct PendingAction {
            Callback callback;
            bool terminal;
            std::chrono::milliseconds timeout;
            Clock::duration elapsed;
        };
        std::vector<PendingAction> pending;
        std::size_t generation;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (state_ != State::Active) return;
            generation = generation_;
            for (auto& action : actions_) {
                if (now - last_ < action.timeout ||
                    (action.last_called && (action.repeat == options::Repeat::Once || now - *action.last_called < action.timeout))) continue;
                action.last_called = now;
                pending.push_back({action.callback, action.on_trigger == options::OnTrigger::EnterFault, action.timeout, now - last_});
            }
        }
        for (auto& action : pending) {
            {
                std::lock_guard<std::mutex> lock(mutex_);
                if (state_ != State::Active || generation_ != generation) return;
                if (action.terminal) state_ = State::Fault;
            }
            LOG_DEBUG("Watchdog: timeout {} ms / current {:.3f} ms / difference {:.3f} ms",
                      action.timeout.count(),
                      std::chrono::duration<double, std::milli>(action.elapsed).count(),
                      std::chrono::duration<double, std::milli>(action.elapsed - action.timeout).count());
            action.callback({action.timeout, action.elapsed});
            if (action.terminal) return;
        }
    }

private:
    struct Action {
        std::chrono::milliseconds timeout;
        Callback callback;
        options::Repeat repeat;
        options::OnTrigger on_trigger;
        std::optional<Clock::time_point> last_called;
    };
    std::mutex mutex_;
    State state_{State::WaitingFirstMessage};
    Clock::time_point last_{};
    std::size_t generation_{0};
    std::vector<Action> actions_;
};
} // namespace advrf::middleware::watchdog
