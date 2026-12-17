#pragma once

#include <memory>

namespace motor_examples {

// Shared DDS connection and operations used by both motor examples.
class Motor {
public:
    Motor(int argc, char **argv);
    ~Motor();
    Motor(const Motor &) = delete;
    Motor &operator=(const Motor &) = delete;

    void prepare();
    void start();
    void hold_until_interrupted();
    void hold_for_duration();
    void stop();
    void pause_before_restart();

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

bool is_running();
void install_signal_handlers();

} // namespace motor_examples
