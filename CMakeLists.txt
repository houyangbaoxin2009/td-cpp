cmake_minimum_required(VERSION 3.16)
project(td-cpp LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(td STATIC src/td.cpp)
target_include_directories(td PUBLIC include)
target_compile_options(td PRIVATE -Wall -Wextra -Wpedantic)

enable_testing()
add_executable(td_tests tests/td_tests.cpp)
target_link_libraries(td_tests PRIVATE td)
add_test(NAME td_tests COMMAND td_tests)
