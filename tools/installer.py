"""Komorebi interactive setup. Run via install.sh for dependency checks."""
import argparse
import datetime
import json
import os
from pathlib import Path
import re
import shlex
import shutil
import subprocess
import sys
import tempfile
import tomllib
from zoneinfo import ZoneInfo, ZoneInfoNotFoundError

ROOT = Path(__file__).resolve().parents[1]
HOME = Path.home()
CONFIG = Path('.config')
DATA = Path('.local/share')
DESK = DATA / 'komorebi-desktop'
PLUGIN = DATA / 'noctalia/plugins/komorebi-lock'
THEME = CONFIG / 'noctalia/komorebi.toml'
LOCATION = CONFIG / 'noctalia/komorebi-location.toml'
SETTINGS = Path('.local/state/noctalia/settings.toml')
BACKUPS = Path('.local/state/komorebi-backups')
UNITS = ('komorebi.service', 'komorebi-idle.service', 'komorebi-veil.service')
PHASES = ('day', 'dawn', 'sunset', 'night')
ART = [DESK / 'sunset.png', DESK / 'canopy.bin'] + [
    DESK / 'lighting' / f'{prefix}{phase}.png'
    for phase in PHASES for prefix in ('', 'glass-', 'lock-')
]


def require(ok, message):
    if not ok:
        raise SystemExit(message)


def confirm(question):
    return input(question + ' [y/N] ').strip().lower() in ('y', 'yes')


def ask(question, parse):
    while True:
        try:
            return parse(input(question + ': ').strip())
        except (ValueError, OSError, ZoneInfoNotFoundError) as error:
            print('Invalid input.', error)


def probe(*cmd):
    if not shutil.which(cmd[0]):
        return None
    try:
        result = subprocess.run(cmd, capture_output=True, text=True, timeout=5)
        return result.stdout.strip() if result.returncode == 0 else None
    except subprocess.TimeoutExpired:
        return None


def coordinate(value, maximum):
    if not re.fullmatch(r'[+-]?(?:\d+(?:\.\d*)?|\.\d+)', value) or abs(float(value)) > maximum:
        raise ValueError(f'Enter a decimal number from -{maximum} to {maximum}.')
    return float(value)


def timezone(value):
    if not re.fullmatch(r'[A-Za-z0-9_+-]+(?:/[A-Za-z0-9_+-]+)*', value):
        raise ValueError('Use an IANA zone such as Asia/Tokyo.')
    return ZoneInfo(value).key


def city(value):
    if not value or not value.isprintable():
        raise ValueError('Enter a city name.')
    return value


def location_text():
    name = ask('City and country', city)
    lat = ask('Latitude', lambda v: coordinate(v, 90))
    lon = ask('Longitude', lambda v: coordinate(v, 180))
    zone = ask('IANA timezone (e.g. Asia/Tokyo)', timezone)
    text = (ROOT / 'config/noctalia/komorebi-location.example.toml').read_text()
    for key, value in (('# city', name), ('# timezone', zone), ('latitude', lat), ('longitude', lon)):
        text = re.sub('^' + key + ' = .*$', lambda _: key + ' = ' + json.dumps(value, ensure_ascii=False),
                      text, count=1, flags=re.M)
    return text


def image(value):
    if not value:
        return None
    path = Path(value).expanduser().resolve(strict=True)
    if not path.is_file():
        raise ValueError('Choose a local image file.')
    size = probe('ffprobe', '-v', 'error', '-protocol_whitelist', 'file', '-select_streams',
                 'v:0', '-show_entries', 'stream=width,height', '-of', 'csv=p=0:s=x', str(path))
    if not size or not re.fullmatch(r'\d+x\d+', size):
        raise ValueError('Could not read image dimensions.')
    w, h = map(int, size.split('x'))
    if w < 1920 or h < 1080:
        print('Smaller image. The center crop will be upscaled to 1920×1080.')
    return path


