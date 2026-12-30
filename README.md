# BTSwitch 2: quick menu for the PSP 3000 internal Bluetooth mod (ARK-4)

BTSwitch 2 is an ARK-4 kernel plugin for the V2 internal Bluetooth mod on the PSP 3000. The mod has no switch and no button on the shell: the plugin powers the module, pairs it and switches the sound, from a quick menu in the XMB and in games.

> **Note:** this plugin does not add Bluetooth to the PSP. It needs the V2 hardware mod (see [Requirements](#requirements)).

> **Not the same mod as [psp-btswitch](https://github.com/RetroMasta/psp-btswitch).** The V1 uses a physical switch and a PAIR button, and its plugin only picks the output. BTSwitch 2 needs the V2 wiring and **does not work on the V1 mod**.

![BTSwitch 2 quick menu in the XMB](images/quick-menu.jpg)

## Features

- **Quick menu** (top panel) in the XMB and in games: Bluetooth on/off, Pair, Speakers, Settings.
- **"Connected" / "Disconnected" badge**, sound back to the speakers when the earbuds disconnect, back to Bluetooth when they reconnect.
- **Module fully off when not needed**: powered from the battery only when Bluetooth is on, cut at sleep and power-off, back on at wake. Auto-off after 1 min without earbuds.
- **Pair / change device** from the menu (no button to drill in the shell).
- **Settings**: toggle with (sound button ×2, Wi-Fi switch, both, off), language (English / French), sounds (all, connection only, none), in-game badge (icon + text, icon only, hidden), theme (modern or retro, dark or light, colours, opacity).

| Settings | Badge |
| --- | --- |
| ![Settings](images/settings.jpg) | ![Connected badge](images/badge-connected.jpg) |

### Themes

Modern or Retro style, Dark or Light, for the quick menu, the settings and the badges. Icon colours and badge opacity are adjustable too.

![The 4 themes: Modern and Retro, Dark and Light](images/themes.png)

*Rendered from the plugin's own drawing code, on a plain background.*

## Earbuds

Tested by the author: Moondrop Space Travel 2 (game mode) and AirPods 1st gen, with about the same latency by ear (not measured). AirPods 2: reported working by the module seller, not tested here. **AirPods Pro 2: they connect but stay silent** (module firmware limit, no fix found).

## Requirements

- PSP 3000 with ARK-4 (tested on firmware 6.61, TA-093 board).
- The V2 hardware mod: a KCX_BT_EMITTER module powered from the battery through a MOSFET switch driven by the 3.3 V accessory line, remote port contact 8 wired to CONNECT (pairing), and LINK wired to headphone detect (connected state). Wiring diagram and build notes: [Reddit post](REDDIT_LINK).

Other PSP models, boards and setups are untested.

**Limit:** the PSP only powers contact 8 when headphones are detected, so "Pair" works once a device is already connected (to change device). A known device reconnects by itself when Bluetooth is turned on.

## Plugin install

1. Copy `plugin/btswitch.prx` to `ms0:/SEPLUGINS/`.
2. Add this line to `ms0:/SEPLUGINS/PLUGINS.TXT`:
   `always, ms0:/SEPLUGINS/btswitch.prx, on`
3. Fully power off the PSP and turn it back on (ARK only reads the list at boot).
4. Open the quick menu with **R + START** in the XMB or in a game.

Do not run it together with the V1 btswitch (same file name, different plugin).

## Settings file

`ms0:/SEPLUGINS/btswitch.ini` is written by the menu; editing it by hand is optional. The file comments list every key: `bt`, `langue` (en/fr), `wlan`, `double`, `icone`, `icone_jeux`, `style` (moderne/retro), `theme` (sombre/clair), `texte`, `couleur_bt`, `couleur_hp`, `couleur_alerte`, `fond`, `sons`.

## Troubleshooting

The log `ms0:/SEPLUGINS/btswitch.log` starts with `start v8.10f (...)`: it confirms the version loaded and shows each feature as `ok`, `off` or `INTROUVABLE` (not found).

## Build

Requires the [pspdev toolchain](https://github.com/pspdev/pspdev). In `plugin/src/`, run `make`. The menu and badge graphics are pre-rendered in `menu2.h` and `badges.h` by `gen-menu2.py` and `gen-badges.py` (Python + Pillow).

## Credits

- Plugin by RetroMasta, developed with Claude (Anthropic).
- Hardware mod based on the wiring by [Mundo Yakara](https://www.mundoyakara.com/2022/08/mod-audio-bluetooth-en-psp-3000.html).
- Uses the ARK-4 SystemControl API.

## License

MIT, see `LICENSE`.
