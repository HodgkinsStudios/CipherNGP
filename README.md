<p align="center">
  <img src="assets/brand/cipherngp.png" width="144" alt="CipherNGP logo" />
</p>
<h1 align="center">CipherNGP</h1>
<p align="center"><strong>Neo Geo Pocket and Neo Geo Pocket Color emulation for Linux</strong><br />C++20 core · SDL2 desktop · Headless CLI and C ABI</p>
<p align="center">
  <img alt="Source version v0.1.0" src="https://img.shields.io/badge/version-v0.1.0-2563eb?style=flat-square" />
  <img alt="Linux x86-64" src="https://img.shields.io/badge/platform-Linux%20x86--64-475569?style=flat-square" />
  <img alt="C++20" src="https://img.shields.io/badge/language-C%2B%2B20-00599C?style=flat-square" />
</p>
<p align="center">
  <a href="docs/USER_GUIDE.md">User guide</a> ·
  <a href="docs/BUILDING.md">Build from source</a> ·
  <a href="docs/README.md">Documentation</a> ·
  <a href="docs/CHANGELOG.md">Release notes</a> ·
  <a href="#compatibility">Compatibility</a>
</p>

## Overview

CipherNGP is a Neo Geo Pocket and Neo Geo Pocket Color emulator for Linux. It combines a TLCS-900/H and Z80 emulation core, a 160×152 color/monochrome display, stereo PSG/DAC emulation, a desktop application and a headless runner. Built-in high-level firmware emulation is available without an original BIOS dump.

**Platform support:** Linux (available), Windows and macOS (coming soon).

## Desktop experience

Open or drag in an authorized cartridge image, choose the console mode, manage save slots and flash saves, and adjust display, speed and audio settings. The desktop offers windowed or fullscreen display, rewind and a screenshot command. ZIP input is supported in the desktop application.

## Compatibility

| Startup result | Unique cartridge images | Share |
| --- | ---: | ---: |
| PASS | 33 | 86.84% |
| GRAPHICS_FAIL | 3 | 7.89% |
| INCONCLUSIVE | 2 | 5.26% |
| **Total** | **38** | **100%** |

**33/38** reached a recognizable title screen, menu or equivalent in the tested configuration. Every distinct image received a reviewed outcome. This is a bounded startup sweep, not a claim of full playability or hardware accuracy. Duplicate copies are not counted twice.

See the [full compatibility report](docs/COMPATIBILITY.md) and [per-image SHA-256 ledger](docs/COMPATIBILITY.csv). This release does not supply commercial ROMs or BIOS files.

## Quick start

```bash
sudo apt install build-essential zlib1g-dev libsdl2-2.0-0
make -j2 all
./build/cipherngp
```

Open your own `.ngp`, `.ngc`, `.npc` or single-game `.zip` in **File → Open ROM**. For CMake, optional runtime libraries and headless usage, see [Build from source](docs/BUILDING.md).

## Attribution

See [upstream notices](THIRD_PARTY_NOTICES.md) for retained licenses on incorporated CipherNES and CipherSMS components.