def check_target(rel):
    path = HOME / rel
    for part in (path, *path.parents):
        require(not part.is_symlink(), f'Refusing a symlink in the destination: {part}')
        if part == HOME:
            break
    require(not path.exists() or path.is_file(), f'Expected a file: {path}')
    return path


def sources():
    files = [CONFIG / 'hypr/config/komorebi.lua', CONFIG / 'komorebi/light',
             CONFIG / 'komorebi/hypridle.conf', CONFIG / 'noctalia/palettes/Komorebi.json',
             THEME, DESK / 'idle', DESK / 'light']
    files.extend(CONFIG / 'systemd/user' / name for name in UNITS)
    files.extend(DESK / 'source' / name for name in
                 ('build.sh', 'render.sh', 'scenery.cpp', 'render.cpp', 'layer.xml'))
    files.extend(PLUGIN / name for name in
                 ('LICENSE', 'plugin.toml', 'clock.luau', 'keyboard.luau', 'meters.luau',
                  'notifications.luau', 'standby.luau', 'style.luau', 'system.luau', 'weather.luau'))
    return {rel: ROOT / str(rel)[1:] for rel in files}


def inspect_shell():
    plugins = []
    idle = False
    for file in [*sorted((HOME / CONFIG / 'noctalia').glob('*.toml')), HOME / SETTINGS]:
        if not file.is_file():
            continue
        print('Existing Noctalia configuration:', file.name)
        doc = tomllib.loads(file.read_text())
        enabled = doc.get('plugins', {}).get('enabled', [])
        require(isinstance(enabled, list) and all(isinstance(p, str) for p in enabled),
                'Review the existing plugin list before installing.')
        # Lists in later Noctalia fragments replace earlier ones. Never revive
        # an unrelated plugin a later settings file explicitly disabled.
        if 'enabled' in doc.get('plugins', {}):
            plugins = enabled.copy()
        if file == HOME / SETTINGS:
            print('Saved Noctalia settings can override theme, plugins, location and dashboard.')
        idle |= any(b.get('enabled') for b in doc.get('idle', {}).get('behavior', {}).values()
                    if isinstance(b, dict))
    if plugins:
        print('Retaining existing enabled plugin IDs in the new fragment.')
    if (HOME / PLUGIN.parent).is_dir():
        print('Existing plugins directory detected. Other plugin files stay in place.')
    if idle:
        print('Noctalia idle actions are enabled. Automatic idle setup is blocked.')
    return list(dict.fromkeys([*plugins, 'local/komorebi-lock'])), idle


def processes():
    matches = []
    for name in ('hypridle', 'swayidle', 'xidlehook', 'wayidle', 'hyprlock', 'swaylock', 'gtklock'):
        if probe('pgrep', '-u', str(os.getuid()), '-x', name):
            matches.append(name)
    if matches:
        print('Idle/lock conflict:', ', '.join(matches), '— automatic idle setup is blocked.')
    return matches


def connector(value):
    if not re.fullmatch(r'[A-Za-z0-9._-]+', value):
        raise ValueError('Enter a connector name from hyprctl monitors.')
    return value


def session_output():
    if os.getenv('HYPRLAND_INSTANCE_SIGNATURE'):
        monitors = json.loads(probe('hyprctl', '-j', 'monitors') or '[]')
        if len(monitors) == 1:
            return connector(monitors[0]['name'])
    print('Single Hyprland output unavailable. Service activation will be skipped.')
    return None


def check_hyprland():
    if not os.getenv('HYPRLAND_INSTANCE_SIGNATURE'):
        return False
    errors = probe('hyprctl', 'configerrors')
    if errors != '':
        print('Review hyprctl configerrors before starting any services.')
        return False
    print('Hyprland reports no current configuration errors.')
    return True


