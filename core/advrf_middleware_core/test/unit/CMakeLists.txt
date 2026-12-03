include(CTest)

function(plugin_test TEST_NAME TEST_SOURCE)
    add_executable(${TEST_NAME}
        ${TEST_SOURCE}
    )

    target_link_libraries(${TEST_NAME}
        PRIVATE
            advrf_middleware_core
    )

    add_test(
        NAME ${TEST_NAME}
        COMMAND $<TARGET_FILE:${TEST_NAME}>
    )
endfunction()

plugin_test(
    001_adapters
    001_adapters/001_adapters.cpp
)


plugin_test(002_config 002_config/002_config.cpp)

target_link_libraries(002_config PRIVATE advrf_middleware_core_test_support)

plugin_test(003_watchdog 003_watchdog/003_watchdog.cpp)
plugin_test(004_subscriber_watchdog 004_subscriber_watchdog/004_subscriber_watchdog.cpp)
plugin_test(005_watchdog_warnings 005_watchdog_warnings/005_watchdog_warnings.cpp)

plugin_test(006_watchdog_actions 006_watchdog_actions/006_watchdog_actions.cpp)

plugin_test(007_execution_mode 007_execution_mode/007_execution_mode.cpp)
