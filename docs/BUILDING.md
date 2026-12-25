# Building CipherNGP from source

CipherNGP uses C++20 and builds a Linux desktop application, a headless runner and a shared C ABI library. On Ubuntu or Debian:

```bash
sudo apt update
sudo apt install build-essential cmake zlib1g-dev libsdl2-2.0-0 libcairo2
```

SDL2 is loaded at runtime; SDL2 development headers are not needed for the default GUI. The GUI links zlib for ZIP input. Cairo is optional at runtime and improves text rendering; the native GTK file chooser is optional and the GUI can fall back to its internal browser. A headless-only build requires a C++20 toolchain but does not require SDL2, GTK, Cairo or zlib.

## CMake

```bash
cmake -S . -B build-cmake -DCMAKE_BUILD_TYPE=Release
cmake --build build-cmake --parallel 2
ctest --test-dir build-cmake --output-on-failure
./build-cmake/cipherngp
```

Use `-DCIPHERNGP_BUILD_GUI=OFF` for headless-only builds and `-DCIPHERNGP_BUILD_TESTS=OFF` to skip generating test targets. The application version and shared library ABI version (1) are independent.

## Make

```bash
make -j2 all            # library, CLI, desktop and ROM-free tests
./build/cipherngp
make -j2 cli test      # skips the desktop frontend
```

## Headless execution

Example using a legally obtained cartridge image:

```bash
./build/cipherngp_cli --frames 120 --screenshot /tmp/cipherngp.ppm /path/to/game.ngc
```

The CLI handles raw cartridge files; use the desktop frontend for direct ZIP loading. The standalone capture helper needs Python 3, a built `libcipherngp.so` and your own raw cartridge files; see [compatibility methodology](COMPATIBILITY.md). It produces private game frames and does not determine compatibility automatically.
