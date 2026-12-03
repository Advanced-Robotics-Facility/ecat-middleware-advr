
add_executable(004_config_qos 004_config_qos/004_config_qos.cpp)
target_link_libraries(004_config_qos PRIVATE advrf_fastdds_plugin)
add_test(NAME 004_config_qos COMMAND $<TARGET_FILE:004_config_qos>)

target_link_libraries(004_config_qos PRIVATE advrf_middleware_core_test_support)

add_executable(005_waitset 005_waitset/005_waitset.cpp)
target_link_libraries(005_waitset PRIVATE advrf_fastdds_plugin)
add_test(NAME 005_waitset COMMAND $<TARGET_FILE:005_waitset>)

add_executable(006_service_waitset 006_service_waitset/006_service_waitset.cpp)
target_link_libraries(006_service_waitset PRIVATE advrf_fastdds_plugin)
add_test(NAME 006_service_waitset COMMAND $<TARGET_FILE:006_service_waitset>)
