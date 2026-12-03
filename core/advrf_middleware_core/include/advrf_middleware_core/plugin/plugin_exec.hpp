#pragma once

#include <atomic>
#include <chrono>
#include <csignal>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <stdexcept>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#ifdef __linux__
#include <pthread.h>
#endif

#include "advrf_middleware_core/adapters/adapter_base.hpp"
#include "advrf_middleware_core/utils/log.hpp"

namespace advrf::middleware::plugin
{

inline void set_thread_name(const std::string& name)
{
#ifdef __linux__
    const auto shortened = name.substr(0, 15);
    const int error = pthread_setname_np(pthread_self(), shortened.c_str());
    if (error != 0) LOG_WARN("Failed to name thread '{}': error {}", name, error);
#else
    (void)name;
#endif
}

/**
 * @brief Runs one middleware adapter in a periodic worker thread.
 *
 * The adapter is started once, then @ref advrf::middleware::adapters::AdapterBase::spin_once is called at
 * the configured period until the shared @p running flag becomes false.
 */
class Process
{
public:
    /**
     * @param name Name used in logs and as the Linux thread name (up to 15 bytes).
     * @param adapter Adapter owned and executed by this process.
     * @param period Desired execution period.
     */
    Process(std::string name,
            std::shared_ptr<advrf::middleware::adapters::AdapterBase> adapter,
            std::chrono::microseconds period = std::chrono::microseconds{10})
        : name_(std::move(name))
        , adapter_(std::move(adapter))
        , period_(period)
    {
    }

    Process(const Process&) = delete;
    Process& operator=(const Process&) = delete;

    Process(Process&&) = default;
    Process& operator=(Process&&) = default;

    ~Process()
    {
        stop();
    }

    /**
     * @brief Start the adapter and its periodic worker thread.
     *
     * @param running Shared application-running flag.
     * @return False if the adapter is null or cannot be started.
     */
    bool start(std::atomic_bool& running)
    {
        if (!adapter_)
        {
            LOG_ERROR("Adapter '{}' is null.", name_);
            return false;
        }

        if (period_.count() < 0)
        {
            LOG_ERROR("Adapter '{}' has a negative period.", name_);
            return false;
        }
        using advrf::middleware::adapters::ExecutionMode;
        const auto mode = period_.count() == 0 ? ExecutionMode::EventDriven : ExecutionMode::Periodic;
        if (!adapter_->configure_execution(mode))
        {
            LOG_ERROR("Adapter '{}' does not support {} mode.", name_,
                      mode == ExecutionMode::EventDriven ? "event-driven" : "periodic");
            return false;
        }

        if (!adapter_->start())
        {
            LOG_ERROR("Adapter '{}' failed to start.", name_);
            return false;
        }
        

        thread_ = std::thread([this, &running]
        {
            set_thread_name(name_);
            const bool periodic = period_.count() > 0;
            auto next = std::chrono::steady_clock::now();
            auto next_health = next + std::chrono::seconds(1);

            if (periodic) {
                LOG_INFO("Adapter '{}' started in periodic mode ({} Hz).",
                        name_,
                        1'000'000 / period_.count());
            } else {
                LOG_INFO("Adapter '{}' started in non-periodic mode.", name_);
            }

            while (running)
            {
                if (periodic) {
                    next += period_;
                }

                if (std::chrono::steady_clock::now() >= next_health)
                {
                    if (!adapter_->is_ok())
                    {
                        LOG_ERROR("Adapter '{}' stopped unexpectedly.", name_);
                        running = false;
                        break;
                    }
                    next_health += std::chrono::seconds(1);
                }

                adapter_->spin_once();

                if (periodic) {
                    std::this_thread::sleep_until(next);
                }
            }
        });

        return true;
    }

    /**
     * @brief Wait for the worker thread to terminate.
     *
     * The caller must first set the shared running flag to false.
     */
    void stop()
    {
        if (thread_.joinable())
            thread_.join();
    }

private:
    std::string name_;
    std::shared_ptr<advrf::middleware::adapters::AdapterBase> adapter_;
    std::chrono::microseconds period_;
    std::thread thread_;
};

} // namespace advrf::middleware::plugin

namespace advrf::middleware::plugin
{

/**
 * @brief Coordinates the lifecycle of multiple middleware adapter processes.
 *
 * Installs SIGINT and SIGTERM handlers. Receiving either signal requests all
 * registered processes to stop.
 */
class PluginExec
{
public:
    /// Install termination-signal handlers.
    PluginExec()
    {
        instance_ = this;

        std::signal(SIGINT, SignalHandler);
        std::signal(SIGTERM, SignalHandler);
    }

    ~PluginExec()
    {
        stop();
        instance_ = nullptr;
    }

    /**
     * @brief Register an adapter process before starting the application.
     */
    void register_adapter(Process process)
    {
        processes_.push_back(std::move(process));
    }

    // Register timers before start. Each timer runs in its own worker thread.
    void register_timer(std::string name, std::chrono::microseconds period, std::function<void()> callback)
    {
        if (period.count() <= 0 || !callback) throw std::invalid_argument("invalid timer");
        timers_.push_back({std::move(name), period, std::move(callback)});
    }

    void register_timer(std::chrono::microseconds period, std::function<void()> callback)
    {
        register_timer("timer", period, std::move(callback));
    }

    /**
     * @brief Start all registered processes.
     *
     * @param wait_for_exit If true, block until a termination signal or an
     *                      adapter-health failure stops the application.
     */
    void start(bool wait_for_exit = true)
    {
        LOG_INFO("Application started (Ctrl+C to exit).");

        running_ = true;

        for (auto& process : processes_)
        {
            if (!process.start(running_))
            {
                running_ = false;
                break;
            }
        }

        if (running_) {
            for (const auto& timer : timers_) {
                timer_threads_.emplace_back([this, timer] {
                    set_thread_name(timer.name);
                    std::unique_lock<std::mutex> lock(timer_mutex_);
                    while (running_) {
                        if (timer_cv_.wait_for(lock, timer.period, [this] { return !running_; })) break;
                        lock.unlock();
                        timer.callback();
                        lock.lock();
                    }
                });
            }
        }

        if (!wait_for_exit)
            return;

        while (running_)
            std::this_thread::sleep_for(std::chrono::milliseconds(100));

        stop();

        LOG_INFO("Application exited.");
    }

    /**
     * @brief Request termination and join all worker threads.
     */
    void stop()
    {
        running_ = false;
        timer_cv_.notify_all();
        for (auto& thread : timer_threads_)
            if (thread.joinable()) thread.join();
        timer_threads_.clear();

        for (auto& process : processes_)
            process.stop();
    }

private:
    static void SignalHandler(int) noexcept
    {
        if (instance_)
            instance_->running_ = false;
    }

    inline static PluginExec* instance_{nullptr};

    std::atomic_bool running_{false};
    std::vector<Process> processes_;
    struct Timer { std::string name; std::chrono::microseconds period; std::function<void()> callback; };
    std::vector<Timer> timers_;
    std::vector<std::thread> timer_threads_;
    std::mutex timer_mutex_;
    std::condition_variable timer_cv_;
};

} // namespace advrf::middleware::plugin
