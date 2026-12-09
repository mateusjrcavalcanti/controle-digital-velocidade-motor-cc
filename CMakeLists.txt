cmake_minimum_required(VERSION 3.20)
project(controle_motor_firmware C)

include(CTest)

add_library(control_firmware
    firmware/bsp/bsp_stm32h723.c
    firmware/bsp/encoder.c
    firmware/bsp/usb_cdc.c
    firmware/comm/protocol.c
    firmware/control/identification.c
    firmware/control/pid_controller.c
    firmware/control/root_locus.c
    firmware/control/simulation.c
    firmware/control/tustin.c
    firmware/safety/safety_fsm.c
    firmware/safety/jobs.c
    firmware/safety/commands.c
    firmware/safety/supervisor.c
)
target_include_directories(control_firmware PUBLIC
    firmware
    firmware/bsp
    firmware/control
    firmware/safety
    firmware/comm
)
target_compile_features(control_firmware PUBLIC c_std_11)
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(control_firmware PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()

if(BUILD_TESTING)
    add_executable(control_firmware_tests firmware/tests/test_firmware.c)
    if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(control_firmware_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
    endif()
    target_link_libraries(control_firmware_tests PRIVATE control_firmware m)
    add_test(NAME control_firmware_tests COMMAND control_firmware_tests)
endif()
