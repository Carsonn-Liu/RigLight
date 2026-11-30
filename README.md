# RigLight

**Download:** the ready-to-run exe is on the [Releases page](https://github.com/Carsonn-Liu/RigLight/releases/latest).

A small Windows tray app that sets **one color, effect and brightness for every RGB part of a PC**
and turns them all off and on in one click. It replaces GIGABYTE Control Center for lighting.

> This is a modified version of [RigLight by Anatoliy Rakhman](LICENSE) (MIT), adapted to a
> different machine: a GIGABYTE B650E board with IT5701/5702 Fusion 2, ADATA XPG DDR5 with ENE
> RGB controllers, and a GIGABYTE RTX 4070 Ti SUPER. The original Corsair iCUE path is still in
> the code but is not used on this machine.

## Supported hardware (this fork)

| Part | How | Status |
|---|---|---|
| GIGABYTE **B650E AORUS PRO X USB4**, Fusion 2 `048D:5702` (IT5701): onboard zones + 2 ARGB headers | USB HID. ARGB fans use direct pixels (GRB) | Tested |
| **ADATA XPG Lancer RGB DDR5** (ENE `AUDA0-E6K5`, SMBus 0x71/0x73) | ENE registers through the `CTIIO` kernel driver, same bytes as GCC / XPG PRIME | Tested |
| GIGABYTE **RTX 4070 Ti SUPER GAMING OC** (`10DE:2705`, subsys `1458:413C`) | NVAPI I²C 0x71, GCC "simple id 18" packets (areas 1/4/5, banked colors) | Tested |
| Anything else | — | Not supported; see [AGENTS.md](AGENTS.md) to adapt it |

Safety: every write goes through an allow-list. Controller flash, calibration, LED-count and
"save" commands (Fusion 2 `0x5E/0x47/0x33/0x34`, GPU `0xAA`, ENE `0x80A0=0xAA`) are never sent.
For RAM, only the documented lighting registers are written, and only after the controller has been
positively identified. SPD/PMIC addresses are never touched.

## Requirements

- Windows 10/11, run as administrator (the exe asks for elevation; needed for SMBus/NVAPI).
- The `CTIIO` driver (`CtiIo64.sys`, installed by ENE's DRAM RGB package, e.g. with GIGABYTE
  Control Center or XPG PRIME). If you uninstall those packages, keep a copy of
  `C:\Windows\System32\drivers\CtiIo64.sys` and re-register it:
  `sc create CTIIO type= kernel start= system binPath= System32\drivers\CtiIo64.sys`.
- Uninstall or disable GIGABYTE Control Center (it fights over the controllers), and turn off
  Windows *Dynamic Lighting*.

## Use

- **Left-click** the tray bulb: open/close the panel. **Right-click**: on/off, panel, *Start with
  Windows*, quit.
- Panel: power toggle, device status (Board / Fans / RAM / GPU), Static / Breathing / Rainbow,
  8 presets + up to 7 saved colors (`+` saves, right-click removes), inline HSV picker and hex
  input, brightness, and a **Board · Fans · GPU vs RAM** balance slider (default 60 %, because
  GCC also drives those parts below full while the DIMMs run at 100 %).
- Mouse wheel = brightness (on the balance slider: balance; on the hue bar: hue). Arrow keys =
  brightness, Space = on/off, Esc = close.
- When RigLight quits, static colors stay on the hardware (the ARGB headers stay on direct pixels
  so the GRB fans keep the right color); rainbow is handed back to the controllers' own effect.

Command line:

```
RigLight.exe --set off | on | static:RRGGBB[:pct] | breathing:RRGGBB[:pct] | rainbow[:pct]
RigLight.exe --probe [file]                 read-only device report
RigLight.exe --snapshot out.png [picker] [light]   render the panel to a PNG (dev aid)
```

Settings live in `%APPDATA%\RigLight\settings.ini` (`on`, `color`, `effect`, `brightness`,
`board_gain`, `favorites`, advanced `mem_green_gain` / `mem_cyan_green_gain`). The file is watched
and changes are applied live.

## Build

Windows, MinGW-w64 g++ (WinLibs GCC), CMake ≥ 3.20, Ninja:

```
build.bat
```

`build.bat` downloads Corsair's iCUE SDK headers from its official release (not redistributable,
so not in this repo), builds, and runs the unit tests (~100, all pure `src/core` logic).

## Layout

- `src/core`: pure, unit-tested logic. Light state and settings, effect math, Fusion 2 / GPU / ENE
  packet scripts (byte-exact tests) with their allow-lists, panel layout and hit testing,
  HSV and hex input, status text.
- `src/win`: Win32 code. HID, CTIIO SMBus, NVAPI, the single animation thread, tray, Direct2D
  panel, sleep/resume handling.
- Protocol notes: [docs/fusion2-protocol.md](docs/fusion2-protocol.md). Original design notes are
  in `docs/superpowers/`.

## Credits and disclaimer

Original RigLight © 2026 Anatoliy Rakhman, MIT (see [LICENSE](LICENSE)). Protocol knowledge comes
from reading [OpenRGB](https://gitlab.com/CalcProgrammer1/OpenRGB) (GPL; no code copied) and from
observing the vendors' own libraries. The vendors' code is not included.

Not affiliated with GIGABYTE, ADATA, ENE, NVIDIA or Corsair. It talks directly to lighting hardware.
Use at your own risk, with no warranty.
