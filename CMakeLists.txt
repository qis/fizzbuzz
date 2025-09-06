cmake_minimum_required(VERSION 3.31 FATAL_ERROR)
project(fizzbuzz DESCRIPTION "FizzBuzz" VERSION 0.1.0 LANGUAGES CXX)

add_executable(fizzbuzz src/main.cpp src/main.manifest)
target_precompile_headers(fizzbuzz PRIVATE src/main.hpp)

if(MSVC AND NOT CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
  target_compile_options(fizzbuzz PUBLIC /std:c++latest)
else()
  target_compile_features(fizzbuzz PUBLIC cxx_std_26)
endif()

if(WIN32)
  target_compile_definitions(fizzbuzz PUBLIC
    NOMINMAX WIN32_LEAN_AND_MEAN WINVER=0x0601 _WIN32_WINNT=0x0601)
endif()
