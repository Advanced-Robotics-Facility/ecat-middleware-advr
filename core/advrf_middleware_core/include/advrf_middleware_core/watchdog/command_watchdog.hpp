#pragma once

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <functional>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <unordered_map>
#include <vector>
#include "advrf_middleware_core/utils/log.hpp"

namespace advrf::middleware::watchdog {


class CommandWatchdog {
public:
    using Clock = std::chrono::steady_clock;
    enum class State { WaitingFirstMessage, Active, Fault };
    using Callback = std::function<void(uint32_t)>;
    CommandWatchdog() = default;

    // add a new action to the watchdog with a specified timeout and callback function
    void register_action(std::chrono::milliseconds timeout, Callback callback, bool repeat = false) {
        if (timeout.count() <= 0 || !callback) throw std::invalid_argument("invalid watchdog action");
        std::lock_guard<std::mutex> lock(mutex_);
        if (!motors_.empty()) throw std::logic_error("register actions before monitoring starts");
        callbacks_.push_back({timeout, std::move(callback), repeat});
    }

    std::chrono::microseconds check_period() {
        std::lock_guard<std::mutex> lock(mutex_);
        std::optional<std::chrono::milliseconds> shortest;
        for (const auto& action : callbacks_)
            if (!shortest || action.timeout < *shortest) shortest = action.timeout;
        if (!shortest) throw std::logic_error("watchdog requires at least one action");
        return std::chrono::duration_cast<std::chrono::microseconds>(*shortest) / 2;
    }

    void check(Clock::time_point now = Clock::now()) {
        struct PendingAction {
            Callback callback;
            uint32_t id;
            uint64_t generation;
            Clock::duration elapsed;
            std::chrono::milliseconds timeout;
        };
        std::vector<PendingAction> pending;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            for (auto& [id, entry] : motors_) {
                if (entry.state != State::Active) continue;
                for (std::size_t i = 0; i < callbacks_.size(); ++i) {
                    const auto& action = callbacks_[i];
                    auto& last = entry.callback_warnings[i];
                    if (now - entry.last >= action.timeout &&
                        (!last || (action.repeat && now - *last >= action.timeout))) {
                        last = now;
                        pending.push_back({action.callback, id, entry.generation,
                                           now - entry.last, action.timeout});
                    }
                }
            }
        }
        for (auto& action : pending) {
            {
                std::lock_guard<std::mutex> lock(mutex_);
                const auto it = motors_.find(action.id);
                if (it == motors_.end() || it->second.state != State::Active ||
                    it->second.generation != action.generation) continue;
            }
            LOG_DEBUG("Watchdog motor {}: timeout {} ms / current {:.3f} ms / difference {:.3f} ms",
                      action.id, action.timeout.count(),
                      std::chrono::duration<double, std::milli>(action.elapsed).count(),
                      std::chrono::duration<double, std::milli>(action.elapsed - action.timeout).count());
            action.callback(action.id);
        }
    }

    
    template<class Subscriber, class Service>
    void validate_connections(const Subscriber& subscriber, const Service& service) const {
        if (subscriber.watchdog().get() != this || service.watchdog().get() != this)
            throw std::invalid_argument("watchdog: subscriber and service must attach this instance");
    }

    bool started(uint32_t id) {
        std::lock_guard<std::mutex> lock(mutex_);
        Entry entry;
        entry.generation = ++generation_;
        entry.callback_warnings.resize(callbacks_.size());
        const bool inserted = motors_.emplace(id, std::move(entry)).second;
        if (inserted) LOG_DEBUG("Watchdog motor {}: START confirmed; waiting for first TX", id);
        return inserted;
    }

    std::optional<State> state(uint32_t id) {
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = motors_.find(id);
        if (it == motors_.end()) return std::nullopt;
        return it->second.state;
    }

    void fault(uint32_t id) {
        std::lock_guard<std::mutex> lock(mutex_);
        auto& entry = motors_[id];
        entry.state = State::Fault;
        entry.stop_confirmed = false;
        LOG_ERROR("Watchdog motor {}: fault latched; TX blocked", id);
    }

    // Only call after STOP was confirmed. Faults require explicit reset.
    void stopped(uint32_t id) {
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = motors_.find(id);
        if (it == motors_.end()) return;
        if (it->second.state == State::Fault) {
            it->second.stop_confirmed = true;
            LOG_DEBUG("Watchdog motor {}: STOP confirmed; fault remains latched", id);
        } else {
            motors_.erase(it);
            LOG_DEBUG("Watchdog motor {}: STOP confirmed; monitoring removed", id);
        }
    }

    bool reset(uint32_t id) {
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = motors_.find(id);
        if (it == motors_.end() || it->second.state != State::Fault || !it->second.stop_confirmed) {
            LOG_DEBUG("Watchdog motor {}: reset rejected; STOP not confirmed or no fault", id);
            return false;
        }
        motors_.erase(it);
        LOG_DEBUG("Watchdog motor {}: fault reset; explicit START required", id);
        return true;
    }

    // Serialize command forwarding with updates to the watchdog state.
    template<class Push>
    bool push(uint32_t id, Push&& forward, Clock::time_point now = Clock::now()) {
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = motors_.find(id);
        if (it != motors_.end()) {
            auto& entry = it->second;
            if (entry.state == State::Fault) return false;
            if (entry.state == State::WaitingFirstMessage)
                LOG_DEBUG("Watchdog motor {}: first TX received; monitoring active", id);
            entry.state = State::Active;
            entry.last = now;
            entry.generation = ++generation_;
            for (auto& warning : entry.callback_warnings) warning.reset();
        }

        return forward();
    }

private:
    struct Entry {
        State state{State::WaitingFirstMessage};
        Clock::time_point last{};
        uint64_t generation{0};
        std::vector<std::optional<Clock::time_point>> callback_warnings;
        bool stop_confirmed{false};
    };
    struct RegisteredCallback { std::chrono::milliseconds timeout; Callback callback; bool repeat; };
    std::vector<RegisteredCallback> callbacks_;
    std::mutex mutex_;
    uint64_t generation_{0};
    std::unordered_map<uint32_t, Entry> motors_;
};
} // namespace advrf::middleware::watchdog
