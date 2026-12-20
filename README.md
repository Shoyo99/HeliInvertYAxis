# HeliInvertYAxis

**v1.0** / GTA VI 1.0.2.1 / Windows x64 / [Vodka](https://github.com/skuza-oss/vodka)

HeliInvertYAxis inverts pitch (Y-axis) controls **only while you pilot a helicopter** so that helicopters respond to the same Y-axis input in the opposite direction from other aircraft. It works with controllers and keyboard pitch bindings, including custom keys. Planes and other aircraft keep their original controls.

HeliInvertYAxis does not conflict with the game's built-in aircraft Y-axis inversion setting. The setting continues to work as usual.

The mod leaves throttle, roll and camera controls unchanged. It activates automatically and adds no menu or hotkey.

## Installation

Close the game and remove any previous version of this mod. **Install only one of the two files below.**

| Loader | File in the release archive | Destination beside `vodka.exe` |
| --- | --- | --- |
| Vodka native mods (recommended) | `mods/HeliInvertYAxis.dll` | `mods/` |
| VISE on Vodka (experimental) | `optional/HeliInvertYAxis.asi` | `plugins/` |

Enable the selected loader in Vodka. For keyboard input, enable **Keyboard vehicle controls**. The native DLL works without VISE.

## Verification and removal

Check `HeliInvertYAxis.log` beside the plugin for `READY`, then `ACTIVE` in the helicopter pilot seat.

To uninstall, close the game and remove the plugin.

## Build and test

On Linux x86-64 with Python 3, GCC, LLVM 19 and GNU binutils, run the following commands from the repository root.

```sh
python3 src/build.py
mkdir -p optional
cp mods/HeliInvertYAxis.dll optional/HeliInvertYAxis.asi
sh tests/run.sh
```

## License

HeliInvertYAxis is licensed under the GNU General Public License (GPL-3.0) or any later version.
