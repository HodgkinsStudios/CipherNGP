# CipherNGP compatibility

## v0.1.0 startup sweep

Compatibility testing used the ROM collection available to HodgkinsStudios at the time of testing. The collection is not exhaustive; additional games, regional releases, revisions, translations, prototypes and homebrew may remain untested. All reported compatibility percentages apply only to the tested collection.

| Status | Unique cartridge images | Share |
| --- | ---: | ---: |
| PASS | 33 | 86.84% |
| GRAPHICS_FAIL | 3 | 7.89% |
| INCONCLUSIVE | 2 | 5.26% |
| **Total** | **38** | **100%** |

A **PASS** means the exact cartridge reached a visibly recognizable game title, in-game menu or equivalent interactive startup screen. It does not certify uninterrupted gameplay, graphics/audio accuracy, saves or other hardware behavior. When a screen was visible but not identifiable as a title or menu, it was not counted. A developer splash, generic logos, a changing framebuffer and color counts alone never pass.

This collection contained **44 cartridge occurrences** across 38 ZIP files and six loose files. The six loose files are byte-identical copies of ZIP members and do not increase the denominator. Every occurrence remains visible in the per-ROM CSV; region, translation and version labels are preserved as supplied, not inferred from the header. Two non-ROM collection lists are outside the denominator. No input has been labeled bad based on its filename.

## Methodology

- **System:** CipherNGP v0.1.0, default Auto model and built-in HLE firmware. Fresh in-memory load, no save data, patches, external BIOS, or game-specific core changes for the baseline. Patches/retests, if any, are explicitly listed in the evidence.
- **Inputs:** original uncompressed cartridge bytes; SHA-256 is taken over the complete unmodified image. ZIPs were enumerated instead of hashing the wrapper as a game. The separate CRC32 is for convenience.
- **Initial pass:** 1,200 emulated frames at neutral controls. Additional bounded profiles use ordinary button press/release or longer observation, as listed in the evidence. Times refer to emulated frame counts and not host performance.
- **Evidence:** frame captures were visually reviewed, then reduced to screen description, frame number, ROM hash, RGB hash and replay controls. The CSV carries each chosen witness’s complete input schedule. The RGB hash uses the entire unscaled 160×152 frame, packed RGB24 (strip the PPM header before comparing).
- **Core build fingerprints:** `0a014b4853ed08889c6f392aed57ad862522f4ec6445911d44aafc9c21b9c05c` Library file hashes identify the recorded test binaries and can vary with compilation environment; retained ROM/frame hashes are the checks for reproducing a witness. The documented Make build uses GNU C++20 and `-O3`.
- **Status:** `INCONCLUSIVE` means bounded routes did not establish a recognizable milestone, not a broken dump. `GRAPHICS_FAIL` requires visible corruption severe enough to block that milestone. `LOAD_FAIL`, `BOOT_FAIL`, `CRASH` and `TIMEOUT` are separate failure modes. `NOT_RUN` means no reviewed pass was available in an incomplete test run.

Reproduce the initial capture from a release build and your own cartridge dump:

```bash
python3 scripts/sweep_startup.py /path/to/game.ngc --lib build/libcipherngp.so \
  --profile neutral --frames 1200 --out /path/to/private-capture
```

The [CSV](COMPATIBILITY.csv) includes SHA-256, CRC32, startup evidence frame, witness RGB SHA-256, observation and every duplicate source occurrence. To reproduce a chosen witness, replace the command’s frame budget with that numbered witness frame. For non-neutral routes, append the CSV row’s `--pulse BEGIN END MASK` arguments. Intervals are half-open, frame-numbered from 1; `0x10` is A, `0x20` is B and `0x40` is Option. Additional bounded test routes are retained as separate evidence. Game bytes, BIOS data and game image captures are excluded from the distribution and evidence archives. [Title reference notes](SCREEN_REFERENCES.md) distinguish a partially rendered title from a verified title on selected cases.

