# Included games

The MSX app includes seven free MSX1 games in its firmware (menu **Included Games**). They are the ROM images
published by their authors, unchanged; `tools/make_programs.py` downloads them from the releases below, checks their
SHA-256 and writes `main/programs/*.h` and `main/programs.h`.

| Game | Author | License | Source code and releases | ROM image |
|---|---|---|---|---|
| X-Spelunker | Santi Ontañón | GPL 3.0 | https://github.com/santiontanon/xspelunker | `spelunk-en.rom` 1.4.3 |
| Tales of Popolon | Santi Ontañón | GPL 3.0 | https://github.com/santiontanon/talesofpopolon | `ToP-en.rom` 1.3.1 |
| Transball | Santi Ontañón | GPL 3.0 | https://github.com/santiontanon/transballmsx | `transball-en.rom` 1.3.2 |
| XRacing | Santi Ontañón | GPL 3.0 | https://github.com/santiontanon/xracing | `xracing.rom` 1.0.5 |
| The Menace from Triton | Santi Ontañón | Apache 2.0 | https://github.com/santiontanon/triton | `triton.rom` 1.2 |
| Westen House | Santi Ontañón | Apache 2.0 | https://github.com/santiontanon/westen | `westen1.3.1.rom` 1.3.1 |
| Edelweiss | Manuel Martinez Torres | MIT | https://github.com/MartinezTorres/Edelweiss | `weiss.rom` 0.01 |

The complete source code of each game is in its repository. License texts:

- GPL 3.0: `LICENSE` in the root of the FabGL repository (the same license as FabGL).
- Apache 2.0: [LICENSE-Apache-2.0.txt](LICENSE-Apache-2.0.txt).
- MIT (Edelweiss, with its copyright notice): [LICENSE-MIT-Edelweiss.txt](LICENSE-MIT-Edelweiss.txt).

Each game shows its own controls on its title screen; most use the cursor keys and `Space` (the joystick of port 1
works too). Tales of Popolon uses `M` (or trigger B) for the password.
