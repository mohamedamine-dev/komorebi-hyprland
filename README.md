# Komorebi — A Living Hyprland Desktop

*Sunlight follows your city. Click a maple to send a handful of leaves drifting past the pagoda.*

![Sunset with a lit pagoda, glass forecast card, translucent Noctalia bar and floating dock](assets/screenshots/sunset.png)

**[Quick install](#quick-install-interactive) · [Gallery](#gallery) · [Requirements](#requirements) · [Manual setup](#manual-setup) · [Location](#set-your-location) · [Tuning](#customization) · [Rollback](#rollback)**

Komorebi is a visual layer for **Lua Hyprland and Noctalia 5**. Bring your own bindings, input settings, monitors and wallpaper. The reference laptop has an **i5-8250U, Intel UHD 620 and 7.6 GiB of RAM**.

- **Four skies.** Dawn, day, sunset and night follow local sunrise and sunset. Warm window lights come on at dusk. Stars appear above the ridgeline.
- **A quiet desktop.** Click a tree for an autumn leaf burst. The glass card combines a 12-hour clock, a five-day forecast and a playback visualizer that disappears in silence.
- **Noctalia throughout.** A translucent top bar, floating pill dock, matching launcher and notifications share the plum, peach and gold palette.
- **Ink Bloom dashboard.** Weather, system details, media, CPU, RAM, disk and notification counts surround a stacked clock. The login box has Caps Lock and keyboard layout indicators over a pre-blurred scene.
- **Two idle stages.** One color ASCII snapshot at three minutes, then Noctalia’s session lock at five. Move the pointer or press a key to dismiss the snapshot. Once locked, authenticate normally.

## Quick Install (Interactive)

For Arch or CachyOS with Lua Hyprland, Noctalia 5 and Git. Run as your desktop user in Bash.

```bash
git clone https://github.com/mohamedamine-dev/komorebi-hyprland.git && cd komorebi-hyprland && ./install.sh
```

Prefer to inspect first? Clone the repository, enter its directory, then run `./install.sh --dry-run`. This lists dependencies, conflicts and possible targets without prompting, writing files or starting services. Review [install.sh](install.sh), the [setup helper](tools/installer.py) and [rollback](tools/rollback) before proceeding.

1. **Check prerequisites.** The installer prints missing Arch packages and exits. It never runs sudo or installs packages. After resolving dependencies, rerun `./install.sh` from the clone. Use the default XDG paths. Symlinked destinations and running Komorebi units block replacement.
2. **Choose your settings.** Supply a city, decimal coordinates and [IANA timezone](#set-your-location), or keep an existing location file. Provide a local [wallpaper](assets/wallpaper/README.md) of at least 1920×1080 for best results. Press Enter to skip artwork. The installer detects a single active output or asks for the dashboard connector.
3. **Review before writing.** Confirmation defaults to no. The installer backs up selected files under `~/.local/state/komorebi-backups/<timestamp>/` and prints an executable rollback command twice. It stages compilation and asset generation before applying files. Existing plugin IDs are retained. Check saved Noctalia overrides if the theme does not appear.
4. **Choose services.** On a healthy single-output session with artwork, desktop and idle activation are separate opt-ins. Test native unlock before opting into idle. Active competing idle daemons block idle setup. The veil runs only on demand after a snapshot. It has no standalone enable step.
5. **Add this one line** to your existing `~/.config/hypr/hyprland.lua` if absent. The installer leaves the main file and all input and monitor settings alone.

```lua
require("config.komorebi")
```

If you skipped the wallpaper, generate just the local artwork later from the clone. This creates a separate backup. Substitute your actual image path.

```bash
./install.sh --assets "$HOME/Pictures/pagoda-sunset.jpg"
```

Continue with [Start and verify](#start-and-verify), skipping service commands you declined or already ran. The remaining manual installation steps are an alternative to the installer.

**Undo an interactive install** by running the exact rollback path printed during setup. Undo multiple runs newest first. Rollback disables units enabled by that run, restores journaled files and keeps displaced versions in the backup’s `removed/` folder. It can restore saved Noctalia settings when setup activated the desktop. Remove only the Lua import you added, then reload your shell. Use the [manual rollback](#rollback) only for a manual installation.

## Gallery

| Dawn | Day |
| --- | --- |
| ![Dawn over violet hills](assets/screenshots/dawn.png) | ![Blue daylight and autumn trees](assets/screenshots/day.png) |
| **Sunset** | **Night** |
| ![Gold and pink sunset](assets/screenshots/sunset.png) | ![Starlight and amber temple windows](assets/screenshots/night.png) |
| **ASCII idle** | **Lock dashboard** |
| ![Color ASCII snapshot of the desktop](assets/screenshots/ascii-idle.png) | ![Ink Bloom layout on the night scene](assets/screenshots/lock-screen.png) |

<details>
<summary>Leaf burst · renderer preview</summary>

![Autumn leaves released from two tree canopies](assets/screenshots/leaves-burst.png)
</details>

The four desktop captures switch the lighting while the clock shows actual capture time. The Wi-Fi name and media artwork/title are masked. The ASCII renderer used the sanitized sunset capture. The lock preview runs the dashboard in an isolated session with a guest label, sample weather and empty media and notifications.

## Requirements

Tested on CachyOS with Lua Hyprland 0.57.2 and Noctalia 5.8.0 (native TOML, plugin API 52). Arch users need a comparable session. This layout targets **one 16:9 output**, designed at 1920×1080 and 1.25 display scale with Noctalia at 1.0. It leaves your scales unchanged. Multiple active outputs pause the overlay.

| Component | What it does |
| --- | --- |
| Hyprland, Noctalia, systemd user session, D-Bus | Compositor events, shell, weather, native authentication and services |
| GCC with C++20, pkgconf, Wayland protocols, Cairo, GLib, json-c, libpulse | Build and run the overlay with PulseAudio or PipeWire’s Pulse server |
| Bash, coreutils, util-linux, Python 3.11+ and tzdata | Helpers, locking, TOML parsing and timezone calculations |
| FFmpeg, Noto Sans and Noto Sans Mono | Offline image preparation, labels and ASCII |
| hypridle 0.1.8 or later, grim, jq, libnotify, grep, findutils | Idle events, one-shot capture, data queries and failure alerts |
| Power Profiles D-Bus service | Enables live effects outside Power Saver. Check with `powerprofilesctl get`. |
| [Open-Meteo](https://open-meteo.com/en/pricing) | Noctalia fetches weather and solar times. Free for noncommercial use without an API key. |

## Manual setup

Skip these manual steps if you used the interactive installer. Review the files and run each step in Bash from the repository root. Stop on errors. These instructions assume the default XDG directories. Keep an existing working Hyprland and Noctalia session, including its lock-before-suspend policy.

### 1. Back up first

Keep the printed backup path. This local archive may contain private settings. Keep it outside Git.

```bash
(
  set -eu
  umask 077
  b="$HOME/.local/state/komorebi-backups/$(date +%Y%m%d-%H%M%S)-manual"
  mkdir -p "$b"
  cd "$HOME"
  paths=(.config/hypr .config/noctalia)
  for p in .local/state/noctalia/settings.toml .config/komorebi \
    .local/share/komorebi-desktop .local/share/noctalia/plugins/komorebi-lock \
    .config/systemd/user/komorebi{,-idle,-veil}.service; do
    if [[ -e "$p" || -L "$p" ]]; then paths+=("$p"); fi
  done
  tar -cf "$b/before.tar" "${paths[@]}"
  tar -tf "$b/before.tar" >/dev/null
  echo "$b"
)
```

### 2. Check the session and install missing tools

```bash
hyprctl version
noctalia --version
hyprctl monitors
systemctl --user show-environment | grep -E '^(WAYLAND_DISPLAY|HYPRLAND_INSTANCE_SIGNATURE)='
```

Start with a working Lua configuration and Noctalia’s native lock. On an up-to-date Arch system, review this package list before installing missing tools. Keep your existing power manager if it provides the required interface.

```bash
sudo pacman -S --needed base-devel wayland wayland-protocols cairo glib2 json-c \
  libpulse python tzdata ffmpeg hypridle grim jq libnotify util-linux noto-fonts grep findutils
```

If you have no power profile provider, the reference laptop uses `power-profiles-daemon`. For an existing idle daemon, merge the listeners or select a single owner before enabling the idle unit. Keep your current lock key and suspend protection.

### 3. Copy just the theme and build

This first-install block checks for collisions before copying. For an existing installation, compare files and merge your changes manually. Noctalia’s saved settings can take precedence over TOML fragments. Check existing plugin lists, bar groups, dock pins and lock widgets before reloading.

```bash
(
  set -eu
  dest="$HOME/.local/share/komorebi-desktop"
  out=$(hyprctl -j monitors | jq -er 'if length == 1 then .[0].name else error("Choose a single output first") end')
  [[ "$out" =~ ^[a-zA-Z0-9._-]+$ ]]
  for p in .config/hypr/config/komorebi.lua .config/komorebi \
    .config/noctalia/{komorebi.toml,komorebi-location.toml,palettes/Komorebi.json,zz-komorebi-idle.toml} \
    .config/systemd/user/komorebi{,-idle,-veil}.service \
    .local/share/{komorebi-desktop,noctalia/plugins/komorebi-lock}; do
    if [[ -e "$HOME/$p" || -L "$HOME/$p" ]]; then echo "Review existing $p"; exit 1; fi
  done
  mkdir -p ~/.config/{hypr/config,noctalia/palettes,systemd/user} ~/.local/share/noctalia/plugins
  cp config/hypr/config/komorebi.lua ~/.config/hypr/config/
  cp -r config/komorebi ~/.config/
  cp config/noctalia/palettes/Komorebi.json ~/.config/noctalia/palettes/
  cp -r local/share/noctalia/plugins/komorebi-lock ~/.local/share/noctalia/plugins/
  cp -r local/share/komorebi-desktop "$dest"
  cp config/systemd/user/komorebi*.service ~/.config/systemd/user/
  sed "s/__OUTPUT__/$out/g" config/noctalia/komorebi.toml > ~/.config/noctalia/komorebi.toml
  bash "$dest/source/build.sh"
  install -m755 "$dest/source/scenery" "$dest/scenery"
)
```

The output name positions dashboard widgets only. If you change connectors later, update the `output` fields in the installed Noctalia fragment. Add this line **once** at the end of your existing `~/.config/hypr/hyprland.lua`. Keep the rest of the file intact.

```lua
require("config.komorebi")
```

### 4. Prepare the wallpaper

Follow the **[wallpaper guide](assets/wallpaper/README.md)** before starting services. The base file is `~/.local/share/komorebi-desktop/sunset.png`. The guide creates the scene PNGs, lock backgrounds, glass layers and clickable tree mask locally. No original wallpaper or compiled binary is bundled.

## Set your location

1. Search your city in [Open-Meteo’s geocoder](https://open-meteo.com/en/docs/geocoding-api). Select the right country. Copy the decimal latitude, longitude and IANA timezone, such as `Asia/Tokyo`. A city center is sufficient. Noctalia sends the selected coordinates to Open-Meteo.
2. Copy the template **once**. On subsequent changes edit the installed file directly.

```bash
cp -i config/noctalia/komorebi-location.example.toml ~/.config/noctalia/komorebi-location.toml
```

3. Open `~/.config/noctalia/komorebi-location.toml` in your editor. Change these four values and keep the remaining weather section. Keep both `#` prefixes. The helper reads the city label and offline timezone from these comments. Noctalia reads the numeric coordinates.

```toml
# city = "Tokyo, Japan"
# timezone = "Asia/Tokyo"

[location]
auto_locate = false
address = ""
latitude = 35.6762
longitude = 139.6503
```

4. Finish the next section on first install. For later changes, reload the weather settings and restart the lighting timer with the following commands.

```bash
noctalia msg config-reload
systemctl --user restart komorebi.service
~/.config/komorebi/light auto
~/.config/komorebi/light status
```

Noctalia refreshes the forecast every 30 minutes. Komorebi watches its weather cache and schedules the next transition using the forecast timezone. The clock widgets follow your system clock. An offline estimate uses the last available times or 07:00 and 18:00 until the forecast arrives.

| Scene | Local interval | Artwork |
| --- | --- | --- |
| Dawn | 30 min before sunrise to 45 min after | Violet mist and soft light |
| Day | End of dawn to 60 min before sunset | Cool blue sky, lamps off |
| Sunset | 60 min before sunset to 30 min after | Warm sky and lit interiors |
| Night | End of sunset to next dawn | Dark plum hills, amber windows and stars |

Rain, fog and cloud effects follow the current weather code. Each scene selects a matching pre-blurred lock background. Try one command at a time. A preview expires after five minutes while the desktop service is running.

```bash
~/.config/komorebi/light dawn
~/.config/komorebi/light day
~/.config/komorebi/light sunset
~/.config/komorebi/light night
~/.config/komorebi/light auto
```

## Start and verify

Run these after the wallpaper and location are ready, from a terminal inside Hyprland. Only run the enable commands for services you want. Noctalia must already be running. If the systemd environment check above was empty, import the current session variables with `systemctl --user import-environment WAYLAND_DISPLAY HYPRLAND_INSTANCE_SIGNATURE` first.

```bash
noctalia config validate ~/.config/noctalia/komorebi.toml
noctalia config validate ~/.config/noctalia/komorebi-location.toml
noctalia plugins lint ~/.local/share/noctalia/plugins/komorebi-lock
noctalia msg config-reload
systemctl --user daemon-reload
systemctl --user enable --now komorebi.service
~/.config/komorebi/light auto
hyprctl reload config-only
hyprctl configerrors
```

Expect empty config errors. Check an empty workspace, click a tree and compare `~/.config/komorebi/light status` with the forecast. If the dashboard is missing, confirm that `local/komorebi-lock` is enabled and that saved Noctalia settings do not override the theme. The lighting helper updates only the installed fragment’s lock wallpaper path and Noctalia’s wallpaper selection.

**Test your existing lock and unlock before enabling idle.** Save work first. The three-minute snapshot can reveal the shapes and colors of private content. A small password field stays available during the five-minute handoff. Only the native session lock authenticates you.

```bash
systemctl --user enable --now komorebi-idle.service
systemctl --user is-active komorebi.service komorebi-idle.service
```

**Watching a video.** Both the 180-second snapshot and 300-second lock respect Wayland and logind idle inhibitors. hypridle also handles D-Bus screensaver requests when it owns `org.freedesktop.ScreenSaver`. Noctalia can already own that name. In that case hypridle logs a registration conflict and cannot see requests sent only to Noctalia.

As a fallback, both listeners check D-Bus media status (MPRIS) at their deadlines. Firefox, Chromium, Chrome, Brave, mpv and VLC can defer both actions while reporting `Playing`, including audio-only playback. While deferred, hypridle checks again about every 15 seconds. If playback stops after five minutes without input, the next check can lock immediately. Players without an inhibitor or MPRIS status cannot defer the timers.

**Prefer strict locking?** In `~/.config/komorebi/hypridle.conf`, set `ignore_inhibit = true` and remove `condition_cmd` and `condition_retry` from both listeners. Run `systemctl --user restart komorebi-idle.service`. Manual locking and lock-before-suspend stay independent.

The idle helper starts `komorebi-veil.service` on demand. Confirm that moving the pointer after three minutes restores your desktop. In a second test, wait five uninterrupted minutes. Movement should reveal the password prompt. A failed snapshot must still leave the native lock usable. Check failures with `journalctl --user -u komorebi -u komorebi-idle -b`.

## Performance and auto-pause

| State | Leaves, weather motion and audio |
| --- | --- |
| Empty desktop, Balanced or Performance | Active on battery and AC. Silent audio produces no waveform. |
| Visible window on the current workspace, pinned window or fullscreen | Overlay released. Static wallpaper remains. |
| Idle veil, session lock, display off or sleep | Animation loop stopped. Lock uses the pre-blurred PNG. |
| Explicit Power Saver or unavailable power profile service | Static scene and minute clock. Live effects off. |

Animation runs at about 16 fps with partial redraws. The visualizer reads the default playback monitor. The ASCII stage captures once in memory and keeps the converted image under the private session runtime directory until wake or reset. The dashboard shows the local login name and can display media and application names. Its notification card omits message bodies.

## Customization

- **Clocks** — In the installed `komorebi.toml` and `source/scenery.cpp`, change `%I:%M %p` to `%H:%M` for 24-hour time. In the plugin’s `clock.luau`, change `%I` to `%H` and remove the AM/PM pill. Rebuild and reinstall the renderer after C++ changes.
- **Idle** — Edit the two `timeout` values in `~/.config/komorebi/hypridle.conf` (180 and 300 seconds). Keep the lock later than the snapshot. Restart `komorebi-idle.service`.
- **Artwork** — The [mask guide](assets/wallpaper/README.md) explains the canopy, skyline and windows. Regenerate derivatives whenever the crop changes.
- **Shell** — Change `dock.pinned` to installed desktop IDs. Keep other enabled plugins in the merged plugin list. Use the Noctalia widget editor to reposition cards for other aspect ratios.

## Rollback

For the collision-checked first install above, stop the services while signed in. Remove only the added Lua import from your existing `hyprland.lua`. Use your printed backup path below. This moves theme files aside and restores the saved Noctalia state if it existed. If you changed other shell preferences since installation, compare the saved settings first.

```bash
systemctl --user disable --now komorebi-idle.service komorebi.service
systemctl --user stop komorebi-veil.service
(
  set -eu
  b="$HOME/.local/state/komorebi-backups/REPLACE-WITH-BACKUP-FOLDER-NAME"
  test -f "$b/before.tar"
  cd "$HOME"
  mkdir "$b/removed"
  for p in .config/hypr/config/komorebi.lua .config/komorebi \
    .config/noctalia/{komorebi.toml,komorebi-location.toml,palettes/Komorebi.json} \
    .config/systemd/user/komorebi{,-idle,-veil}.service \
    .local/share/{komorebi-desktop,noctalia/plugins/komorebi-lock}; do
    if [[ -e "$p" ]]; then
      mkdir -p "$b/removed/$(dirname "$p")"
      mv "$p" "$b/removed/$p"
    fi
  done
  state=.local/state/noctalia/settings.toml
  if [[ -f "$state" ]]; then cp -p "$state" "$b/removed/settings.toml"; fi
  if tar -tf "$b/before.tar" | grep -Fx "$state" >/dev/null; then
    tar -xf "$b/before.tar" "$state"
  fi
)
systemctl --user daemon-reload
noctalia msg config-reload
hyprctl reload config-only
hyprctl configerrors
```

Select your previous wallpaper in Noctalia if needed. Re-enable any idle service you paused. For a manually merged install, compare against the archive and restore only the settings you changed.

## Test the installer in isolation

With the build dependencies and Bubblewrap installed, run [`./tests/install.sh`](tests/install.sh). It uses an offline temporary home, a read-only checkout and a stand-in for hypridle. It checks the hypridle version, playback condition, dry run, cancellation, input validation, rendering and rollback without connecting to the desktop session.

## Credits and license

[Shifaz](https://github.com/shifaz-dev/noctalia-v5-dotfiles) inspired the pagoda desktop, [ProWille](https://github.com/ProWille/Dotfiles) the dock, and [ASCII Magic](https://ascii-magic.com/) the idle effect. Weather data comes from [Open-Meteo](https://open-meteo.com/). The lock dashboard adapts [Patt-00’s Ink Bloom](https://github.com/Patt-00/ink-bloom) under its [MIT license](local/share/noctalia/plugins/komorebi-lock/LICENSE).

Komorebi’s original code is [MIT licensed](LICENSE). The [layer-shell protocol](local/share/komorebi-desktop/source/layer.xml) includes its own license. Wallpaper and third-party imagery remain with their respective rights holders.
