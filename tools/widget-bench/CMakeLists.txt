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

# The bench never calls Start(), so it never opens a window or a device and
# either flavour of the engine will do. BENCH_FB=ON links drzenginepgefb --
# the framebuffer flavour the Pi runs -- and needs no X11/GL: it is the one to
# cross-compile against the Buildroot sysroot (or the Pi's) so the numbers
# come from the exact 2D/3D code the app executes on target. Same engine
# sources either way; only the platform glue behind Start() differs.
option(BENCH_FB "Link the framebuffer flavour of drzengine (no X11/GL; for the Pi)" OFF)

# Where the binary lands. The default keeps today's layout (tools/<name>);
# a cross build must point elsewhere or it overwrites the host binary.
set(BENCH_OUTPUT_DIR ${CMAKE_CURRENT_SOURCE_DIR}/.. CACHE PATH "Directory for the bench binary")

if(BENCH_FB)
    set(BUILD_PGELIB OFF)
    set(BUILD_PGEFBLIB ON)
    add_compile_definitions(USE_FBGPLATFORM)
else()
    set(BUILD_PGELIB ON)
    set(BUILD_PGEFBLIB OFF)
endif()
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
if(NOT TARGET drzenginepge AND NOT TARGET drzenginepgefb)
    add_subdirectory(${DRZENGINE_LIB_DIR} ${CMAKE_BINARY_DIR}/drzengine_build)
endif()

# Measurements are meaningless against an unoptimised build.
target_compile_options(${PROJECT_NAME} PRIVATE -O2)

find_package(Threads REQUIRED)
find_package(PNG REQUIRED)
if(BENCH_FB)
    # Same link line as the app's PI_FB / BUILDROOT platforms.
    target_link_libraries(${PROJECT_NAME} drzenginepgefb Threads::Threads PNG::PNG atomic dl)
else()
    set(OpenGL_GL_PREFERENCE LEGACY)
    find_package(OpenGL REQUIRED)
    find_package(X11 REQUIRED)
    target_link_libraries(${PROJECT_NAME} drzenginepge OpenGL::GL X11::X11 Threads::Threads PNG::PNG dl)
endif()

set_target_properties(${PROJECT_NAME} PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${BENCH_OUTPUT_DIR}
    OUTPUT_NAME widgetbench)
