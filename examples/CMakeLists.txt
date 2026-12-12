cmake_minimum_required(VERSION 3.15)
project(ProgressBar LANGUAGES CXX)

# Test the installed package in a separate build with no source include path.
option(PROGRESSBAR_TEST_INSTALL "Build only the test for an installed package" OFF)
if(PROGRESSBAR_TEST_INSTALL)
    find_package(ProgressBar CONFIG REQUIRED)
    add_executable(consumer tests/consumer/main.cc tests/consumer/worker.cc)
    target_link_libraries(consumer PRIVATE ProgressBar::ProgressBar)
    enable_testing()
    add_test(NAME installed_header COMMAND consumer)
    return()
endif()

include(GNUInstallDirs)
get_filename_component(progressbar_include "${CMAKE_CURRENT_SOURCE_DIR}/../include" ABSOLUTE)
option(PROGRESSBAR_DISABLE_PROFILING "Remove profiling support from the library" OFF)

add_library(ProgressBar INTERFACE)
add_library(ProgressBar::ProgressBar ALIAS ProgressBar)
target_compile_features(ProgressBar INTERFACE cxx_std_17)
target_include_directories(ProgressBar INTERFACE
    "$<BUILD_INTERFACE:${progressbar_include}>"
    "$<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>"
)
if(PROGRESSBAR_DISABLE_PROFILING)
    target_compile_definitions(ProgressBar INTERFACE PROGRESSBAR_DISABLE_PROFILING)
endif()

# A parent project needs only the library target.
if(NOT CMAKE_CURRENT_SOURCE_DIR STREQUAL CMAKE_SOURCE_DIR)
    return()
endif()

install(TARGETS ProgressBar EXPORT ProgressBarTargets)
install(FILES "${progressbar_include}/ProgressBar.h" "${progressbar_include}/progressbar.config" DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}")
install(FILES "../LICENSE" DESTINATION "${CMAKE_INSTALL_DATADIR}/licenses/ProgressBar")
install(EXPORT ProgressBarTargets FILE ProgressBarConfig.cmake NAMESPACE ProgressBar:: DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/ProgressBar")

include(CTest)
option(PROGRESSBAR_BUILD_EXAMPLES "Build the loop, input stream and profiling examples" ON)
option(PROGRESSBAR_BUILD_ROOT_EXAMPLE "Build the standalone CERN ROOT example" OFF)
option(PROGRESSBAR_BUILD_BENCHMARKS "Build the progress reporting benchmark" ON)

if(PROGRESSBAR_BUILD_EXAMPLES)
    add_executable(progressbar_example main.cc)
    target_link_libraries(progressbar_example PRIVATE ProgressBar::ProgressBar)
    add_executable(progressbar_stream stream.cc)
    target_link_libraries(progressbar_stream PRIVATE ProgressBar::ProgressBar)
    add_executable(progressbar_profiling profiling.cc)
    target_link_libraries(progressbar_profiling PRIVATE ProgressBar::ProgressBar)
endif()

if(PROGRESSBAR_BUILD_ROOT_EXAMPLE)
    find_package(ROOT REQUIRED COMPONENTS Tree)
    add_executable(progressbar_root_loop root_loop.cc)
    target_link_libraries(progressbar_root_loop PRIVATE ProgressBar::ProgressBar ROOT::Tree)
endif()

if(PROGRESSBAR_BUILD_BENCHMARKS)
    add_executable(progressbar_benchmark benchmarks/benchmark.cc)
    target_link_libraries(progressbar_benchmark PRIVATE ProgressBar::ProgressBar)
endif()

if(BUILD_TESTING)
    foreach(test_name IN ITEMS test_options test_display test_progress test_timing)
        add_executable(${test_name} tests/${test_name}.cc)
        target_link_libraries(${test_name} PRIVATE ProgressBar::ProgressBar)
        set(test_dir "${CMAKE_CURRENT_BINARY_DIR}/test-work/${test_name}")
        file(MAKE_DIRECTORY "${test_dir}")
        add_test(NAME ${test_name}
            COMMAND "${CMAKE_COMMAND}" -E env --unset=LIBPROGRESSBAR_CONFIG "$<TARGET_FILE:${test_name}>"
            WORKING_DIRECTORY "${test_dir}"
        )
    endforeach()

    find_package(Python3 3.9 QUIET COMPONENTS Interpreter)
    if(Python3_Interpreter_FOUND AND TARGET progressbar_profiling)
        add_test(NAME test_profiling_example COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/profiling_example.py"
            "$<TARGET_FILE:progressbar_profiling>" "$<BOOL:${PROGRESSBAR_DISABLE_PROFILING}>")
    endif()

    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        find_program(TMUX_EXECUTABLE tmux)
        if(Python3_Interpreter_FOUND AND TMUX_EXECUTABLE)
            add_test(NAME test_resize COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/resize_terminal.py")
            set_tests_properties(test_resize PROPERTIES TIMEOUT 60
                ENVIRONMENT "CXX=${CMAKE_CXX_COMPILER};PROGRESSBAR_DISABLE_PROFILING=${PROGRESSBAR_DISABLE_PROFILING}")
        endif()
    endif()
endif()
