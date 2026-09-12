cmake_minimum_required(VERSION 3.16)

project(widgetbench VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

set(DRZENGINE_LIB_DIR /home/drzoid/dev/drzengine)
set(VANASSISTANT_SRC_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../../src)

# The application's own sources, minus its main(). This is the whole point of
# the tool: it measures the pages and widgets VanAssistantApp::Setup() builds,
# rather than a copy of them that would drift out of step with the app.
file(GLOB APP_SOURCES ${VANASSISTANT_SRC_DIR}/vanassistant/*.cpp)

# Headless by design: PGE creates its window in Start(), which this tool never
# calls, so there is no PLATFORM/BACKEND matrix here.
set(BUILD_PGELIB ON)
set(BUILD_PGEFBLIB OFF)
set(BUILD_FBLIB OFF)
set(BUILD_DOC OFF)
set(BUILD_TEST_APPS OFF)

include_directories(
    ${DRZENGINE_LIB_DIR}/include
    ${DRZENGINE_LIB_DIR}/lib/fb/include
    ${VANASSISTANT_SRC_DIR}
    ${VANASSISTANT_SRC_DIR}/vanassistant)

add_executable(${PROJECT_NAME} main.cpp ${APP_SOURCES})

# Guarded so this builds both standalone and as a subdirectory of tools/,
# where the other tools already pull drzengine into the same binary directory.
if(NOT TARGET drzenginepge)
    add_subdirectory(${DRZENGINE_LIB_DIR} ${CMAKE_BINARY_DIR}/drzengine_build)
endif()

# Measurements are meaningless against an unoptimised build.
target_compile_options(${PROJECT_NAME} PRIVATE -O2)

target_link_libraries(${PROJECT_NAME} drzenginepge)

set(OpenGL_GL_PREFERENCE LEGACY)
find_package(OpenGL REQUIRED)
find_package(X11 REQUIRED)
find_package(Threads REQUIRED)
find_package(PNG REQUIRED)
target_link_libraries(${PROJECT_NAME} OpenGL::GL X11::X11 Threads::Threads PNG::PNG dl)

set_target_properties(${PROJECT_NAME} PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/..
    OUTPUT_NAME widgetbench)
