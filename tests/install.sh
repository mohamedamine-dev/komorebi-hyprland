#!/usr/bin/env bash
# Smoke test for an Arch development machine with the build dependencies and bubblewrap.
set -euo pipefail
root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd -P)
# The fixture has no host home, user bus, compositor socket, network or writable host mounts.
# hypridle is only checked for presence. No service can start in this offline test.
exec bwrap --unshare-all --die-with-parent --clearenv \
    --ro-bind /usr /usr --ro-bind /etc /etc \
    --overlay-src /usr/bin --tmp-overlay /usr/bin --ro-bind /usr/bin/false /usr/bin/hypridle \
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
