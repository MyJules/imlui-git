cmake_minimum_required(VERSION 4.5)
project(imlui_git VERSION 0.3.2 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${PROJECT_BINARY_DIR}/bin)

if(NOT EXISTS ${PROJECT_SOURCE_DIR}/vendor/imlui/CMakeLists.txt)
    message(FATAL_ERROR "vendor/imlui is empty: run `git submodule update --init`")
endif()

# Sanitizer builds (the clang-asan preset): included before imlui so the flags reach this project's targets too.
include(vendor/imlui/cmake/ImluiSanitizers.cmake)

# What is shipped doesn't say in which folder it was built, which __FILE__ would.
if(DEFINED IMLUI_DEV_PATHS AND NOT IMLUI_DEV_PATHS)
    add_compile_options(-fmacro-prefix-map=${PROJECT_SOURCE_DIR}/=)
endif()

set(SDL_UNIX_CONSOLE_BUILD ON CACHE BOOL "The app has no window, so SDL needs no X11 or Wayland")
add_subdirectory(vendor/imlui)
add_subdirectory(src)

enable_testing()
add_subdirectory(tests)

add_subdirectory(package)
