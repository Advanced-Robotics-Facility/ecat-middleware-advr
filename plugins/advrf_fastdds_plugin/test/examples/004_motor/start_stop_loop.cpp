#include "motor_common.hpp"
#include <exception>
#include <iostream>

int main(int argc, char **argv) {
    try {
        motor_examples::install_signal_handlers();
        motor_examples::Motor motor(argc, argv);
        motor.prepare();
        unsigned cycles = 0;
        while (motor_examples::is_running()) {
            motor.start();
            if (!motor_examples::is_running()) break;
            motor.hold_for_duration();
            if (!motor_examples::is_running()) break;
            motor.stop();
            std::cout << "STOP acknowledged; completed cycles: " << ++cycles << '\n';
            motor.pause_before_restart();
        }
        return 0;
    } catch (const std::exception &error) {
        std::cerr << "Motor example: " << error.what() << '\n';
        return 1;
    }
}
