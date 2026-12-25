# CipherNGP user guide

## Getting started

Launch `cipherngp` from the build directory. Open your own cartridge through **File → Open ROM**, drop a file on the window, or pass its path at launch. The desktop reads raw `.ngp`, `.ngc`, `.npc` and compatible `.zip` files; a ZIP should contain one game image if you want a predictable selection.

The default boot path uses built-in high-level firmware emulation, not an original firmware dump. A user-provided 64 KiB BIOS can be mapped via **File → Import NGP BIOS** or with `--bios /path/to/bios.bin` before the cartridge argument; the compatibility sweep uses HLE only and does not establish real-BIOS behavior. Leave **Settings → Console mode** on Auto unless you are testing a particular mode. Screenshots, state slots and battery/flash save administration are separate from compatibility evidence.

## Keyboard controls

| Action | Default input |
| --- | --- |
| D-pad | Arrow keys or W / A / S / D |
| A / B | Z or J / X or K |
| Option / Power | Enter / Backspace |
| Open | Ctrl+O |
| Pause | P |
| Save / load state | F5 / F8 |
| Cycle save slot | F6 |
| Screenshot | F9 |
| Reset | Emulation → Reset |
| Rewind / fast forward | Hold R / T |
| Toggle fullscreen | F11 |
| Close menu or tool | Esc |

## Saves and user data

Desktop-generated data is kept under `$XDG_DATA_HOME/HodgkinsStudios/CipherNGP` when an absolute XDG data directory is set, or `~/.local/share/HodgkinsStudios/CipherNGP` otherwise. Save states depend on emulator format and should not replace a separate battery-save backup.

## Help and limitations

The **Help** menu shows keyboard shortcuts. Startup compatibility does not guarantee normal gameplay, audio accuracy, stable save behavior, or peripheral support.
