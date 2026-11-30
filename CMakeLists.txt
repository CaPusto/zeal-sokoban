cmake_minimum_required(VERSION 3.16)

set(target_name sokoban)

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_SOURCE_DIR}/bin)

set(ZOS_TOOLCHAIN sdcc)
include($ENV{ZOS_PATH}/cmake/zos_init.cmake)

zos_use(zvb)

include($ENV{ZGDK_PATH}/cmake/zgdk_init.cmake)

project(${target_name} C ASM)

add_executable(${target_name}
    src/main.c
    src/game.c
    src/splash.c
    src/render.c
    src/input.c
    src/sfx.c
    src/progress.c
    src/assets_generated.c
    src/levels_data.c
    src/sounds_generated.c
)

target_compile_options(${target_name} PRIVATE
    --opt-code-size
    --max-allocs-per-node 200000
)

target_include_directories(${target_name} PRIVATE
    $ENV{ZVB_SDK_PATH}/include
    ${CMAKE_CURRENT_LIST_DIR}/src
)

find_package(ZVB_SDK REQUIRED CONFIG
    PATHS "$ENV{ZVB_SDK_PATH}/cmake"
    NO_DEFAULT_PATH
)

find_package(ZGDK REQUIRED CONFIG
    PATHS "$ENV{ZGDK_PATH}/cmake"
    NO_DEFAULT_PATH
)

target_link_libraries(${target_name} PUBLIC
    zgdk
    zvb_gfx
    zvb_sound
)

zos_add_outputs(${target_name})

# Copy the optional splash files next to the binary.  The game still runs
# without them; in that case it starts directly on the title screen.
set(SPLASH_COPY_COMMANDS "")
foreach(splash_name splash.ztp splash.zts splash.ztm)
    if(EXISTS "${CMAKE_SOURCE_DIR}/assets/${splash_name}")
        list(APPEND SPLASH_COPY_COMMANDS
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${CMAKE_SOURCE_DIR}/assets/${splash_name}"
                "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/${splash_name}")
    endif()
endforeach()

if(SPLASH_COPY_COMMANDS)
    add_custom_target(copy_splash_assets ALL
        ${SPLASH_COPY_COMMANDS}
        COMMENT "Copying splash assets to bin/")
    add_dependencies(${target_name} copy_splash_assets)
endif()
