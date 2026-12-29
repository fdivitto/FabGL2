# Included programs

The CPC464 app includes 17 free programs in its firmware (menu **Included Programs**), as tape images (`.cdt`).
`tools/make_programs.py` makes `main/programs/*.h` and `main/programs.h`: it downloads the tapes published by the
authors (checking their SHA-256) and tokenizes the BASIC listings of this folder.

## Programs of other authors

The tape images are the ones published by the authors, unchanged. The complete source code is in their repositories.

| Program | Author | License | Source code | Revision |
|---|---|---|---|---|
| Red Planet | Salva Cantero (SalvaKantero) | GPL 2.0 | https://github.com/SalvaKantero/RedPlanet_CPC | `f662b5573aaa` |
| Sorcerers | Salva Cantero (SalvaKantero), music by McKlain | GPL 3.0 | https://github.com/SalvaKantero/Sorcerers_CPC | `94831524bb6a` |
| Red Sea | Gameroid: Ángel Jesús Terol Martínez, Raquel González Romá, Carla Maciá Díez | GPL 3.0 | https://github.com/shiryuko/redsea | `1c17b8b5312f` |
| The Wrath of the MCPC | LambdaMikel | GPL 3.0 | https://github.com/lambdamikel/the-wrath-of-the-mcpc | `24e8f1eee70c` |
| Amstrad Diagnostics 1.3 | Noel Llopis | MIT | https://github.com/llopis/amstrad-diagnostics | release `v1.3` |

- GPL 3.0: `LICENSE` in the root of the FabGL repository (the same license as FabGL).
- GPL 2.0 (Red Planet): [LICENSE-GPL-2.0-RedPlanet.txt](LICENSE-GPL-2.0-RedPlanet.txt). The cover artwork of Red Planet
  is not covered by that license: it is not part of this repository.
- MIT (Amstrad Diagnostics): [LICENSE-MIT-AmstradDiagnostics.txt](LICENSE-MIT-AmstradDiagnostics.txt).
- The loading screen of Sorcerers is adapted by its author from the image "Beautiful Castle", designed by 0melapics /
  Freepik (Freepik License, attribution required).

## Original programs

The BASIC listings `NN_name.bas` are part of FabGL (copyright Fabrizio Di Vittorio, GPL 3.0). They are plain text: the
first lines (`#title:`, `#desc:`, `#keys:`...) are read by the script, the others are Locomotive BASIC 1.0. To add a
program, write a new `.bas` file and run:

```bash
python3 tools/make_programs.py
```

`--tapes <folder>` also writes every program as a `.cdt` file, for other emulators.
