cmake_minimum_required(VERSION 3.22)
seT(CMAKE_BUILD_TYPE "Debug" CACHE STRING "debugmode" FORCE)
#
# This file is generated only once,
# and is not re-generated if converter is called multiple times.
#
# User is free to modify the file as much as necessary
#

# Setup compiler settings
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS ON)


# Define the build type
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE "Debug")
endif()

# Set the project name
set(CMAKE_PROJECT_NAME clearair)

# Enable compile command to ease indexing with e.g. clangd
set(CMAKE_EXPORT_COMPILE_COMMANDS TRUE)

# Core project settings
project(${CMAKE_PROJECT_NAME})
message("Build type: " ${CMAKE_BUILD_TYPE})
# Host unit tests (preset UnitTest): build only utest, skip the firmware
option(BUILD_UTEST "Build host unit tests only" OFF)
if(BUILD_UTEST)
    add_subdirectory(utest)
    return()
endif()
#find_package(GTest REQUIRED)
#target_include_directories(tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../third_party)
#target_link_libraries(tests PRIVATE GTest::gtest_main)
#include(FetchContent)
#FetchContent_Declare(fff GIT_REPOSITORY https://github.com/meekrosoft/fff.git GIT_TAG v1.1)
#FetchContent_MakeAvailable(fff)
#target_include_directories(tests PRIVATE ${fff_SOURCE_DIR})


# Enable CMake support for ASM and C languages
enable_language(C CXX ASM)

# Create an executable object type
add_executable(${CMAKE_PROJECT_NAME})
# Support of FMT lib - using std::format is heavy and not recommended for embedded
IF (${CMAKE_BUILD_TYPE} STREQUAL "Debug")
    ADD_COMPILE_DEFINITIONS(FMT_HEADER_ONLY FMT_USE_EXCEPTION=0 FMT_USE_RTTI=0 FMT_USE_LOCALE=0)
    include(FetchContent)
    FetchContent_Declare(
            fmtlib
            URL https://github.com/fmtlib/fmt/archive/refs/tags/12.2.0.tar.gz
            DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    )
    FetchContent_MakeAvailable( fmtlib)
    include_directories(
            ${FMT_SOURCE_DIR}/include
    )
ENDIF (${CMAKE_BUILD_TYPE} STREQUAL "Debug")

target_link_options(${CMAKE_PROJECT_NAME} PRIVATE -u _printf_float)
# Add STM32CubeMX generated sources
add_subdirectory(cmake/stm32cubemx)
add_subdirectory(cmake/stm32bsec2bme)
add_subdirectory(cmake/stm32sps30)

# Link directories setup
target_link_directories(${CMAKE_PROJECT_NAME} PRIVATE
)

# Add sources to executable
target_sources(${CMAKE_PROJECT_NAME} PRIVATE
    # Add user sources here
        Core/Src/cpp_main.cpp
        Core/Src/base_device_task.cpp
        Core/Src/control_center.cpp
)

# Add include paths
target_include_directories(${CMAKE_PROJECT_NAME} PRIVATE
        PUBLIC ${FMT_SOURCE_DIR}/include
    # Add user defined include paths
)

# Add project symbols (macros)
target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE
    # Add user defined symbols
)

# Remove wrong libob.a library dependency when using cpp files
list(REMOVE_ITEM CMAKE_C_IMPLICIT_LINK_LIBRARIES ob)
target_link_libraries(${CMAKE_PROJECT_NAME}
        stm32cubemx
)

ADD_SUBDIRECTORY(device/bme68x)
ADD_SUBDIRECTORY(device/o3sensor)
ADD_SUBDIRECTORY(device/particle)
ADD_SUBDIRECTORY(device/co1no2)
ADD_SUBDIRECTORY(device/fanmotor)
ADD_SUBDIRECTORY(device/rtc)
# Add linked libraries
