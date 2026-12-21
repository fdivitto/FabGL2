# Developing

Programming on the board: FabBASIC, a structured BASIC with its IDE (code editor, Immediate pane, help, examples), and a runner that starts a BASIC program at power on.

Every folder here is a standalone ESP-IDF project with its own README (usage, keys, required hardware).

| App | Description | Uses |
|---|---|---|
| [FabBASIC](FabBASIC) | IDE with a code editor with syntax coloring and a structured BASIC (no line numbers): graphics, sprites, sound, SD card, network | SD card, WiFi (optional) |
| [FabBASICRunner](FabBASICRunner) | Runs a FabBASIC program at power on, without the editor (Snaker, the snake game); shows how to load it from the SD card and give the program the SD card and WiFi | SD card, WiFi (both optional, in comments) |

FabBASIC is part of the library (`FabBasic` interpreter, `BasicRuntime` commands, `uiCodeEditor` control): any application can use it as its scripting language (see "Scripting with FabBASIC" in the User Guide). The [FabBASIC Manual](../../docs/fabbasic/FabBASIC_Manual.pdf) teaches the language and describes every command (Italian translation: [Manuale FabBASIC](../../docs/fabbasic/FabBASIC_Manuale.pdf)).

See [the list of all the apps](../README.md) and [Building the apps](../../README.md#building-the-apps) in the main README.
