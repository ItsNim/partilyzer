cmake_minimum_required(VERSION 3.24)
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(smoke_test)

# ---- Code coverage (opt-in: COVERAGE=1 idf.py build) ----
if(DEFINED ENV{COVERAGE})
    # Instrument all source files in the main component
    target_compile_options(__idf_main PRIVATE -fprofile-arcs -ftest-coverage)
    # Link gcov runtime into the final ELF
    target_link_libraries(smoke_test.elf PRIVATE --coverage)
endif()
