cmake_minimum_required(VERSION 3.16)

project(fbpresentbench VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

set(DRZENGINE_LIB_DIR /home/drzoid/dev/drzengine)

# Where the binary lands. Same convention as the other benches: tools/<name>
# by default, elsewhere for a cross build so it does not overwrite the host one.
set(BENCH_OUTPUT_DIR ${CMAKE_CURRENT_SOURCE_DIR}/.. CACHE PATH "Directory for the bench binary")

# Unlike the other two benches this one has a single flavour: it measures the
# framebuffer platform, so it is always drzenginepgefb + USE_FBGPLATFORM. It
# runs on the Pi (or QEMU raspi0); on x86 it builds against the LINUX_FB
# libraries and runs on a console /dev/fb0, never under X11.
set(BUILD_PGELIB OFF)
set(BUILD_PGEFBLIB ON)
set(BUILD_FBLIB OFF)
set(BUILD_DOC OFF)
set(BUILD_TEST_APPS OFF)
add_compile_definitions(USE_FBGPLATFORM)

include_directories(
    ${DRZENGINE_LIB_DIR}/include
    ${DRZENGINE_LIB_DIR}/lib/fb/include)

add_executable(${PROJECT_NAME} main.cpp)

if(NOT TARGET drzenginepgefb)
    add_subdirectory(${DRZENGINE_LIB_DIR} ${CMAKE_BINARY_DIR}/drzengine_build)
endif()

# Measurements are meaningless against an unoptimised build.
target_compile_options(${PROJECT_NAME} PRIVATE -O2)

find_package(Threads REQUIRED)
find_package(PNG REQUIRED)
# Same link line as the app's PI_FB / BUILDROOT platforms.
target_link_libraries(${PROJECT_NAME} drzenginepgefb Threads::Threads PNG::PNG atomic dl)

set_target_properties(${PROJECT_NAME} PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${BENCH_OUTPUT_DIR}
    OUTPUT_NAME fbpresentbench)
