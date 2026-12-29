cmake_minimum_required(VERSION 3.15)
project(republicmp_example_tests C)
enable_testing()

function(example_test target source)
    add_executable(${target} ${source})
    target_include_directories(${target} PRIVATE ../../../include)
    target_link_libraries(${target} PRIVATE user32)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /WX)
    endif()
    add_test(NAME ${target}_exports COMMAND ${target} exports)
endfunction()

example_test(test_example test_example.c)
include(CheckLanguage)
check_language(CXX)
if(CMAKE_CXX_COMPILER)
    enable_language(CXX)
    example_test(test_example_cpp test_example_cpp.cpp)
endif()

foreach(case invalid_api command tick save_registration hash thread
             save save_error malformed bad_command concurrent
             send rejected offline applying utf8 reinit)
    add_test(NAME example_${case} COMMAND test_example ${case})
endforeach()
