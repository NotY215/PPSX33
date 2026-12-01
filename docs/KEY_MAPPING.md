# Key Mapping

<p align="center">
  <img src="../assets/PPSX33%20PS3%20Controller%20Key%20Mapping.png" alt="PPSX33 PS3 controller keyboard key mapping reference" width="100%" />
</p>

PPSX33's per-game controller bindings are configured with the Qt 6 **Modify.exe** application. Modify.exe reads and writes a `keymap.json` file beside the game executable. The current implementation does not use the former C# WinForms or WebView2 Controller Studio.

## Default bindings

| PS3 control | Default keyboard binding |
| --- | --- |
| Left Stick Left | Left Arrow |
| Left Stick Down | Down Arrow |
| Left Stick Right | Right Arrow |
| Left Stick Up | Up Arrow |
| Right Stick Left | H |
| Right Stick Down | J |
| Right Stick Right | K |
| Right Stick Up | U |
| Start | V |
| Select | Space |
| PS Button | Backspace |
| Square | A |
| Cross | Z |
| Circle | X |
| Triangle | S |
| D-Pad Left | Numpad 4 |
| D-Pad Down | Numpad 5 |
| D-Pad Right | Numpad 6 |
| D-Pad Up | Numpad 8 |
| R1 | R |
| R2 | Right Ctrl |
| R3 | Left Ctrl |
| L1 | L |
| L2 | Right Shift |
| L3 | Left Shift |

These defaults are defined in the current `src/tools/modify/modify_main.cpp` implementation.

## Editing bindings

1. Open `Modify.exe` from the game folder.
2. Open the **Controller** tab.
3. Edit the value for each control.
4. Select **Save keymap** to write `keymap.json`.
5. Select **Reset to default** to restore the built-in defaults.

The Modify application stores the mapping beside the game executable, rather than in the old `%APPDATA%/PPSX33/settings.json` GUI settings location.

## Runtime behavior

Modify.exe saves the keymap before launching the selected game executable. The runtime's end-to-end input behavior remains subject to the current pad polling and HLE implementation; the existence of a configurable keymap does not establish full controller compatibility for every title.

## Related

- [USER_MANUAL.md](../USER_MANUAL.md)
- [STRUCTURE.md](../STRUCTURE.md)
- [ROADMAP.md](../ROADMAP.md)