def prepare_backup(targets):
    # Snapshot only files in the plan. Existing sibling files never get replaced.
    check_target(BACKUPS / '.guard')
    stamp = datetime.datetime.now().strftime('%Y%m%d-%H%M%S-%f')
    backup = HOME / BACKUPS / stamp
    backup.mkdir(parents=True, mode=0o700)
    new_dirs = set()
    for rel in targets:
        path = check_target(rel)
        saved = backup / 'before' / rel
        if path.exists():
            saved.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(path, saved)
        new_dirs.update(str(p) for p in rel.parents if not (HOME / p).exists())
    plan = {'home': str(HOME), 'new_dirs': sorted(new_dirs, key=len, reverse=True)}
    (backup / 'plan.json').write_text(json.dumps(plan))
    shutil.copyfile(ROOT / 'tools/rollback', backup / 'rollback')
    (backup / 'rollback').chmod(0o700)
    return backup


def build(stage, files, wallpaper, theme, location):
    for rel, source in files.items():
        dest = stage / rel
        dest.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(source, dest)
        dest.chmod(0o700 if source.stat().st_mode & 0o111 else 0o600)
    desktop = stage / DESK
    src = desktop / 'source'
    env = dict(os.environ, HOME=str(stage), XDG_RUNTIME_DIR=str(stage),
               XDG_CONFIG_HOME=str(stage / CONFIG), XDG_DATA_HOME=str(stage / DATA),
               XDG_STATE_HOME=str(stage / '.local/state'), XDG_CACHE_HOME=str(stage / '.cache'))
    if theme is not None:
        (stage / THEME).write_text(theme)
        if location is not None:
            (stage / LOCATION).write_text(location)
        for file in stage.rglob('*.toml'):
            tomllib.loads(file.read_text())
        for rel in (THEME, LOCATION):
            if (stage / rel).exists():
                subprocess.run(['noctalia', 'config', 'validate', stage / rel], check=True, env=env)
        subprocess.run(['noctalia', 'plugins', 'lint', stage / PLUGIN], check=True, env=env)
    print('Compiling in the backup staging directory…', flush=True)
    subprocess.run(['bash', src / 'build.sh'], check=True, env=env)
    binary = desktop / 'scenery'
    (src / 'scenery').replace(binary)
    require(os.access(binary, os.X_OK), 'Missing executable renderer.')
    if wallpaper:
        print('Rendering four scenes and eight pre-blurred layers…', flush=True)
        base = desktop / 'sunset.png'
        subprocess.run(['ffmpeg', '-nostdin', '-v', 'error', '-protocol_whitelist', 'file',
                        '-i', wallpaper, '-vf', 'scale=1920:1080:force_original_aspect_ratio=increase:'
                        'flags=lanczos,crop=1920:1080,setsar=1,format=rgb24', '-frames:v', '1', base],
                       check=True, env=env)
        subprocess.run(['bash', src / 'render.sh', base], env=env, check=True)
        (src / 'lighting').replace(desktop / 'lighting')
        subprocess.run([binary, 'mask'], cwd=desktop, env=env, check=True)
        require((desktop / 'canopy.bin').stat().st_size == 960 * 540, 'Invalid tree mask.')
        require(all((stage / rel).stat().st_size for rel in ART), 'Missing scene assets.')


def apply(stage, targets, backup):
    # Reject concurrent edits, including a new file where none was backed up.
    for rel in targets:
        path, saved = check_target(rel), backup / 'before' / rel
        require(path.exists() == saved.exists() and
                (not path.exists() or path.read_bytes() == saved.read_bytes()),
                f'Target changed after backup: {path}. Rerun the installer.')
    with (backup / 'applied').open('x') as journal:
        for rel in targets:
            path = check_target(rel)
            path.parent.mkdir(parents=True, exist_ok=True)
            with tempfile.NamedTemporaryFile(dir=path.parent, delete=False) as tmp:
                temp = Path(tmp.name)
            try:
                shutil.copy2(stage / rel, temp)
                print(rel, file=journal, flush=True)
                temp.replace(path)
            finally:
                temp.unlink(missing_ok=True)


