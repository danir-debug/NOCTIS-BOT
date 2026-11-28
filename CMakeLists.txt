cmake_minimum_required(VERSION 3.21)
project(NoctisBot LANGUAGES CXX)

add_library(${PROJECT_NAME} SHARED src/main.cpp)

target_compile_features(${PROJECT_NAME} PUBLIC cxx_std_20)

if (NOT DEFINED ENV{GEODE_SDK})
    message(FATAL_ERROR "Unable to find Geode SDK! Please point GEODE_SDK environment variable to the SDK.")
else()
    message(STATUS "Found Geode: $ENV{GEODE_SDK}")
endif()

add_subdirectory($ENV{GEODE_SDK} ${CMAKE_CURRENT_BINARY_DIR}/geode)

setup_geode_mod(${PROJECT_NAME})
