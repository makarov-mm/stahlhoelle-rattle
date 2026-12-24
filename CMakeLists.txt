cmake_minimum_required(VERSION 3.26)
project(Stahlhoelle LANGUAGES C CXX)
if(NOT WIN32)
    message(FATAL_ERROR "Stahlhoelle runs on Windows only")
endif()
enable_language(RC)
find_package(Vulkan REQUIRED COMPONENTS glslangValidator)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin/$<CONFIG>")

file(GLOB_RECURSE game_sources CONFIGURE_DEPENDS src/*.cpp)
add_executable(Stahlhoelle WIN32 ${game_sources} src/platform/windows/Stahlhoelle.rc
    tests/CampaignCheck.cpp third_party/stb_vorbis.c)
target_include_directories(Stahlhoelle PRIVATE src "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(Stahlhoelle PRIVATE Vulkan::Vulkan windowscodecs winmm xinput9_1_0 shell32 ole32 uuid)
target_compile_definitions(Stahlhoelle PRIVATE UNICODE _UNICODE)
if(MSVC)
    set_property(TARGET Stahlhoelle PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    target_compile_options(Stahlhoelle PRIVATE "$<$<COMPILE_LANGUAGE:C,CXX>:/utf-8>" "$<$<COMPILE_LANGUAGE:CXX>:/std:c++latest;/W4>")
    if(CMAKE_GENERATOR MATCHES "^Visual Studio")
        # Keep the resource projects on one MSBuild node. Sandboxed workers can
        # stall connecting to its named pipe. Use the requested parallelism in cl.exe.
        set_target_properties(Stahlhoelle PROPERTIES
            VS_GLOBAL_BuildInParallel false
            VS_GLOBAL_CL_MP true
            VS_GLOBAL_CL_MPCount "$(MSBuildNodeCount)")
        # --clean-first invokes the solution directly, bypassing project settings.
        if(PROJECT_IS_TOP_LEVEL AND NOT CMAKE_CURRENT_BINARY_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
            configure_file(cmake/VisualStudioClean.targets
                "${CMAKE_CURRENT_BINARY_DIR}/after.${PROJECT_NAME}.sln.targets" COPYONLY)
        endif()
    endif()
elseif(MINGW)
    target_compile_definitions(Stahlhoelle PRIVATE _WIN32_WINNT=0x0A00 NTDDI_VERSION=0x0A000003)
    target_link_options(Stahlhoelle PRIVATE -municode -static-libgcc -static-libstdc++)
endif()

get_target_property(game_files Stahlhoelle SOURCES)
source_group(TREE "${CMAKE_CURRENT_SOURCE_DIR}" FILES ${game_files})

# Warnings for the game's own sources; the bundled decoder is third-party C.
if(NOT MSVC)
    target_compile_options(Stahlhoelle PRIVATE "$<$<COMPILE_LANGUAGE:CXX>:-Wall;-Wextra>")
endif()
set_source_files_properties(third_party/stb_vorbis.c PROPERTIES COMPILE_OPTIONS "$<IF:$<C_COMPILER_ID:MSVC>,/w,-w>")

file(GLOB shader_headers CONFIGURE_DEPENDS shaders/*.h shaders/*.glsl)
set(shader_dir "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/shaders")
foreach(stage IN ITEMS raygen.rgen closesthit.rchit miss.rmiss shadow.rmiss bvh.comp water.comp light.comp glow.comp display.comp)
    set(source "${CMAKE_CURRENT_SOURCE_DIR}/shaders/${stage}")
    set(spv "${shader_dir}/${stage}.spv")
    # Hardware ray tracing needs SPIR-V 1.4 (Vulkan 1.2); the compute tracer runs on any Vulkan 1.1 GPU.
    if(stage MATCHES "\\.comp$")
        set(target_env vulkan1.1)
    else()
        set(target_env vulkan1.2)
    endif()
    add_custom_command(OUTPUT "${spv}" COMMAND ${CMAKE_COMMAND} -E make_directory "${shader_dir}"
        COMMAND Vulkan::glslangValidator --target-env ${target_env} -V "${source}" -o "${spv}"
        DEPENDS "${source}" ${shader_headers} VERBATIM)
    list(APPEND shaders "${spv}")
endforeach()
add_custom_target(game_shaders DEPENDS ${shaders})
add_custom_target(game_assets COMMAND ${CMAKE_COMMAND} -E copy_directory_if_different
    "${CMAKE_CURRENT_SOURCE_DIR}/assets" "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/assets")
add_dependencies(Stahlhoelle game_shaders game_assets)

include(CTest)
if(BUILD_TESTING)
    # Both checks need the Rattle worker beside the game: bash rattle/build.sh build/bin/Release
    add_test(NAME campaign COMMAND Stahlhoelle --check-campaign)
    add_test(NAME deathmatch COMMAND Stahlhoelle --check-deathmatch)
    find_package(Python3 3.9 QUIET COMPONENTS Interpreter)
    if(Python3_Interpreter_FOUND)
        add_test(NAME asset_inventory COMMAND Python3::Interpreter -B
            "${CMAKE_CURRENT_SOURCE_DIR}/tools/release.py" --assets "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/assets")
    endif()
endif()
