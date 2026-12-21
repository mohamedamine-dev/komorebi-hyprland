#!/usr/bin/env bash
# Interactive, per-user setup. Package commands are suggestions only.
set -euo pipefail
umask 077

usage() {
    cat <<'HELP'
Usage: ./install.sh [--dry-run] [--assets IMAGE]
  --dry-run       Inspect dependencies and conflicts without writing or prompting.
  --assets IMAGE  Generate only the wallpaper, scene PNGs and tree mask after setup.
HELP
}

dry=false
assets=false
for ((i=1; i <= $#; i++)); do
    case ${!i} in
        -h|--help) usage; exit 0 ;;
        --dry-run) dry=true ;;
        --assets)
            ((i+=1))
            if ((i > $#)) || [[ -z ${!i} || ${!i} == --* ]]; then usage >&2; exit 2; fi
            assets=true ;;
        *) usage >&2; exit 2 ;;
    esac
done
if (( EUID == 0 )); then echo 'Run as your desktop user.' >&2; exit 1; fi
if [[ $OSTYPE != linux* || ! -r /etc/os-release ]]; then
    echo 'This setup requires Arch Linux or CachyOS.' >&2; exit 1
fi
if ! (source /etc/os-release; [[ $ID == arch || $ID == cachyos || " ${ID_LIKE:-} " == *" arch "* ]]); then
    echo 'Unsupported distribution. Review the manual instructions instead.' >&2; exit 1
fi

declare -A missing=()
need() { command -v "$1" >/dev/null || missing[$2]=1; }
need python python
need ffmpeg ffmpeg
need ffprobe ffmpeg
need pkg-config pkgconf
need gcc gcc
need g++ gcc
need sed sed
need wayland-scanner wayland
need systemctl systemd
need pgrep procps-ng
for spec in cairo:cairo gio-unix-2.0:glib2 json-c:json-c libpulse-mainloop-glib:libpulse wayland-client:wayland; do
    if [[ ! -v missing[pkgconf] ]] && ! pkg-config --exists "${spec%:*}"; then
        missing[${spec#*:}]=1
    fi
done
for xml in viewporter/viewporter.xml xdg-shell/xdg-shell.xml; do
    [[ -r /usr/share/wayland-protocols/stable/$xml ]] || missing[wayland-protocols]=1
done
if [[ $assets == false ]]; then
    need Hyprland hyprland
    need hyprctl hyprland
    need noctalia noctalia
    # The user unit uses this exact binary. Older releases lack condition_retry.
    idle_version=$(/usr/bin/hypridle --version 2>/dev/null || :)
    if [[ ! $idle_version =~ ^hypridle[[:space:]]+v?([0-9]+[.][0-9]+[.][0-9]+) ]] ||
       (( $(vercmp "${BASH_REMATCH[1]}" 0.1.8) < 0 )); then
        echo 'Komorebi needs hypridle 0.1.8 or newer for playback-aware idle timers.'
        missing[hypridle]=1
    fi
    need grim grim
    need jq jq
    need busctl systemd
    need grep grep
    need xargs findutils
    need loginctl systemd
    need notify-send libnotify
    need flock util-linux
    need timeout coreutils
    [[ -r /usr/share/zoneinfo/UTC ]] || missing[tzdata]=1
    for font in NotoSans NotoSansMono; do
        [[ -r /usr/share/fonts/noto/$font-Regular.ttf ]] || missing[noto-fonts]=1
    done
    if ! command -v powerprofilesctl >/dev/null; then
        echo 'Check your Power Profiles provider. Without one the desktop stays static.'
        echo 'Optional on Arch without another provider: sudo pacman -S --needed power-profiles-daemon'
    fi
fi
if [[ ! -x /usr/bin/python ]] || ! /usr/bin/python -IB -c 'import tomllib, zoneinfo' 2>/dev/null; then
    missing[python]=1
fi
if (( ${#missing[@]} )); then
    echo 'Missing requirements. Review and run this yourself on an up-to-date Arch system:'
    printf 'sudo pacman -S --needed'
    printf ' %s' "${!missing[@]}"
    printf '\n'
    if [[ -v missing[noctalia] ]]; then
        echo 'Use a repository providing Noctalia 5 (native TOML), as on CachyOS.'
    fi
    if [[ $dry == false || -v missing[python] ]]; then exit 1; fi
fi
root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd -P)
# Isolated Python ignores user-site packages and never writes bytecode.
export KOMOREBI_MISSING=${#missing[@]}
exec /usr/bin/python -IB "$root/tools/installer.py" "$@"
