cmake_minimum_required(VERSION 3.25)
project(matching_engine LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(project_warnings INTERFACE)
target_compile_options(project_warnings INTERFACE
        -Wall -Wextra -Wpedantic -Wconversion)

add_library(lob src/order_book.cpp)
target_include_directories(lob PUBLIC include)
target_link_libraries(lob PRIVATE project_warnings)

include(FetchContent)
FetchContent_Declare(googletest
        GIT_REPOSITORY https://github.com/google/googletest.git
        GIT_TAG        v1.18.0
        GIT_SHALLOW    TRUE)
FetchContent_MakeAvailable(googletest)

enable_testing()
include(GoogleTest)

add_executable(unit_tests
        tests/smoke_test.cpp
        tests/order_book_test.cpp)
target_link_libraries(unit_tests PRIVATE lob project_warnings GTest::gtest_main)
gtest_discover_tests(unit_tests)

# Compares the real book with a slow reference book on random orders.
add_executable(random_tests tests/random_test.cpp)
target_link_libraries(random_tests PRIVATE lob project_warnings GTest::gtest_main)
gtest_discover_tests(random_tests)

# Measures speed. The test only checks that it runs and does the right work.
string(TOUPPER "${CMAKE_BUILD_TYPE}" build_type)
add_executable(benchmark bench/benchmark.cpp)
target_link_libraries(benchmark PRIVATE lob project_warnings)
target_compile_definitions(benchmark PRIVATE
        BENCH_FLAGS="${CMAKE_CXX_FLAGS} ${CMAKE_CXX_FLAGS_${build_type}}")
add_test(NAME benchmark_runs COMMAND benchmark check)