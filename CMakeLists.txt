cmake_minimum_required(VERSION 3.20)

project(simulation LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(PROJECT_ROOT ${CMAKE_CURRENT_SOURCE_DIR})

set(NGSPICE_ROOT
        ${PROJECT_ROOT}/ngspice
)
if (NOT NGSPICE_ROOT)
    message(FATAL_ERROR "NGSPICE_ROOT is not set")
endif()

set(NGSPICE_INCLUDE_DIR
        ${NGSPICE_ROOT}/src/include
)
if (NOT NGSPICE_INCLUDE_DIR)
    message(FATAL_ERROR "ngspice include directory not found")
endif()
if (NOT EXISTS "${NGSPICE_INCLUDE_DIR}/ngspice/sharedspice.h")
    message(FATAL_ERROR "sharedspice.h not found in ngspice source tree")
endif()

set(NGSPICE_LIBRARY
        ${NGSPICE_ROOT}/release/src/.libs/libngspice.so.0.0.13
)
if (NOT EXISTS "${NGSPICE_LIBRARY}")
    message(FATAL_ERROR "libngspice.so not found")
endif()

add_executable(
        simulation
        Ngspicewrapper.h
        main.cpp
        Ngspicewrapper.cpp
)

target_include_directories(
        simulation
        PRIVATE
        ${NGSPICE_INCLUDE_DIR}
)

target_link_libraries(
        simulation
        PRIVATE
        ${NGSPICE_LIBRARY}
)

set_target_properties(
        simulation
        PROPERTIES
        BUILD_RPATH "${NGSPICE_ROOT}/release/src/.libs"
        INSTALL_RPATH "${NGSPICE_ROOT}/release/src/.libs"
)
