# Third-party material

VIModLoader's own code is under the GPL-3.0 ([LICENSE](LICENSE)). It is built with, or contains, the material below, each under its own licence. If you share the `.elf`, share this file and `LICENSE` with it.

**No game files and no mods are included.** `game/` holds addresses, short byte patterns to recognise a game version, and names; they only make sense next to your own copy of the game.

| What | Where | Licence |
|---|---|---|
| [ps5-payload-sdk](https://github.com/ps5-payload-dev/sdk), John Törnblom | linked into the `.elf` | GPL-3.0-or-later |
| [ViceHook](https://github.com/0x000NULL/vicehook), Ethan Aldrich: its interface, paint table and the shape of the shop lists (`host/core/shops.*`) | downloaded by `dependencies.sh`, compiled in | MIT, below |
| [VISE](https://github.com/letilav0/vise), letilav0: its public plugin headers | downloaded by `dependencies.sh`, compiled in | MIT, below |
| [VISE](https://github.com/letilav0/vise) 1.2.2: the shape of the table of its menu and what each function answers (adapted) | `port/pe/vise_menu.h`, `vise_menu.cpp` | MIT, below |
| [VISE](https://github.com/letilav0/vise) 1.2.2: the shape of its game UI table and what each function answers (adapted) | `port/pe/vise_gameui.h`, `vise_notice.cpp`, `vise_pictures.cpp` | MIT, below |
| [GoodLoader](https://github.com/xS3Cx/GoodLoader), xS3Cx: itself made from VIModLoader 0.34, this project. Some of its additions, adapted here in January 2027 | the files that say so in their first lines, among them `port/pe/guard.*`, `vicehook_pictures.cpp`, `vicehook_catalog.cpp`, `vicehook_capture.cpp`, `vicehook_phone.cpp`, `vise_weapon.cpp`, `vise_cars.cpp`, `vise_air.cpp`, `host/core/radio.*`, `scripts.*`, `phonebook.*`, `host/ui/swaps.*` and many of the Windows functions | GPL-3.0 |
| Second controller, swagboy1612598-ux ([issue 104](https://github.com/flashierpeak/VIModLoader/issues/104)): how the pad of a second signed-in user is found and read (rewritten) | `host/ui/second_pad.*`, `payload/blob/pads.*` | GPL-3.0-or-later |
| [gta-vi-data-dumps](https://github.com/DurtyFree/gta-vi-data-dumps), DurtyFree: names of vehicles and peds (facts) | `port/dll/game_names.cpp` | facts only, no file copied |
| [Kerosene](https://github.com/ACDevkit/Kerosene): which picture shows each item, table by afkarxyz | `port/dll/game_names.cpp` | MIT, below |
| [bcpack-rs](https://github.com/Ahmet-Dedeler/bcpack-rs), Ahmet Dedeler, and silicon-rans, Microsoft: inside ViceHook's picture reader | downloaded by `dependencies.sh` with ViceHook, compiled in | MIT; their notices are in that file |
| [GTAmari](https://github.com/StackOwOFlow/gtamari), StackOwOFlow, and [its PS5 version](https://github.com/rigid94/gtamari), rigid94: how the game keeps its map | `port/pe/pc_map.cpp` (written anew from what they found) | MIT, below |
| [OpenLeonidaMenu](https://github.com/jamesst20/OpenLeonidaMenu), James St-Pierre: entering a script of the game and running one of its methods (adapted), and where those functions are | `port/pe/pc_invoke.cpp`, `game/*/host_invoke.h` | MIT, below |
| GTA VI NativeDB, from ScriptHook VI: names and ids of the natives (adapted: turned into tables with the PS5 addresses) | `game/*/host_all_natives.h`, `host_pc_natives.h`, `vise_natives.h`, `natives_gen.h` | [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) |
| [stb_image, stb_truetype](https://github.com/nothings/stb), Sean Barrett | downloaded by `dependencies.sh`, compiled in | MIT or public domain |
| [minimp3](https://github.com/lieff/minimp3), lieff | `host/core/minimp3` | CC0 1.0 |
| [Selawik](https://github.com/microsoft/Selawik), Microsoft | `game/common/host_font.h` (drawn from it) and downloaded by `dependencies.sh` | SIL OFL 1.1 |
| [Anton](https://github.com/googlefonts/AntonFont), The Anton Project Authors | downloaded by `dependencies.sh`, built into the loader | SIL OFL 1.1 |
| [Barlow](https://github.com/jpt/barlow), The Barlow Project Authors | downloaded by `dependencies.sh`, built into the loader | SIL OFL 1.1 |
| [Gajraj One](https://github.com/googlefonts/gajrajone), The Gajrajone Project Authors | `payload/screen/fonts` | SIL OFL 1.1, [OFL.txt](payload/screen/fonts/OFL.txt) |

Learned from, no code copied: [OpenLeonidaMenu](https://github.com/jamesst20/OpenLeonidaMenu) (entering through data on firmware 14.42) and psstats (how a home-screen tile is registered), both MIT.

GTA VI and its marks belong to Rockstar Games / Take-Two Interactive. PlayStation and PS5 belong to Sony Interactive Entertainment. This project is not affiliated with any of them.

## ViceHook

```
MIT License

Copyright (c) 2026 Ethan Aldrich

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```

## VISE

```
MIT License

Copyright (c) 2026 letilav0

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```

## GTAmari

```
MIT License

Copyright (c) 2026 Ethan Aldrich
Copyright (c) 2026 StackOwOFlow

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```

## Kerosene

```
MIT License

Copyright (c) 2026 ACDevkit and the Kerosene contributors (https://github.com/ACDevkit/Kerosene, https://kerosene.gg)

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```

## OpenLeonidaMenu

```
MIT License

Copyright (c) 2026 James St-Pierre

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```
