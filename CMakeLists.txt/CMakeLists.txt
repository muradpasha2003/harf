cmake_minimum_required(VERSION 3.13)
project(harf C)

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)

add_library(harf STATIC
    src/harf.c
    src/harf_tables.c
)
target_include_directories(harf PUBLIC src)
target_compile_options(harf PRIVATE -Wall -Wextra -Wpedantic -Werror)

add_executable(harf_tests tests/run_tests.c)
target_link_libraries(harf_tests PRIVATE harf)
target_compile_options(harf_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)

add_executable(harf_demo examples/demo.c)
target_link_libraries(harf_demo PRIVATE harf)

enable_testing()
add_test(NAME corpus COMMAND harf_tests ${CMAKE_CURRENT_SOURCE_DIR}/tests/corpus)
