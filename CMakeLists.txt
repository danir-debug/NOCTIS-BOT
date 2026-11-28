cmake_minimum_required(VERSION 3.21)
project(NOCTIS_BOT VERSION 2.0.0)

add_library(${PROJECT_NAME} SHARED
    src/main.cpp
)

# Point GEODE_SDK at your local Geode SDK 5.11.2 installation.
if (NOT DEFINED GEODE_SDK)
    message(FATAL_ERROR "GEODE_SDK is not set. Configure with -DGEODE_SDK=<path-to-Geode-SDK>.")
endif()

add_subdirectory(${GEODE_SDK} ${CMAKE_CURRENT_BINARY_DIR}/geode)

setup_geode_mod(${PROJECT_NAME})
