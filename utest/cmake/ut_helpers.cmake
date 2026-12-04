# ut_add_module_test(<name>
#     [BASE_DIRECTORY <dir>]                 relative SOURCES / INCLUDE_DIRECTORIES resolve against it
#     [SOURCES <file>...]                    firmware sources under test, built into the library <name>_src
#     [INCLUDE_DIRECTORIES <dir>...]         include directories <name>_src exports (PUBLIC)
#     [LINK_LIBRARIES <target>...]           libraries <name>_src needs: other *_src or mock libraries (PUBLIC)
#     TEST_SOURCES <file>...                 test sources of the executable <name>
#     [TEST_INCLUDE_DIRECTORIES <dir>...])   include directories for the test executable only
#
# Creates the static library <name>_src (when SOURCES is given) and the gtest executable <name>, and
# registers its tests with ctest. Every executable links its own copy of the library, so the
# file-scope state of the firmware code is not shared between test executables.
function(ut_add_module_test name)
    cmake_parse_arguments(ARG
        ""
        "BASE_DIRECTORY"
        "SOURCES;INCLUDE_DIRECTORIES;LINK_LIBRARIES;TEST_SOURCES;TEST_INCLUDE_DIRECTORIES"
        ${ARGN})
    if(NOT ARG_TEST_SOURCES)
        message(FATAL_ERROR "ut_add_module_test(${name}): TEST_SOURCES is required")
    endif()
    if(NOT ARG_BASE_DIRECTORY)
        set(ARG_BASE_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")
    endif()

    # relative paths resolve against BASE_DIRECTORY, absolute ones stay as given
    set(sources "")
    foreach(file IN LISTS ARG_SOURCES)
        cmake_path(ABSOLUTE_PATH file BASE_DIRECTORY "${ARG_BASE_DIRECTORY}" NORMALIZE)
        list(APPEND sources "${file}")
    endforeach()
    set(include_directories "")
    foreach(dir IN LISTS ARG_INCLUDE_DIRECTORIES)
        cmake_path(ABSOLUTE_PATH dir BASE_DIRECTORY "${ARG_BASE_DIRECTORY}" NORMALIZE)
        list(APPEND include_directories "${dir}")
    endforeach()

    if(sources)
        add_library(${name}_src STATIC ${sources})
        if(include_directories)
            target_include_directories(${name}_src PUBLIC ${include_directories})
        endif()
        target_link_libraries(${name}_src PUBLIC ut_mocks ${ARG_LINK_LIBRARIES})
    endif()

    add_executable(${name} ${ARG_TEST_SOURCES})
    if(ARG_TEST_INCLUDE_DIRECTORIES)
        target_include_directories(${name} PRIVATE ${ARG_TEST_INCLUDE_DIRECTORIES})
    endif()
    if(sources)
        target_link_libraries(${name} PRIVATE ${name}_src)
    endif()
    target_link_libraries(${name} PRIVATE ut_mocks GTest::gtest_main)
    gtest_discover_tests(${name})
    set_property(GLOBAL APPEND PROPERTY UT_TEST_TARGETS ${name})
endfunction()
