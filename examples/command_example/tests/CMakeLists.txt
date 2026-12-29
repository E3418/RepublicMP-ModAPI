cmake_minimum_required(VERSION 3.15)
project(republicmp_example_tests C)
enable_testing()

add_executable(test_example test_example.c)
target_include_directories(test_example PRIVATE ../../../include)
target_link_libraries(test_example PRIVATE user32)
if(MSVC)
    target_compile_options(test_example PRIVATE /W4 /WX)
endif()

foreach(case invalid_api command tick save_registration hash thread
             save save_error malformed bad_command concurrent)
    add_test(NAME example_${case} COMMAND test_example ${case})
endforeach()
