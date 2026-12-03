#pragma once

namespace advrf::middleware::adapters {

enum class ExecutionMode { Periodic, EventDriven };

/**
 * @brief Common lifecycle interface for middleware adapters.
 */
class AdapterBase {
    public:
        virtual ~AdapterBase() = default;

        virtual bool configure_execution(ExecutionMode mode) { return mode == ExecutionMode::Periodic; }

        /// Connect and initialize the adapter.
        virtual bool start() = 0;

        /// Process one middleware cycle.
        virtual void spin_once() = 0;

        /// Check whether the adapter connection is usable.
        virtual bool is_ok() const = 0;

        /// Release adapter resources and disconnect.
        virtual void close() = 0;
};

}
