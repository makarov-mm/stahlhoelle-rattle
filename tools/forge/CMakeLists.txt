# Builds the forge, the program that makes the characters of the game. Not part of the game itself.
#   cmake -S tools/forge -B obj/forge
#   cmake --build obj/forge --config Release
#   obj/forge/bin/forge build assets/models
cmake_minimum_required(VERSION 3.26)
project(Forge LANGUAGES CXX)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release)
endif()
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin$<0:>")

file(GLOB sources CONFIGURE_DEPENDS *.cpp *.h)
file(GLOB bundled CONFIGURE_DEPENDS third_party/*.cpp)
add_executable(forge ${sources} ${bundled})
target_include_directories(forge PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
find_package(Threads REQUIRED)
target_link_libraries(forge PRIVATE Threads::Threads)
if(MSVC)
    target_compile_options(forge PRIVATE /utf-8 /fp:fast /bigobj)
    set_source_files_properties(${bundled} PROPERTIES COMPILE_OPTIONS "/w")
else()
    target_compile_options(forge PRIVATE -ffast-math)
    set_source_files_properties(${bundled} PROPERTIES COMPILE_OPTIONS "-w")
endif()
