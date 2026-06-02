cmake_minimum_required(VERSION 3.30)
set(CMAKE_C_COMPILER "gcc" CACHE STRING "" FORCE)
set(CMAKE_CXX_COMPILER "g++" CACHE STRING "" FORCE)
set(FETCHCONTENT_UPDATES_DISCONNECTED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
project(editor LANGUAGES C CXX)
set(CMAKE_C_STANDARD 11)


find_package(SDL3 REQUIRED)

include(./cmake/GenerateCimguiBindings.cmake)
set(inclulist ${SDL3_INCLUDE_DIRS})
GenerateCimguiBindings(cimgui_with_backend sdl3 sdlrenderer3 inclulist)
target_link_libraries(cimgui_with_backend PRIVATE SDL3::SDL3)

add_executable(${PROJECT_NAME}
    editor.c
)
target_link_libraries(${PROJECT_NAME} PRIVATE SDL3::SDL3 cimgui_with_backend)
target_include_directories(${PROJECT_NAME} PRIVATE
    ${CMAKE_BINARY_DIR}/_deps/cimgui-src
    ${CMAKE_BINARY_DIR}/_deps/cimgui-src/generator/output
)

add_custom_target(run
    COMMAND ${PROJECT_NAME}
    DEPENDS ${PROJECT_NAME}
    WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
)

target_compile_definitions(
    ${PROJECT_NAME}
    PRIVATE
    CIMGUI_DEFINE_ENUMS_AND_STRUCTS=1
    CIMGUI_USE_SDL3=1
    CIMGUI_USE_SDLRENDERER3=1
)

target_compile_options(
    ${PROJECT_NAME}
    PRIVATE
    -g
    -ggdb
)
