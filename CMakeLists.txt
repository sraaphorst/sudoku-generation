cmake_minimum_required(VERSION 3.24)
project(sudoku_catalog LANGUAGES CXX)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Threads REQUIRED)

add_library(sudoku src/band.cpp src/canonical.cpp src/catalog.cpp src/enumerate.cpp src/grid.cpp)
target_include_directories(sudoku PUBLIC include)
target_compile_options(sudoku PUBLIC -Wall -Wextra -Wpedantic $<$<CONFIG:Release>:-O3 -mcpu=native>)
target_link_libraries(sudoku PUBLIC Threads::Threads)

add_executable(sudoku-catalog src/main.cpp)
target_link_libraries(sudoku-catalog PRIVATE sudoku)

enable_testing()
add_executable(sudoku-tests tests/tests.cpp)
target_link_libraries(sudoku-tests PRIVATE sudoku)
add_test(NAME sudoku-tests COMMAND sudoku-tests)

add_executable(sudoku-rectangular src/rectangular.cpp)
target_link_libraries(sudoku-rectangular PRIVATE sudoku)

add_executable(rectangular-tests tests/rectangular.cpp)
target_link_libraries(rectangular-tests PRIVATE sudoku)
add_test(NAME rectangular-tests COMMAND rectangular-tests)
