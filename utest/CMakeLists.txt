cmake_minimum_required(VERSION 3.20)
project(unittests LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)

include(FetchContent)
FetchContent_Declare(googletest GIT_REPOSITORY https://github.com/google/googletest.git GIT_TAG v1.15.2)
# fff is header-only: SOURCE_SUBDIR points at nothing so its own CMakeLists (and bundled old gtest) is not added
FetchContent_Declare(fff GIT_REPOSITORY https://github.com/meekrosoft/fff.git GIT_TAG v1.1 SOURCE_SUBDIR none)
set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googletest fff)
# fff's repo root also holds an old gtest/ copy, so expose only fff.h
file(COPY ${fff_SOURCE_DIR}/fff.h DESTINATION ${CMAKE_BINARY_DIR}/fff_include)

enable_testing()
include(GoogleTest)

set(ROOT_DIR ${CMAKE_CURRENT_LIST_DIR}/..)
cmake_path(NORMAL_PATH ROOT_DIR)
set(CORE_DIR ${ROOT_DIR}/Core)
set(DEVICE_DIR ${ROOT_DIR}/device)
set(DRIVERS_DIR ${ROOT_DIR}/Drivers)
set(TESTS_DIR ${CMAKE_CURRENT_LIST_DIR}/tests)

include(${CMAKE_CURRENT_LIST_DIR}/cmake/ut_helpers.cmake)

# ---------------------------------------------------------------------------
# Mocks. stubs/ comes first in the include path so its main.h and the cmsis/FreeRTOS
# headers shadow the real ones in Core/Inc.
# ---------------------------------------------------------------------------
# RTOS and HAL
add_library(ut_mocks STATIC stubs/ut_mocks.cpp)
target_include_directories(ut_mocks PUBLIC
    ${CMAKE_CURRENT_LIST_DIR}/stubs
    ${CMAKE_BINARY_DIR}/fff_include
    ${CORE_DIR}/Inc
    ${DEVICE_DIR}/include)
target_link_libraries(ut_mocks PUBLIC GTest::gtest)

# BME68x driver and BSEC library, plus the BSEC IAQ config blob the task loads
add_library(ut_bme_mocks STATIC
    mocks/bme_mocks.cpp
    ${DRIVERS_DIR}/BSEC/2.6.1.0/config/bme680_iaq_33v_3s_4d/bsec_iaq.c)
target_include_directories(ut_bme_mocks PUBLIC
    ${CMAKE_CURRENT_LIST_DIR}/mocks
    ${DRIVERS_DIR}/BME68x/4.4.8
    ${DRIVERS_DIR}/BSEC/2.6.1.0/inc
    ${DRIVERS_DIR}/BSEC/2.6.1.0/config/bme680_iaq_33v_3s_4d)
target_link_libraries(ut_bme_mocks PUBLIC ut_mocks)

# SPS30 driver and Sensirion I2C HAL
add_library(ut_sps_mocks STATIC mocks/sps_mocks.cpp)
target_include_directories(ut_sps_mocks PUBLIC
    ${CMAKE_CURRENT_LIST_DIR}/mocks
    ${DRIVERS_DIR}/SPS30)
target_link_libraries(ut_sps_mocks PUBLIC ut_mocks)

# ---------------------------------------------------------------------------
# Unit tests. Test suites are named <Module>Smoke or <Module>Deep, so
#   ctest -R Smoke      runs the smoke tests only
#   ctest -R Deep       runs the in-depth tests only
# ut_add_module_test() builds the firmware sources of a module into <name>_src and links
# the test executable <name> against it (see cmake/ut_helpers.cmake).
# ---------------------------------------------------------------------------
ut_add_module_test(ut_smoke
    TEST_SOURCES ${CMAKE_CURRENT_LIST_DIR}/test_smoke.cpp)

ut_add_module_test(ut_event_data
    TEST_SOURCES ${TESTS_DIR}/test_event_data.cpp)

ut_add_module_test(ut_base_device_task
    BASE_DIRECTORY ${CORE_DIR}
    SOURCES        Src/base_device_task.cpp
    TEST_SOURCES   ${TESTS_DIR}/test_base_device_task.cpp)

ut_add_module_test(ut_rtc
    BASE_DIRECTORY      ${DEVICE_DIR}/rtc
    SOURCES             src/task_rtc.cpp
    INCLUDE_DIRECTORIES inc
    TEST_SOURCES        ${TESTS_DIR}/test_rtc.cpp)

ut_add_module_test(ut_fanmotor
    BASE_DIRECTORY      ${DEVICE_DIR}/fanmotor
    SOURCES             src/task_fanctrl.cpp
    INCLUDE_DIRECTORIES inc
    TEST_SOURCES        ${TESTS_DIR}/test_fanmotor.cpp)

ut_add_module_test(ut_mq131
    BASE_DIRECTORY      ${DEVICE_DIR}/o3sensor
    SOURCES             src/task_mq131.cpp
    INCLUDE_DIRECTORIES inc
    LINK_LIBRARIES      ut_base_device_task_src
    TEST_SOURCES        ${TESTS_DIR}/test_mq131.cpp)

ut_add_module_test(ut_mics4514
    BASE_DIRECTORY      ${DEVICE_DIR}/co1no2
    SOURCES             src/task_mics4514.cpp
    INCLUDE_DIRECTORIES inc
    LINK_LIBRARIES      ut_base_device_task_src
    TEST_SOURCES        ${TESTS_DIR}/test_mics4514.cpp)

ut_add_module_test(ut_particle
    BASE_DIRECTORY      ${DEVICE_DIR}/particle
    SOURCES             src/task_particle.cpp src/bridge_particle.cpp
    INCLUDE_DIRECTORIES inc
    LINK_LIBRARIES      ut_base_device_task_src ut_sps_mocks
    TEST_SOURCES        ${TESTS_DIR}/test_particle.cpp)

ut_add_module_test(ut_bme680
    BASE_DIRECTORY      ${DEVICE_DIR}/bme68x
    SOURCES             src/task_bme680.cpp src/bridge_bme680.cpp
    INCLUDE_DIRECTORIES inc
    LINK_LIBRARIES      ut_base_device_task_src ut_bme_mocks
    TEST_SOURCES        ${TESTS_DIR}/test_bme680.cpp)

# test_control_center.cpp includes Core/Src/control_center.cpp itself: its logic is in an
# anonymous namespace, so there is no library to link.
ut_add_module_test(ut_control_center
    TEST_SOURCES             ${TESTS_DIR}/test_control_center.cpp
    TEST_INCLUDE_DIRECTORIES ${CORE_DIR}/Src ${DEVICE_DIR}/fanmotor/inc)

# Start-up and task trampolines: every device module is linked in, on top of the HAL and vendor mocks.
ut_add_module_test(ut_cpp_main
    BASE_DIRECTORY ${CORE_DIR}
    SOURCES        Src/cpp_main.cpp
    LINK_LIBRARIES ut_bme680_src ut_mq131_src ut_particle_src
                   ut_mics4514_src ut_fanmotor_src ut_rtc_src
    TEST_SOURCES   ${TESTS_DIR}/test_cpp_main.cpp)

# One target that builds every unit test executable above: cmake --build build/UnitTest --target unittests
get_property(UT_TEST_TARGETS GLOBAL PROPERTY UT_TEST_TARGETS)
add_custom_target(${PROJECT_NAME} DEPENDS ${UT_TEST_TARGETS})
