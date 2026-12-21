#!/usr/bin/env bash
# Smoke test for an Arch development machine with the build dependencies and bubblewrap.
set -euo pipefail
root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd -P)
# The fixture has no host home, user bus, compositor socket, network or writable host mounts.
# Simulate --version only. No service can start in this offline test.
exec 3<<'STUB'
#!/bin/sh
[ "$1" = --version ] || exit 1
echo "hypridle v${TEST_VERSION:-0.1.8}"
STUB
exec bwrap --unshare-all --die-with-parent --clearenv \
    --ro-bind /usr /usr --ro-bind /etc /etc \
    --overlay-src /usr/bin --tmp-overlay /usr/bin --perms 0755 --ro-bind-data 3 /usr/bin/hypridle \
    --symlink usr/lib /lib --symlink usr/lib /lib64 --symlink usr/bin /bin \
    --proc /proc --dev /dev --tmpfs /tmp --tmpfs /run --dir /run/test \
    --setenv HOME /tmp/guest --setenv XDG_RUNTIME_DIR /run/test \
    --setenv PATH /usr/bin --setenv LANG C.UTF-8 \
    --ro-bind "$root" /repo --chdir /repo /bin/bash -euo pipefail <<'TEST'
mkdir -p "$HOME"/.config/{hypr/config,noctalia}
echo 'return {}' > "$HOME/.config/hypr/hyprland.lua"
echo 'original' > "$HOME/.config/hypr/config/komorebi.lua"
echo 'unchanged' > "$HOME/.config/hypr/config/binds.lua"
printf '[plugins]\nenabled=["local/sample"]\n' > "$HOME/.config/noctalia/config.toml"
cp -a "$HOME" /tmp/original
if TEST_VERSION=0.1.7 ./install.sh --dry-run >/tmp/old-version; then exit 1; fi
grep -F 'needs hypridle 0.1.8' /tmp/old-version
./install.sh --dry-run
diff -r /tmp/original "$HOME"
answers() {
    printf '%s\n' TEST-1 'Example City' 100 0 0 Invalid/Zone UTC /repo/assets/screenshots/day.png "$1"
}
answers n | ./install.sh
diff -r /tmp/original "$HOME"
answers y | ./install.sh
cd "$HOME"
test -x .local/share/komorebi-desktop/scenery
idle=.config/komorebi/hypridle.conf
cmp /repo/config/komorebi/hypridle.conf "$idle"
[[ $(grep -c 'ignore_inhibit = false' "$idle") == 2 ]]
[[ $(grep -Fc 'condition_cmd = $canIdle' "$idle") == 2 ]]
# Exercise the installed condition without reaching a real media session.
mkdir /tmp/mock
cat > /tmp/mock/busctl <<'MOCK'
#!/bin/sh
case "$*" in
    *list) echo 'org.mpris.MediaPlayer2.firefox.instance_1 test' ;;
    *PlaybackStatus) echo "s \"$PLAYBACK\"" ;;
    *) exit 1 ;;
esac
MOCK
chmod +x /tmp/mock/busctl
condition=$(sed -n 's/^[$]canIdle = //p' "$idle")
[[ -n $condition ]]
check_idle() { PLAYBACK="$1" PATH="/tmp/mock:$PATH" /bin/sh -c "$condition"; }
if check_idle Playing; then exit 1; fi
check_idle Paused
check_idle Stopped
test "$(find .local/share/komorebi-desktop/lighting -name '*.png' | wc -l)" = 12
grep -F 'local/sample' .config/noctalia/komorebi.toml
grep -F '# timezone = "UTC"' .config/noctalia/komorebi-location.toml
cmp .config/hypr/config/binds.lua /tmp/original/.config/hypr/config/binds.lua
cmp .config/hypr/hyprland.lua /tmp/original/.config/hypr/hyprland.lua
.local/state/komorebi-backups/*/rollback
mv .local/state/komorebi-backups /tmp/backups
rmdir .local/state .local
diff -r /tmp/original "$HOME"
echo 'Isolated install and rollback passed.'
TEST
