# utest/

Host-native unit tests (GoogleTest + fff mocks) for `Core/Src` and `device/`. They are not part of the
firmware build and never use the ARM toolchain: the code under test is compiled with the host compiler
against stub headers.

```bash
cmake --preset UnitTest                      # = cmake -S . -B build/UnitTest -G Ninja -DBUILD_UTEST=ON
cmake --build --preset UnitTest              # target "unittests" builds every test executable
ctest --test-dir build/UnitTest/utest        # add -R Smoke or -R Deep to select a suite kind
```

The root `CMakeLists.txt` adds only this directory when `BUILD_UTEST=ON` and returns before the firmware
targets are defined. In CLion use the `UnitTest` CMake profile (it is created from `CMakePresets.json`).

## Layout

- `CMakeLists.txt`: fetches gtest and fff, sets `ROOT_DIR`, `CORE_DIR`, `DEVICE_DIR`, `DRIVERS_DIR` and
  `TESTS_DIR`, defines the mock libraries, and has one `ut_add_module_test()` per module (see
  `cmake/ut_helpers.cmake` for the arguments). The aggregate target `${PROJECT_NAME}` (`unittests`) depends on
  every test executable.
- `stubs/`: host versions of `main.h`, the CMSIS-RTOS2 / FreeRTOS headers and the STM32 HAL headers (all of
  them include `ut_hal.h`), and `ut_mocks.h/.cpp`: the fff mocks of the RTOS and HAL calls, the mock clock
  (`ut::ticks`), `ut::LoopExit`, `ut::gpioWrites`, `ut::delays` and the fixture `UtTest` (calls
  `ut::resetAll()`). `stubs/` comes first on the include path, so its `main.h` hides `Core/Inc/main.h`.
- `mocks/`: fff mocks for the vendor libraries, one pair per library. `bme_mocks.h/.cpp` (bme68x driver and
  BSEC, with `ut::resetBmeMocks()`) and `sps_mocks.h/.cpp` (SPS30 driver and Sensirion I2C HAL, with
  `ut::resetSpsMocks()`). A test links `ut_bme_mocks` or `ut_sps_mocks` through its module library, includes
  the `*_mocks.h` and calls the reset in its fixture. Do not put a vendor header in `stubs/`.
- `tests/test_<module>.cpp`: suites are named `<Module>Smoke` and `<Module>Deep`. `test_smoke.cpp` checks that
  the gtest and fff setup works.

## Rules for new tests

- Add a test with one `ut_add_module_test()` call in `CMakeLists.txt`; it joins `unittests` by itself. Relative
  `SOURCES` and `INCLUDE_DIRECTORIES` resolve against `BASE_DIRECTORY`.
- Encapsulate: a module exports only its own headers (`INCLUDE_DIRECTORIES`); a test gets another module's
  headers by linking its `*_src` library or with `TEST_INCLUDE_DIRECTORIES`. Do not add include directories to
  `ut_mocks`; it only carries the stubs, fff, `Core/Inc` and `device/include`.
- Each executable links its own copy of the firmware code, so file-scope state is not shared between
  executables. Reset what a test depends on in the fixture.
- Code with an anonymous namespace: the test `#include`s the module `.cpp` (no `SOURCES`).
  `test_control_center.cpp` does this with `Core/Src/control_center.cpp`.
- To leave a `[[noreturn]]` loop, set `ut::delayExitAt` or `ut::delayUntilExitAt` (Nth call, 1-based) and
  catch `ut::LoopExit`.
- Keep fff's own names (`X_fake`, `.custom_fake`, `RESET_FAKE`, `DECLARE_FAKE_*`, `DEFINE_FAKE_*`). Name things
  you add yourself "mock", not "fake". Use `DEFINE_FAKE_*` in one `.cpp` and `DECLARE_FAKE_*` in the header
  (the combined `FAKE_*` macro breaks when used in two files).
- Declarations in the stubs and the mocks are `extern "C"`, because `cpp_main.h` includes `main.h` inside
  `extern "C"`.
- Never disable or skip a failing test: it points at a bug that has to be fixed in the firmware.
  `ParticleDeep.BridgeLongSleepConvertsMicrosecondsToMilliseconds` and
  `Bme680Deep.BridgeLongDelayConvertsMicrosecondsToMilliseconds` fail on purpose: the two bridges pass a
  microsecond count to `pdMS_TO_TICKS`.
- Excluded: `Drivers/` (external libraries: BSEC, bme68x, SPS30, CMSIS, the HAL), `Core/Src/main.c` and the
  other CubeMX generated files, `Middlewares/` (FreeRTOS), and `device/include/logger.h` (the log macros are
  no-ops on the host because `DEBUG` is not defined).
