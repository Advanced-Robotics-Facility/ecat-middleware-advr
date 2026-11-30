add_executable(001_start_and_keep_alive
    001_start_and_keep_alive.cpp
)

target_compile_features(001_start_and_keep_alive PRIVATE cxx_std_17)
target_link_libraries(001_start_and_keep_alive PRIVATE
    ecat_master::ecat_master_pb
    cppzmq
    ${ZeroMQ_LIBRARY}
)
set_target_properties(001_start_and_keep_alive PROPERTIES OUTPUT_NAME "zmq_examples_001_start_and_keep_alive")

install(TARGETS 001_start_and_keep_alive RUNTIME DESTINATION bin)
