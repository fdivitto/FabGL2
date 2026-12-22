# Included programs

The Apple II app includes these programs in its firmware. `tools/make_programs.py` makes the disks from the sources of
this folder and writes `main/programs/*.h` and `main/programs.h`; `--disks <folder>` also writes the `.dsk` images.

| Program | Author | License | Source |
|---|---|---|---|
| All the `.bas` and `.s` files | Fabrizio Di Vittorio | GPL 3.0 (as FabGL) | this folder |
| Honey Run (`12_honeyrun.dsk`, unchanged) | Kenneth Ban | MIT | https://github.com/kennethban/honey-run-apple2 |

The ROM of the firmware (`main/roms.h`) is OpenII 1.0.5 (https://github.com/cshepherd/openii), MIT license.

License texts:

- GPL 3.0: `LICENSE` in the root of the FabGL repository.
- Honey Run: [LICENSE-HoneyRun.txt](LICENSE-HoneyRun.txt).
- OpenII, and the Microsoft BASIC it derives from: [LICENSE-OpenII.txt](LICENSE-OpenII.txt).

DOS 3.3 and ProDOS are not included (copyright of Apple): the disks start with a small loader written for this app.
