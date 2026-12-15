cmake_minimum_required(VERSION 3.16)

project(advrf_middleware_core
    VERSION 0.1.0
    LANGUAGES CXX
)

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

set(ADVRF_LOG_LEVEL "INFO" CACHE STRING "Minimum middleware log level")
set_property(CACHE ADVRF_LOG_LEVEL PROPERTY STRINGS TRACE DEBUG INFO WARN ERROR CRITICAL OFF)
if(NOT ADVRF_LOG_LEVEL MATCHES "^(TRACE|DEBUG|INFO|WARN|ERROR|CRITICAL|OFF)$")
    message(FATAL_ERROR "ADVRF_LOG_LEVEL must be TRACE, DEBUG, INFO, WARN, ERROR, CRITICAL or OFF")
endif()

find_package(ecat_master REQUIRED COMPONENTS ecat_core)
find_package(spdlog REQUIRED)
find_package(yaml-cpp REQUIRED)
find_library(ZeroMQ_LIBRARY NAMES zmq REQUIRED)
# find_package(ecat_master REQUIRED COMPONENTS ecat_master_pb)

add_library(advrf_middleware_core SHARED
    src/core.cpp
)

target_compile_features(advrf_middleware_core
    PUBLIC
        cxx_std_17
)
target_compile_definitions(advrf_middleware_core PUBLIC SPDLOG_ACTIVE_LEVEL=SPDLOG_LEVEL_${ADVRF_LOG_LEVEL})

get_target_property(ECAT_CORE_INCLUDE_DIRS
    ecat_master::ecat_core
    INTERFACE_INCLUDE_DIRECTORIES
)

target_include_directories(advrf_middleware_core
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
        ${ECAT_CORE_INCLUDE_DIRS}
)

target_link_libraries(advrf_middleware_core
    PUBLIC
        ecat_master::ecat_master_pb
        spdlog::spdlog
        yaml-cpp::yaml-cpp       
        ${ZeroMQ_LIBRARY} 
)

# Shared test headers are available to separately built plugin test packages.
add_library(advrf_middleware_core_test_support INTERFACE)
target_link_libraries(advrf_middleware_core_test_support INTERFACE advrf_middleware_core)
target_include_directories(advrf_middleware_core_test_support INTERFACE
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/test/include>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
)
install(TARGETS advrf_middleware_core_test_support
    EXPORT advrf_middleware_coreTargets
)
install(DIRECTORY test/include/ DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})

install(
    TARGETS advrf_middleware_core
    EXPORT advrf_middleware_coreTargets
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    INCLUDES DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
)

install(
    DIRECTORY
        ${CMAKE_CURRENT_SOURCE_DIR}/include/
    DESTINATION
        ${CMAKE_INSTALL_INCLUDEDIR}
)

install(
    EXPORT advrf_middleware_coreTargets
    FILE advrf_middleware_coreTargets.cmake
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/${PROJECT_NAME}
)

configure_package_config_file(
    ${CMAKE_CURRENT_SOURCE_DIR}/cmake/advrf_middleware_coreConfig.cmake.in
    ${CMAKE_CURRENT_BINARY_DIR}/advrf_middleware_coreConfig.cmake
    INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/${PROJECT_NAME}
)

write_basic_package_version_file(
    ${CMAKE_CURRENT_BINARY_DIR}/advrf_middleware_coreConfigVersion.cmake
    VERSION ${PROJECT_VERSION}
    COMPATIBILITY SameMajorVersion
)

install(
    FILES
        ${CMAKE_CURRENT_BINARY_DIR}/advrf_middleware_coreConfig.cmake
        ${CMAKE_CURRENT_BINARY_DIR}/advrf_middleware_coreConfigVersion.cmake
    DESTINATION
        ${CMAKE_INSTALL_LIBDIR}/cmake/${PROJECT_NAME}
)

option(BUILD_TESTING "Build unit tests" ON)

if(BUILD_TESTING)
    enable_testing()
    add_subdirectory(test/unit)    
endif()
