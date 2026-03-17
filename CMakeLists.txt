cmake_minimum_required(VERSION 3.22)
project(filament_engine LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Point this at your Filament release / build output
# e.g. cmake -B build -DFILAMENT_DIST_DIR=$HOME/filament/out/release/filament
set(FILAMENT_DIST_DIR "" CACHE PATH "Path to the Filament distribution (include/, lib/)")

set(FILAMENT_DIST_DIR "${CMAKE_CURRENT_SOURCE_DIR}/filament" CACHE PATH "Path to the Filament distribution (include/, lib/)" FORCE)

if (NOT FILAMENT_DIST_DIR)
    message(FATAL_ERROR
        "FILAMENT_DIST_DIR must be set. Download a release from "
        "https://github.com/google/filament/releases or build with build.sh -i release")
endif()

# Find SDL2
find_package(PkgConfig REQUIRED)
pkg_check_modules(SDL2 REQUIRED IMPORTED_TARGET sdl2)

# Filament include path
set(FILAMENT_INCLUDE_DIR "${FILAMENT_DIST_DIR}/include")

# Filament library path (adjust x86_64 for your arch)
if (APPLE)
    execute_process(COMMAND uname -m OUTPUT_VARIABLE ARCH OUTPUT_STRIP_TRAILING_WHITESPACE)
    set(FILAMENT_LIB_DIR "${FILAMENT_DIST_DIR}/lib/${ARCH}")
else()
    set(FILAMENT_LIB_DIR "${FILAMENT_DIST_DIR}/lib/x86_64")
endif()

include(FetchContent)
FetchContent_Declare(
  imgui
  GIT_REPOSITORY https://github.com/ocornut/imgui.git
  GIT_TAG docking 
)
FetchContent_MakeAvailable(imgui)

set(MATC_EXECUTABLE "${FILAMENT_DIST_DIR}/bin/matc")
set(UI_BLIT_MATERIAL_SOURCE "${CMAKE_SOURCE_DIR}/assets/materials/uiBlit.mat")
set(UI_BLIT_BINARY_DEST "${CMAKE_SOURCE_DIR}/include/filagine/ui/ui_blit_material.bin")

if(NOT EXISTS "${MATC_EXECUTABLE}")
    message(FATAL_ERROR "Missing required Filament compiler: ${MATC_EXECUTABLE}")
endif()

if(NOT EXISTS "${UI_BLIT_MATERIAL_SOURCE}")
    message(FATAL_ERROR "Missing required material source: ${UI_BLIT_MATERIAL_SOURCE}")
endif()

add_custom_command(
    OUTPUT "${UI_BLIT_BINARY_DEST}"
    COMMAND "${MATC_EXECUTABLE}"
            --platform all
            --api all
            --optimize-size
            --output "${UI_BLIT_BINARY_DEST}"
            "${UI_BLIT_MATERIAL_SOURCE}"
    DEPENDS "${UI_BLIT_MATERIAL_SOURCE}"
    COMMENT "Compiling ui_blit_material.bin with matc (OpenGL + Vulkan + Metal)"
    VERBATIM
)

add_custom_target(ui_blit_material_bin DEPENDS "${UI_BLIT_BINARY_DEST}")

add_library(imgui_sdl2 STATIC
    ${imgui_SOURCE_DIR}/imgui.cpp
    ${imgui_SOURCE_DIR}/imgui_draw.cpp
    ${imgui_SOURCE_DIR}/imgui_tables.cpp
    ${imgui_SOURCE_DIR}/imgui_widgets.cpp
    ${imgui_SOURCE_DIR}/imgui_demo.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_sdl2.cpp
)

target_include_directories(imgui_sdl2 PUBLIC 
    ${imgui_SOURCE_DIR}
    ${imgui_SOURCE_DIR}/backends
)
target_link_libraries(imgui_sdl2 PRIVATE PkgConfig::SDL2)

add_library(filament_engine_core INTERFACE)

target_compile_definitions(filament_engine_core INTERFACE
    FILAMENT_ENGINE_SOURCE_DIR="${CMAKE_SOURCE_DIR}"
)

target_include_directories(filament_engine_core INTERFACE
    ${FILAMENT_INCLUDE_DIR}
    ${CMAKE_SOURCE_DIR}/include
)
target_link_directories(filament_engine_core INTERFACE ${FILAMENT_LIB_DIR})

target_link_libraries(filament_engine_core INTERFACE
    gltfio_core
    uberarchive
    uberzlib
    filament
    backend
    bluegl
    bluevk
    filabridge
    filaflat
    filamat
    dracodec
    meshoptimizer
    stb
    shaders
    geometry
    image
    ktxreader
    basis_transcoder
    utils
    smol-v
    ibl
    abseil
    PkgConfig::SDL2
    zstd
    #filagui
)

add_executable(filament_editor
    src/main.cpp
)

target_compile_definitions(filament_editor PRIVATE FILAGINE_EDITOR_BUILD=1)

target_link_libraries(filament_editor PRIVATE filament_engine_core imgui_sdl2)
add_dependencies(filament_editor ui_blit_material_bin)

add_executable(filament_game
    src/game_main.cpp
)

target_compile_definitions(filament_game PRIVATE FILAGINE_GAME_BUILD=1)

target_link_libraries(filament_game PRIVATE filament_engine_core)

if (UNIX AND NOT APPLE)
    target_link_libraries(filament_engine_core INTERFACE pthread c++ dl)
    target_link_options(filament_editor PRIVATE "LINKER:-z,noexecstack")
    target_link_options(filament_game PRIVATE "LINKER:-z,noexecstack")
endif()

if (APPLE)
    target_link_libraries(filament_engine_core INTERFACE
        "-framework Cocoa"
        "-framework Metal"
        "-framework CoreVideo"
    )
endif()