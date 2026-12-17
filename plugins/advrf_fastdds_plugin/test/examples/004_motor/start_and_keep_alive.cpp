#include "motor_common.hpp"
#include <exception>
#include <iostream>

int main(int argc, char **argv) {
    try {
        motor_examples::install_signal_handlers();
        motor_examples::Motor motor(argc, argv);
        motor.prepare();
        if (motor_examples::is_running()) motor.start();
        if (motor_examples::is_running()) motor.hold_until_interrupted();
        return 0;
    } catch (const std::exception &error) {
        std::cerr << "Motor example: " << error.what() << '\n';
        return 1;
    }
}
