cmake_minimum_required(VERSION 3.15)
project(republicmp_example_mod C)
add_library(example_mod SHARED example_mod.c)
target_include_directories(example_mod PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../../include)