def offer_services(backup, idle_conflict):
    manager = (probe('systemctl', '--user', 'show-environment') or '').splitlines()
    signature = 'HYPRLAND_INSTANCE_SIGNATURE=' + os.environ['HYPRLAND_INSTANCE_SIGNATURE']
    if signature not in manager or not any(line.startswith('WAYLAND_DISPLAY=') for line in manager):
        print('User manager lacks this session. Follow Start and verify in README.md.')
        return
    if probe('noctalia', 'msg', 'wallpaper-get') is None:
        print('Start Noctalia before enabling services.')
        return
    choices = []
    for unit in UNITS[:2]:
        wants = HOME / CONFIG / 'systemd/user/graphical-session.target.wants' / unit
        if (wants.is_symlink() or wants.exists() or wants.parent.is_symlink()
                or probe('systemctl', '--user', 'is-enabled', unit)):
            print('Leaving existing enablement unchanged:', unit)
            continue
        if unit == UNITS[1]:
            if idle_conflict or processes():
                print('Resolve conflicting idle actions before enabling Komorebi idle.')
                continue
            print('Idle captures once at 180s and locks at 300s. Inhibitors and media playback can defer both.')
            print('The veil is a static helper. Only idle may start it when a snapshot exists.')
            if not confirm('Have you tested native unlock and do you allow komorebi-veil.service on demand?'):
                continue
        if confirm(f'Run systemctl --user enable --now {unit}?'):
            choices.append(unit)
    if not choices:
        return
    require(not any(probe('systemctl', '--user', 'is-active', u) for u in UNITS),
            'A unit started during setup. Skipping activation.')
    subprocess.run(['systemctl', '--user', 'daemon-reload'], check=True)
    for unit in choices:
        (backup / unit).touch()
        subprocess.run(['systemctl', '--user', 'enable', '--now', unit], check=True)
        subprocess.run(['systemctl', '--user', 'is-active', '--quiet', unit], check=True)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--dry-run', action='store_true')
    parser.add_argument('--assets', metavar='IMAGE')
    args = parser.parse_args()
    require(os.geteuid() != 0 and HOME.is_absolute() and HOME != Path('/') and HOME == HOME.resolve(),
            'Use your desktop account with an absolute home directory.')
    for var, default in (('XDG_CONFIG_HOME', CONFIG), ('XDG_DATA_HOME', DATA),
                         ('XDG_STATE_HOME', Path('.local/state')), ('XDG_CACHE_HOME', Path('.cache'))):
        require(not os.getenv(var) or Path(os.environ[var]) == HOME / default,
                f'Custom {var} detected. Use a manual install with adjusted paths.')
    files = sources()
    assets_only = args.assets is not None
    print('Komorebi • asset refresh' if assets_only else 'Komorebi • interactive setup')
    print('No edits to your main Lua file, keybindings, monitor definitions or input settings.')
    plugins, idle_conflict = inspect_shell()
    idle_conflict |= bool(processes())
    output = session_output()
    if output:
        print('Dashboard connector:', output)
    active = [u for u in UNITS if probe('systemctl', '--user', 'is-active', u)]
    if active:
        print('Running Komorebi units:', ', '.join(active))
    reserved = HOME / CONFIG / 'noctalia/zz-komorebi-idle.toml'
    if reserved.exists() or reserved.is_symlink():
        print('Conflict: reserved idle fragment is in use.')
    if assets_only:
        files = {rel: src for rel, src in files.items() if rel.parent == DESK / 'source'}
    else:
        if not (HOME / CONFIG / 'hypr/hyprland.lua').is_file():
            print('No hyprland.lua detected. A Lua-based Hyprland setup is required.')
        if (HOME / CONFIG / 'hypr/hypridle.conf').exists():
            print('Existing Hyprland idle configuration detected. Check autostart before enabling idle.')
            idle_conflict = True

    candidates = ART if assets_only else [*files, DESK / 'scenery', LOCATION, *ART]
    existing = [rel for rel in candidates if check_target(rel).is_file()]
    if existing:
        print('Existing targets require confirmation')
        for rel in existing:
            print(' ', rel)
    if args.dry_run:
        if assets_only and shutil.which('ffprobe'):
            image(args.assets)
        print('Dry run. No writes, builds, service changes or prompts.')
        print('Plan: back up selected targets, stage and validate, then apply.')
        for rel in candidates:
            print(' ', rel)
        return int(os.environ['KOMOREBI_MISSING'] != '0')

    require(not active, 'Stop existing Komorebi units before replacing files.')
    require(not reserved.exists() and not reserved.is_symlink(), 'Review the idle fragment before continuing.')
    location = theme = None
    if assets_only:
        require((HOME / DESK / 'scenery').is_file(), 'Run ./install.sh first.')
        wallpaper = image(args.assets)
        targets = list(ART)
    else:
        screen = output or ask('Dashboard connector (e.g. eDP-1)', connector)
        theme = files[THEME].read_text().replace('__OUTPUT__', screen)
        theme = theme.replace('["local/komorebi-lock"]', json.dumps(plugins, ensure_ascii=False))
        targets = [*files, DESK / 'scenery']
        if LOCATION not in existing or confirm('Replace your existing location file?'):
            location = location_text()
            targets.append(LOCATION)
        else:
            saved = tomllib.loads((HOME / LOCATION).read_text())
            for key, maximum in [('latitude', 90), ('longitude', 180)]:
                coordinate(str(saved.get('location', {}).get(key, '')), maximum)
            print('Keeping the existing location file.')
        wallpaper = ask('Wallpaper path (1920×1080 or larger, Enter to skip)', image)
        if wallpaper:
            targets.extend(ART)
    clashes = [str(p) for p in targets if p in existing and p != LOCATION]
    if clashes:
        print('Will replace these targets after backup:', *clashes, sep='\n  ')
    print(f'{len(targets)} targets. Services are opt-in. No packages will be installed.')
    if not confirm('Back up and apply this plan' + (' including the replacements?' if clashes else '?')):
        print('Cancelled. Nothing changed.')
        return 0

    # Noctalia may persist the wallpaper when the optional desktop unit starts.
    backup = prepare_backup(targets + ([] if assets_only else [SETTINGS]))
    rollback = shlex.quote(str(backup / 'rollback'))
    print('Rollback command:', rollback, flush=True)
    try:
        with tempfile.TemporaryDirectory(dir=backup) as temp:
            stage = Path(temp)
            build(stage, files, wallpaper, theme, location)
            apply(stage, targets, backup)
        require(os.access(HOME / DESK / 'scenery', os.X_OK), 'Renderer is not executable.')
        for rel in targets:
            if rel.suffix == '.toml':
                tomllib.loads((HOME / rel).read_text())
        healthy = check_hyprland()
        print('Assets updated.' if assets_only else 'Komorebi files installed and validated.')
        if not assets_only:
            print('Add once to ~/.config/hypr/hyprland.lua if absent:')
            print((ROOT / 'config/hypr/import.lua.example').read_text().strip().splitlines()[-1])
        if not wallpaper:
            print('Artwork skipped. Existing assets are unchanged. To generate later, run:')
            print(shlex.quote(str(ROOT / 'install.sh')), '--assets "$HOME/Pictures/pagoda-sunset.jpg"')
        elif not assets_only and output and healthy:
            offer_services(backup, idle_conflict)
        print('See README.md → Start and verify. Once running, test one at a time:')
        for phase in (*PHASES, 'auto'):
            print('~/.config/komorebi/light', phase)
    finally:
        print('Rollback command:', rollback, flush=True)
    return 0


if __name__ == '__main__':
    try:
        sys.exit(main())
    except (EOFError, KeyboardInterrupt):
        sys.exit('Cancelled. If files were applied, use the printed rollback command.')
    except (OSError, ValueError, subprocess.CalledProcessError) as exc:
        sys.exit(f'Setup stopped: {exc}\nCheck dependencies and input files. If applied, use rollback before retrying.')
