cmake_minimum_required(VERSION 3.16)
project(genproject)

add_executable(genproject main.cpp)

target_compile_features(genproject PRIVATE cxx_std_17)