## Per-ROM summary

| Tested image | SHA-256 | Status | Startup evidence |
| --- | --- | --- | --- |
| Baseball Stars Color (USA).ngc | `647dc8cd38063fa0fd460a57d11c9b8751f7b0e3f72f32e262c6e0aaa4f4661c` | PASS | neutral f300: Baseball Stars Color logo, SNK copyright and PRESS A BUTTON. |
| Big Bang Pro Wrestling (Japan).ngc | `3b52342fe0d117e31cc4f1e18642a7c098aaef4736cf22d04cd74f01edd43474` | GRAPHICS_FAIL | post_title f1800: PRESS A BUTTON and fragmented wrestler artwork appear, but the expected Big Bang Pro Wrestling lettering and lower title art are missing; no verified menu afterward. |
| Biomotor Unitron (USA).ngc | `30fa480670a2d3d703289b4857cf5a2afc85cbd7495dec01aacba379554054f9` | PASS | post_title f2350: Full Biomotor Unitron title with character artwork and Yumekobo 1999 copyright after the extended story intro. |
| Bust-A-Move Pocket (USA).ngc | `b3cfd9fd8f0b5fe15eeffe347c0298c44e1e925baab0aa8f7327c3eb603fc5f1` | PASS | neutral f300: Bust-A-Move Pocket logo with PRESS A BUTTON below. |
| Cool Boarders Pocket (Europe).ngc | `1bd7ebf4f61660df0cf76184fe3107f33f5576ab78e68136a7b80f6f39b435ea` | PASS | neutral f300: Cool Boarders Pocket logo and PUSH "A" BUTTON; distinctive snowboard intro follows. |
| Cotton - Fantastic Night Dreams (Europe).ngc | `5ec665bc713eec4b591b153504be7657a0f45acc7412b3e1899beeacd92b05bd` | PASS | neutral f300: Cotton title artwork and selectable GAME START and OPTION. |
| Crush Roller (USA).ngc | `d4c70b24a51923a60a715b77bbc205f6c06146bedb11d066e629f498af3392bd` | GRAPHICS_FAIL | post_title f1350: The paw and PRESS A BUTTON render, but the expected CRUSH ROLLER letters are absent; the scene goes back through the publisher/attract sequence instead of a verified menu. |
| Dark Arms - Beast Buster 1999 (USA).ngc | `71dd3240489eb0cbb843a135bcbe71e47f42f53e83deab7fb49ca76f08206fc4` | PASS | buttons f1800: Full DARK ARMS: BEAST BUSTER 1999 title logo after the story intro. |
| Delta Warp (Japan).ngc | `4a6412482dc5eb2669913ce002edfa08d4672e4afe109496bed5f432a8ceff82` | PASS | neutral f450: First-run INPUT YOUR NAME screen with name field, character grid and END; interactive startup equivalent. |
| Densetsu no Ogre Battle Gaiden - Zenobia no Ouji (Japan) (En) (1.0).ngc | `90933c2bf27fa72a96f009d9a34f5e142730d76e1ee598f8c858c11852f3cda5` | PASS | very_late f6650: Densetsu no Ogre Battle Gaiden title and PRESS A BUTTON with Quest/SNK 2000 after a long scrolling prologue. |
| Dynamite Slugger (Europe).ngc | `c8a31bb171d8991fd8b78b6b4a229b4c7f5d97a33353e85358062a35440a74f3` | PASS | neutral f450: Dynamite Slugger title logo and PRESS A BUTTON displayed together; no raster-fidelity claim. |
| Evolution - Eternal Dungeons (Europe).ngc | `9376a26b88ede768fad6f1840d6c458f2b600a47b378f33828ab8c865e3ed8b0` | PASS | neutral f600: Evolution Eternal Dungeons title and PRESS A BUTTON on the title page. |
| Faselei! (Europe).ngc | `80bc61b6e63f53292a20f88277f2b3b706982779f79d4c383ee2b82ee035d279` | PASS | late_neutral f2600: FASELEI! title with mecha portrait, PRESS BUTTON A and Sacnoth 1999 copyright. |
| Fatal Fury - First Contact (USA).ngc | `248adc7b9f75567f08b0306cb298bd17a8b33e42f09fc34174cc0587a46329f5` | PASS | buttons f1800: Fatal Fury First Contact title with a selectable START and CONFIG menu. |
| King of Fighters R-1, The (Europe).ngp | `82e897347b4c4717d88cbf8d494dfa5c448a505060102815ecd5c7ae5564d911` | PASS | neutral f300: Game SET UP menu with selectors for level, time, stage, BGM and EXIT; interactive startup equivalent. |
| King of Fighters R-2, The (USA).ngc | `9d68850f2ab8f23aba5bea6fa58c0e1b62ef17fc2282281ed8722a5676e9fb24` | PASS | neutral f600: Game MAIN menu with K.O.F. backdrop and visible SPARRING, VS MODE and DC MODE entries. |
| Last Blade, The - Beyond the Destiny (USA).ngc | `3195add48337336c958eb2db285e6a0616d025d784ef0c8cb236da5342967bfd` | PASS | very_late f4550: The Last Blade: Beyond the Destiny title, SNK 2000 copyright and title art following the full prologue. |
| Magical Drop Pocket (USA).ngc | `fb3fc89575af69b2b14de942d5e54adb94584fcd5b8bc9c342fd275c4b0b7646` | PASS | buttons f1500: Magical Drop Pocket title, mascot and PRESS A BUTTON after publisher character animations. |
| Metal Slug - 1st Mission (USA).ngc | `6a1c41898139629ecb9e744546ab209a1a009dc37e01b08e7dbc914b3cc1476e` | PASS | neutral f300: Metal Slug 1st Mission full title and PRESS A BUTTON before its attract gameplay. |
| Metal Slug - 2nd Mission (USA).ngc | `b8405e71817b7f73b148f46599f950fee3edba32dd66e996112cddb9cc416d70` | PASS | late_neutral f2550: Full Metal Slug 2nd Mission title panel with SNK 2000 copyright after the story and animated tank. |
| Neo Turf Masters (USA).ngc | `6d0a19f5b976ce2a61140d956842366f87660ae7edd793d6508ee28baa1f2257` | PASS | buttons f1500: Neo Turf Masters title on landscaped course artwork and PRESS BUTTON A. |
| Nige-Ron-Pa (Japan) (En) (0.9).ngc | `97b6bb43a6a0a878a43818c484d66b472a8f87e2b090d6e2e1ae6a042d909b1d` | PASS | neutral f120: Nige-Ron-Pa Japanese and romanized title with PRESS A BUTTON. |
| Pac-Man (USA).ngc | `8c5485e736b6061729e5028f97d03e46c7db911059cd01df8490d6860e46f843` | INCONCLUSIVE | long_buttons f8400: Attract loop repeatedly alternated character/nickname and demo maze through 8,400 frames under A/Option inputs; the expected SCROLL / FULL SCREEN menu was not confirmed. |
| Picture Puzzle (Europe).ngc | `5c83328f884eba850754b100251cdae772c88b006f8dd7d635d1783f9863063f` | PASS | neutral f300: Picture Puzzle title together with NEW, CONTINUE and HOW TO PLAY. |
| Pocket Tennis Color (USA).ngc | `1f8f4c92983985450d4aad92e3f6d0199751f451593bb26d55a04eb0fba8be1d` | GRAPHICS_FAIL | press_early f2400: Court intro progressed into repeated corrupted tiles and dotted patterns; no recognizable title or menu through 3,600 frames in the extended ordinary-input condition. |
| Puyo Pop (USA).ngc | `7be64b6d129454df8f6f434b4173065222079a10c6ecf80a3df472af7570586f` | PASS | buttons f1200: Recognizable Puyo Pop title lettering after the character intro. Lower screen content is largely blank; no selectable menu or gameplay claim. |
| Puzzle Link (USA).ngc | `905780cc20b83e74444d85a98c8c3ada6b2369dee86e8ae75cd259f1a2b5da0e` | PASS | late_neutral f1950: Puzzle Link title, PRESS A BUTTON and Yumekobo 1999 copyright before the attract board. |
| Puzzle Link 2 (USA).ngc | `7fb201f71eb4dac08fb351ab6c6bdc1dd3fde5681f0cc460a800696953a70d6e` | PASS | late_neutral f2450: Puzzle Link 2 title logo with Yumekobo 1999 copyright; later frames show the puzzle attract board. |
| Rockman Battle & Fighters (Japan) (En) (0.9).ngc | `741b137d79800c2646f3cc41f1642839545e4e5bc8783e827373bebfa0ff31e3` | PASS | neutral f300: Rockman Battle & Fighters title, PRESS BTTN A and Capcom 2000 copyright. |
| Samurai Shodown! (Europe).ngp | `7ff8599e6cd07e613fb46876d864653d6835a6ff60d851ebd131f508f94e11da` | PASS | late_neutral f2250: Recognizable monochrome Samurai Shodown! title lettering and Pocket Fighting Series banner. |
| Samurai Shodown! 2 (USA).ngc | `f0d89fcef129450105e1e45bb29693f30d30a00dd2e92168e7253438dca38a63` | PASS | late_neutral f2600: Recognizable full Samurai Shodown! 2 logo and Pocket Fighting Series banner after character intros. |
| Shanghai Mini (USA).ngc | `df62c25ab53620263cc7478708e982bf81e3a3fcdd1ef6c8b36a82f9226312a5` | PASS | neutral f600: Shanghai Mini title and PRESS [A] BUTTON after publisher/legal screens. |
| SNK Gals' Fighters (USA).ngc | `b002ff9568107834c170a4da03912e3a4b54d6cb767967fc6dae7fcaaa89c782` | PASS | very_late f2800: SNK Gals' Fighters pink title page and SNK 2000 branding in the extended neutral run; a separate run reached attract at the same sample number. |
| SNK vs. Capcom - Card Fighters' Clash - Capcom Version (USA).ngc | `e59e0ebf810200a634c6063fcbdf3489635d7d3521b43e569f7251236a4548f6` | PASS | neutral f1200: Capcom Version displays Card Fighters' Clash title, portraits, and PRESS A BUTTON. |
| SNK vs. Capcom - Card Fighters' Clash - SNK Version (USA).ngc | `3c0e17694c9476fa8995b56b74a9f92966451025a5712ab8f9a7e08cffd86baf` | PASS | neutral f1200: SNK Version independently displays Card Fighters' Clash title, portraits, and PRESS A BUTTON. |
| SNK vs. Capcom - Card Fighters' Clash 2 - Expand Edition (Japan) (En) (1-25-17).ngc | `0bc35ba4c4b9fa560512399a7854e174d57f6b8ce49530a0df8d9b3365aaf64c` | INCONCLUSIVE | long_buttons f8400: Translated intro loop repeated team credits through 8,400 frames despite A/Option checks and a separate B/Option run; underlying game title/menu was not confirmed. |
| SNK vs. Capcom - The Match of the Millennium (USA).ngc | `70d77cefb8a99350a53790d04c23ad874e2ef2bc92d2bd4211ea4407c08c0bdc` | PASS | neutral f240: Interactive Main Menu shows Tourney, VS Mode, Olympic, Entry, Sparring and Record, after the branded intro. |
| Sonic the Hedgehog Pocket Adventure (USA).ngc | `86d592daafd3392b26246212da7e50fca400e9fb0c511eced30242881b9e781a` | PASS | neutral f1200: Sonic the Hedgehog Pocket Adventure logo, Sonic art, PRESS "A" BUTTON, and Sega copyright. |
