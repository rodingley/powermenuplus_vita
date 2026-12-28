# Power Menu Plus for PS Vita

The PS Vita's power-off screen with a Restart button, opening after half a second, built from the Vita's own parts. PS Vita plugin by rodi.

![Restart, Power Off and Cancel on the PS Vita's power-off screen](images/power_off_screen.png)

- **Restart:** the screen now has Restart, Power Off and Cancel. Restart works from the home screen and from inside a game. The PS button still closes the screen, and Power Off and Cancel do what they always did.
- **Faster opening:** hold the power button for half a second, instead of two. A quick press still puts the Vita in standby.
- **PS TV:** Restart is on its power-off screen too, under Standby and Power Off, with a text that says what it does. Its power button works as before.

![Standby, Power Off and Restart on the PS TV's power-off screen](images/ps_tv_screen.png)

The PS TV's screen, shown on a PS Vita.

Everything on it is Sony's. The button, its sound and the restart are the system's own, used while it runs, and no Sony files ship with the plugin. Only the words are in the plugin itself:

- the button: the one this screen has on the PS TV, for Standby, in the blue of Sony's shared buttons, with the same press sound as Power Off;
- the layout: on the PS Vita, three buttons in a column, 24 px apart, as in Sony's own messages with three buttons;
- the words: Sony's own for restarting, in all 20 of the Vita's languages;
- the restart: the system's own, with the same steps as Power Off;
- the half second: the system's own setting for how long the power button is held.

It works by touch, with the D-pad and with the Enter button your Vita uses (X or Circle).

## Download and install

Get `PowerMenuPlus.suprx` from the [Releases](../../releases) page. PS Vita and PS TV, every homebrew firmware, 3.60 to 3.74, with taiHEN: tested on a PCH-1000 with 3.65, the PS TV's screen too; checked against every firmware from 3.60 to 3.74. The plugin checks SceShell before hooking it, and on a firmware it doesn't know it leaves the screen as it is.

1. Copy `PowerMenuPlus.suprx` to `ur0:tai/`.
2. Add it under `*main` in `ur0:tai/config.txt`:

   ```
   *main
   ur0:tai/PowerMenuPlus.suprx
   ```

3. Restart the Vita.

To remove it, delete that line and restart. If the Vita ever won't start, hold L while it boots: Ensō then skips all plugins.

### Updates

The plugin keeps itself up to date. Once a boot, about three minutes after the Vita starts, it asks this repository for its latest release (if Wi-Fi isn't connected yet, it waits for it). When there is a newer version, it downloads it in the background and puts it in place of the old one; the new version starts with the next restart. There is no pop-up and nothing to press.

To update straight away: restart the Vita, keep it on Wi-Fi for 5 minutes, then restart it again.

An update is only installed when it has downloaded whole. If three checks in a row are cut short (the Vita turned off during them, say), that version stops checking, so an update can never get in the way of starting the Vita.

### Files on the Vita

In `ur0:tai/`:

- `PowerMenuPlus.suprx`: the plugin;
- `PowerMenuPlus_log.txt` (and `_log_prev.txt`, the boot before): the screen opening, the update check, and anything that went wrong;
- `PowerMenuPlus_update.txt`: the update check's notes (which version, how many checks were cut short, the last version installed).

### Reporting a problem

Send your model, your firmware (Settings > System > System Information), a screenshot of the screen (PS + START), and `ur0:tai/PowerMenuPlus_log.txt` and `ur0:tai/PowerMenuPlus_log_prev.txt` in a [GitHub issue](../../issues), or on Discord to `rodingley`. Reports from a PS TV help most, as it hasn't been tried on one yet, then other firmwares and the PCH-2000.

## Building from source

You need [VitaSDK](https://vitasdk.org) with taiHEN's stubs (`vdpm install taihen`), and Python 3 and your computer's own C++ compiler for the checks. Then:

```
mkdir build && cd build
cmake -DFIRMWARE_CHECK=OFF ..
make
```

The result is `build/PowerMenuPlus.suprx`.

`FIRMWARE_CHECK` checks the plugin against every firmware from 3.60 to 3.74. It needs each firmware's unpacked files and isn't in this repository, so it is off here.

With VitaShell's FTP on (SELECT in VitaShell), `make send` builds the plugin, puts it in `ur0:tai/` and adds its line to `config.txt` if it isn't there (keeping a copy of yours first), and `make log` brings back its log. With VitaShell's USB mode on and the Vita plugged in, `make log` brings back any new screenshots instead (deleting them from the Vita). Set the Vita's IP once with `cmake -DVITA_IP=192.168.1.20 ..`.

### Publishing a new version

1. Raise `VERSION` in `CMakeLists.txt` and the version in `exports.yml` (`1.0` → `1.1`, ...).
2. `make release` builds and copies the plugin to `release/PowerMenuPlus.suprx`.
3. Commit and push, then publish a GitHub release tagged `v` + that version (`v1.1`, ...) with the `.suprx` attached.

The auto-updater reads the latest release's tag and downloads `release/PowerMenuPlus.suprx` at that tag through api.github.com (the Vita cannot make secure connections to GitHub's release file servers).

## How it works

| File | What it does |
| --- | --- |
| `src/main.c` | Hooks the power-off screen, adds the button in Sony's style, lays out the three and shortens the hold |
| `src/sony_code.h` | Finds the Vita's own restart in SceShell, checking each step |
| `src/updater.cpp`, `src/update_certs.h` | The auto-updater: checks GitHub, downloads a new version and puts it in place |
| `src/paf_call.h` | Passes numbers with decimals the way Sony's code reads them |
| `src/sysmem_stub.S` | A system function the plugin calls that VitaSDK doesn't link for plugins |
| `tools/send.sh`, `tools/fetch_log.sh` | `make send` and `make log` |
| `tools/check_centring.py`, `tests/centring/` | Measures the buttons on screenshots: they must be dead centre |
| `tests/calls/` | Checks on every build that those numbers are passed the right way |
| `tests/updates/` | Checks on every build that only a whole download is installed |
| `tests/check_sony_code.c` | Runs the search for the Vita's restart on every firmware's SceShell |
| `tests/firmware/misses.json` | Mistakes the firmware check must keep catching |

## Legal notice

This is an unofficial, non-commercial project. It is not made, endorsed, sponsored or approved by Sony Interactive Entertainment, and is not affiliated with it in any way.

"PlayStation" and "PS Vita" are trademarks of Sony Interactive Entertainment. All trademarks belong to their respective owners and are used only to describe what this software works with.

No Sony files are included in this repository or its releases: the plugin reads the Vita's own parts from the Vita while it runs.

The software is free and must not be sold. It is provided "as is", without warranty of any kind; use it at your own risk.

If you are a rights holder and have a concern about this project, please open an issue or contact the author and it will be dealt with promptly, including removal if you ask.

## Credits and licences

- Power Menu Plus: rodi - Instagram `@rodingley`, Discord `rodingley`
- Support rodi's work on [Ko-fi](https://ko-fi.com/N0Q52CZPS1).
- Names of the PAF functions: [ScePaf-RE](https://github.com/GrapheneCt/ScePaf-RE) by GrapheneCt
- Root certificates for the update check (`src/update_certs.h`): the Mozilla list, as Debian's ca-certificates ships it

The plugin's own code is (c) 2026 rodi, under its own licence ([`LICENSE`](LICENSE)): you may read it, learn from it and change it for yourself, but not share changed versions or sell it. If it breaks, is reported in an issue here and gets no fix or reply for 12 months, anyone may share a fixed version under another name, with credit.
