# shell.nix — Nix development environment for a Filament-based game engine
{ pkgs ? import <nixpkgs> {} }:

pkgs.mkShell {
  name = "filament-engine-dev";

  nativeBuildInputs = with pkgs; [
    cmake
    ninja
    pkg-config
    clang
    llvmPackages.libcxx
    python3          # needed by Filament's build
  ];

  buildInputs = with pkgs; [
    # Windowing / display
    SDL2
    SDL2.dev

    # OpenGL
    libGL
    libGLU
    mesa

    # Vulkan (optional, Filament enables it on Linux by default)
    vulkan-headers
    vulkan-loader
    vulkan-tools

    # X11 libs (Filament's Linux backend needs these)
    xorg.libX11
    xorg.libXrandr
    xorg.libXinerama
    xorg.libXcursor
    xorg.libXi
    xorg.libXext
    xorg.libxcb

    # General build deps
    zlib
    zstd
  ];

  shellHook = ''
    echo "--------------------------------------------"
    echo " Filament Game Engine — Dev Shell"
    echo "--------------------------------------------"
    echo ""
    echo "  Configure:  cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release"
    echo "  Build:      cmake --build build"
    echo "  Run:        ./build/filament_engine"
    echo ""

    # Make sure the Vulkan ICD can be found
    export VK_ICD_FILENAMES="$(echo ${pkgs.mesa.drivers}/share/vulkan/icd.d/*.json | tr ' ' ':')"

    # Help the linker find libraries provided by Nix
    export LD_LIBRARY_PATH="${pkgs.lib.makeLibraryPath [
      pkgs.vulkan-loader
      pkgs.libGL
      pkgs.SDL2
    ]}:$LD_LIBRARY_PATH"
  '';
}
