add_library(004_fast_motor_common STATIC motor_common.cpp)
target_compile_features(004_fast_motor_common PUBLIC cxx_std_17)
target_link_libraries(004_fast_motor_common PRIVATE advrf_fastdds_plugin yaml-cpp::yaml-cpp)

add_executable(004_start_and_keep_alive start_and_keep_alive.cpp)
add_executable(004_start_stop_loop start_stop_loop.cpp)

foreach(example IN ITEMS 004_start_and_keep_alive 004_start_stop_loop)
    target_link_libraries(${example} PRIVATE 004_fast_motor_common)
    install(TARGETS ${example} RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
endforeach()
