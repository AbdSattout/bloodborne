#!/usr/bin/env python3
"""Runs the original's preparation (the release's packaged Python) and this one, for many settings, and
compares every file, the game view, the arguments and the environment the game gets, and what they print.

    python prep/compare.py                 every case
    python prep/compare.py plain ultrawide only these
    python prep/compare.py --keep ...      keep this one's outputs too (the original's are always kept)

Needs BB_GAME (the game's folder) and BB_PORT (the unpacked original release), and out/bin/bb-prep.exe.
Everything is written below out/prep. The game does not start: a small script stands in for it."""
import hashlib, json, os, re, shutil, stat, subprocess, sys, time
from pathlib import Path

BLOOD = Path(__file__).resolve().parent.parent
WORK = BLOOD / 'out' / 'prep'
GAME = Path(os.environ.get('BB_GAME', 'S:/games/CUSA03173'))
PORT = Path(os.environ.get('BB_PORT', 'S:/dev/blood-borne/.local/baseline/app/bbport-windows'))
PREP = BLOOD / 'out' / 'bin' / 'bb-prep.exe'

# ---- the stand-in for the game: writes down what it was given


def game_files():
    cache = WORK / 'game-files.json'
    if not cache.exists():
        ids = {}
        for folder, _, names in os.walk(GAME):
            for name in names:
                path = os.path.join(folder, name)
                ids[str(os.stat(path).st_ino)] = os.path.relpath(path, GAME)
        cache.write_text(json.dumps(ids))
    return json.loads(cache.read_text())


def snapshot(args):
    out = Path(os.environ['PREP_SNAPSHOT'])
    ids = game_files()
    view = Path(args[args.index('--app0') + 1])
    entries = {}

    def walk(folder, rel):
        for entry in sorted(os.scandir(folder), key=lambda e: e.name):
            name = rel + entry.name
            if entry.is_symlink() or os.path.isjunction(entry.path):
                entries[name] = ['link', os.readlink(entry.path).removeprefix('\\\\?\\')]
            elif entry.is_dir():
                entries[name] = ['folder']
                walk(entry.path, name + '/')
            else:
                known = ids.get(str(os.stat(entry.path).st_ino))
                entries[name] = ['game', known] if known else ['file', hashlib.sha256(Path(entry.path).read_bytes()).hexdigest()]
    if view.resolve() != GAME.resolve():
        walk(view, '')
    env = {k: v for k, v in os.environ.items() if k.startswith(('BB_', 'BBSC_', 'SHADPS4'))}
    out.write_text(json.dumps({'args': args, 'env': env, 'view': entries}, indent=1), encoding='utf-8')
    return int(os.environ.get('PREP_EXIT', '0'))


# ---- the cases

QHD = dict(output_res='2560x1440', upscaler='dlss', preset='1')
ULTRA = dict(output_res='3440x1440', upscaler='dlss', preset='1')
MODS = WORK / 'case-mods'


def put(path, data):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(data if isinstance(data, bytes) else data.encode())


def no_files(data):
    pass


def with_mods(data):
    """Mods of several shapes: loose files, a dvdroot_ps4 folder, one below a wrapper folder, one turned off."""
    def game(rel):
        return (GAME / rel).read_bytes()
    maps = sorted(p.name for p in (GAME / 'dvdroot_ps4' / 'map').iterdir())[:1]
    put(data / 'mods/One/dvdroot_ps4/param/gameparam/gameparam.parambnd.dcx', game('dvdroot_ps4/param/gameparam/gameparam.parambnd.dcx') + b'\0')
    put(data / 'mods/Two/Wrapped/dvdroot_ps4/msg/engus/new.txt', 'hello')
    put(data / 'mods/Two/Wrapped/readme.txt', 'hello')
    put(data / 'mods/three/msg/engus/new.txt', 'later')
    put(data / 'mods/three/map/' / Path(maps[0] if maps else 'x') / 'extra.bin', 'x')
    put(data / 'mods/Off/dvdroot_ps4/msg/engus/off.txt', 'off')
    put(data / 'mods.json', json.dumps({'order': ['three', 'Two', 'One', 'Off'], 'disabled': ['Off']}))


def with_patches(data):
    """External patches in the community's format."""
    def patch(name, on, lines, extra=''):
        return (f'<Metadata Title="Bloodborne" Name="{name}" Note="&quot;x&quot; &#228;" Author="me" PatchVer="1.0" AppVer="01.09" AppElf="eboot.bin" isEnabled="{on}"{extra}>'
                + '<PatchList>' + ''.join(f'<Line Type="{t}" Address="{a}" Value="{v}"/>' for t, a, v in lines) + '</PatchList></Metadata>')
    put(data / 'patches/mine.xml', '<?xml version="1.0" encoding="utf-8"?>\n<!-- a comment --><Patch><TitleID><ID>CUSA03173</ID></TitleID>\n'
        + patch('Every kind', 'true', [('bytes', '0x00400100', '90 90'), ('bytes16', '0x00400200', '0x1234'), ('bytes32', '4195328', '0x12345678'), ('bytes64', '0x00400220', '1'),
                                        ('float32', '0x00400300', '1.1'), ('float64', '0x00400310', '-2.5e-3'), ('utf8', '0x00400400', 'caf\u00e9'), ('utf16', '0x00400500', 'caf\u00e9 \U0001d11e')])
        + patch('Turned on', 'false', [('bytes', '0x00400600', 'cc')]) + patch('Turned off', 'true', [('bytes', '0x00400601', 'cc')])
        + patch('Bad kind', 'true', [('mask', '0x00400700', 'cc')]) + patch('Outside', 'true', [('bytes', '0x10400700', 'cc')]) + '</Patch>\n')
    put(data / 'patches/other game.xml', '<Patch><TitleID><ID>CUSA99999</ID></TitleID>' + patch('No', 'true', [('bytes', '0x00400700', 'cc')]) + '</Patch>')
    put(data / 'patches/broken.xml', '<Patch><a></Patch>')
    put(data / 'patches/Bloodborne.xml', (PORT / 'patches/Bloodborne.xml').read_bytes())
    put(data / 'patches.json', json.dumps({'enabled': ['mine.xml/Turned on'], 'disabled': ['mine.xml/Turned off']}))


def with_own_speed(data):
    # The built-in 60 FPS patch's first address with another value, and a resolution of its own.
    xml = (PORT / 'patches/Bloodborne.xml').read_text(encoding='utf-8')
    def lines(name):
        part = xml[xml.index(f'Name="{name}"'):]
        return ''.join(re.findall(r'<Line [^>]*/>', part[:part.index('</Metadata>')]))
    head = 'Title="Bloodborne" Author="me" PatchVer="1.0" AppVer="01.09" AppElf="eboot.bin" isEnabled="true"'
    put(data / 'patches/speed.xml', f'<Patch><Metadata Name="Own speed" {head}><PatchList>{lines("60 FPS++")}</PatchList></Metadata>'
        f'<Metadata Name="Own size" {head}><PatchList>{lines("Resolution Patch 1280x720 (16:9)")}</PatchList></Metadata></Patch>')


def with_saves(data):
    save = data / 'user/savedata/1/CUSA03173/SPRJ0005'
    put(save / 'userdata0000', bytes(range(256)) * 64)
    put(save / 'sce_sys/param.sfo', b'sfo')
    os.chmod(save / 'userdata0000', stat.S_IREAD)
    for n in range(12):
        put(data / f'user/save-backups/20200101-0000{n:02}/savedata/x', 'x')


CASES = {
    # name: (bbport.ini, more environment, files to make first)
    'plain': (None, {}, no_files),
    'first': (dict(QHD, show_fps='0'), {}, no_files),
    'ultrawide': (ULTRA, {}, no_files),
    'ultrawide-inner': (dict(output_res='2560x1080', upscaler='fsr3', preset='2', hud_position='35'), {}, no_files),
    'ultrawide-bare': (dict(ULTRA, quit_to_desktop='0', pc_menu='0', rebirth='0'), {}, no_files),
    'fov': (dict(QHD, fov='60'), {}, no_files),
    'old-cpu': (dict(QHD, legacy_cpu='1'), {}, no_files),
    'sharp-ui': (dict(QHD, sharp_ui='1'), {}, no_files),
    'effects-off': (dict(output_res='1280x720', fps_mode='30', upscaler='taa', effect_chromatic_aberration='0', effect_dof='0', effect_motion_blur='0', effect_ssao='0', effect_game_aa='0', effect_dynamic_shadows='0', effect_ssr='1', skip_intro='1', model_lod='2', steady_cloth='0'), {}, no_files),
    'cheats': (dict(QHD, preset='0', debug_camera='1', debug_menu='1', cheat_no_death='1', cheat_stealth='1', cheat_silent='1', cheat_rally_no_decay='1', cheat_enemy_control='1', tweak_no_rally='1', tweak_camera_distance='1', tweak_no_camera_rotation='1', tweak_easy_run='1', tweak_ragdoll='1', tweak_circle_confirm='1', model_lod='-2'), {}, no_files),
    'uncapped': (dict(QHD, fps_mode='uncap', frame_cap='120'), {}, no_files),
    'ninety': (dict(output_res='3840x2160', upscaler='fsr4', preset='3', fps_mode='90', object_motion_cache='1'), {}, no_files),
    'no-quit': (dict(QHD, quit_to_desktop='0'), {}, no_files),
    'no-pc-menu': (dict(QHD, pc_menu='0'), {}, no_files),
    'no-rebirth': (dict(QHD, rebirth='0'), {}, no_files),
    'live': (dict(QHD, live_resolution='1'), {}, no_files),
    'live-auto': (dict(QHD, live_resolution='auto', effect_dof='0'), {}, no_files),
    'small-card': (dict(upscaler='fsr3', preset='3'), {'BB_LOW_VRAM': '1'}, no_files),
    'mods': (dict(QHD), {}, with_mods),
    'mods-off': (dict(QHD), {'BB_MODS_ENABLED': '0'}, with_mods),
    'patches': (dict(QHD), {}, with_patches),
    'own-speed': (dict(QHD), {}, with_own_speed),
    'saves': (dict(QHD), {'PREP_EXIT': '7'}, with_saves),
    'pal': (dict(QHD), {'BB_CONTENT_SKU': 'trial', 'BB_PATCHES': 'Unlock Game Region'}, no_files),
}


def environment(data, extra, mode):
    env = {k: v for k, v in os.environ.items() if not k.startswith('BB_')}
    env.update({
        'BB_GAME_DIR': str(GAME).replace('/', '\\'), 'BB_DATA_DIR': str(data), 'BB_USER_DIR': str(data / 'user'), 'BB_CONFIG': str(data / 'bbport.ini'),
        'BB_PROBE': str(WORK / 'bin' / 'probe.cmd'), 'BB_FULLSCREEN': '1', 'BB_PRESENT_MODE': 'Mailbox', 'BB_LOW_LATENCY': 'auto', 'BB_FPS': '60',
        'BB_SHARED_GRAPHICS_CONFIG': '1', 'BB_FSR411_BACKEND': 'vk', 'BB_FSR411_NATIVE': '0', 'BB_LANGUAGE': '1', 'BB_VOICE_LANGUAGE': 'auto',
        'BB_MENU_KEY': 'Insert', 'BB_MENU_PAD': 'l3+r3', 'BB_SAVE_BACKUPS': '1', 'BB_ONLINE': '0', 'BB_DISCORD': '0', 'BB_MODS_ENABLED': '1',
        'BB_MODS_DIR': str(data / 'mods'), 'PYTHONUNBUFFERED': '1', 'PYTHONIOENCODING': 'utf-8', 'PREP_SNAPSHOT': str(data / 'snapshot.json')})
    env.update(extra)
    if mode == 'blood':
        env['BB_GAME_MUTEX'] = 'Local\\bbprep-compare'
    return env


def run(name, mode):
    """One preparation, always in the same folder, then moved away."""
    ini, extra, files = CASES[name]
    data, kept = WORK / 'data', WORK / mode / name
    for old in (data, kept):
        remove(old)
    (data / 'user').mkdir(parents=True)
    if ini is not None:
        put(data / 'bbport.ini', ''.join(f'{k}={v}\n' for k, v in ini.items()))
    files(data)
    program = [str(PORT / 'Bloodborne.exe'), '--run'] if mode == 'original' else [str(PREP)]
    began = time.perf_counter()
    with open(data / 'run.log', 'wb') as log:
        code = subprocess.run(program, env=environment(data, extra, mode), cwd=PORT, stdin=subprocess.DEVNULL, stdout=log, stderr=log).returncode
    seconds = time.perf_counter() - began
    (data / 'result.json').write_text(json.dumps({'code': code, 'seconds': seconds}))
    kept.parent.mkdir(parents=True, exist_ok=True)
    data.rename(kept)
    return seconds


def remove(path):
    def writable(func, p, _):
        os.chmod(p, stat.S_IREAD | stat.S_IWRITE)
        func(p)
    if path.exists():
        shutil.rmtree(path, onexc=writable)


# ---- comparing

def digest(path):
    with open(path, 'rb') as f:
        return hashlib.file_digest(f, 'sha256').hexdigest()


def plain(text):
    """Without what differs between any two runs."""
    text = re.sub(r'mod-game-[\w-]+', 'mod-game-*', text)
    text = re.sub(r'\d{8}-\d{6}', '<time>', text)
    return text


def tree(root):
    files = {}
    for folder, _, names in os.walk(root):
        for name in names:
            path = Path(folder) / name
            rel = plain(path.relative_to(root).as_posix())
            if rel not in {'run.log', 'result.json', 'snapshot.json'} | STEPS:
                files.setdefault(rel, []).append(path)
    return files


# Written by the original for its own later steps and for people who study the game; nothing else reads them, and
# the game's start would wait for 390 MB more.
STEPS = {f'out/{n}' for n in ('boot.bin', 'eboot.elf', 'entry.bin', 'boot-libc.bin', 'libc-link.json')}


def said(path):
    """The log's lines, without what is known to differ: the step that is gone, the original's check of its own
    scripts, and the reason a broken patch file cannot be read, which comes from another XML reader."""
    data = path.read_bytes()
    try:
        text = data.decode()
    except UnicodeDecodeError:
        text = data.decode('cp1252', errors='replace')  # the original writes a log in the PC's own characters
    lines = plain(text.replace('\r\n', '\n')).splitlines()
    lines = [line for line in lines if not line.startswith(('Linked native libc: ', 'Files: 1 differ from the package'))]
    # That step replaced strlen as well, and said so a second time.
    twice = 'CPU compatibility: replaced BMI1 strlen in the generated libc image'
    if lines.count(twice) == 2:
        lines.remove(twice)
    # The original writes this one to the other stream, so its place in the log is by chance.
    broken = [line for line in lines if line.startswith('Patches: broken.xml: ')]
    return [line for line in lines if line not in broken] + ['Patches: broken.xml' for _ in broken]


def compare(name):
    a, b = WORK / 'original' / name, WORK / 'blood' / name
    wrong = []
    left, right = tree(a), tree(b)
    for rel in sorted(left.keys() | right.keys()):
        if rel not in right or rel not in left or len(left[rel]) != len(right[rel]):
            wrong.append(f'{rel}: only in {"the original" if rel in left else "Blood"}')
        elif [digest(p) for p in left[rel]] != [digest(p) for p in right[rel]]:
            wrong.append(f'{rel}: differs')
    results = [json.loads((r / 'result.json').read_text()) for r in (a, b)]
    if results[0]['code'] != results[1]['code']:
        wrong.append(f'exit code: {results[0]["code"]} and {results[1]["code"]}')
    shots = [json.loads((r / 'snapshot.json').read_text(encoding='utf-8')) if (r / 'snapshot.json').exists() else {} for r in (a, b)]
    for part in ('args', 'env', 'view'):
        x, y = (json.loads(plain(json.dumps(s.get(part, {})))) for s in shots)
        if part == 'args':
            if x != y:
                wrong.append(f'arguments: {[a for a in x if a not in y]} and {[a for a in y if a not in x]}, {len(x)} and {len(y)}')
            continue
        x.pop('DISABLE_LAYER_AMD_SWITCHABLE_GRAPHICS_1', None)  # set by the original's exe, here by the launcher
        x.pop('BB_RESTART_COMMAND', None), y.pop('BB_RESTART_COMMAND', None), y.pop('BB_GAME_MUTEX', None)
        for key in sorted(x.keys() | y.keys()):
            if x.get(key) != y.get(key):
                wrong.append(f'{part} {key}: {x.get(key)} and {y.get(key)}')
    logs = [said(r / 'run.log') for r in (a, b)]
    if logs[0] != logs[1] and set(logs[0]) == set(logs[1]):
        wrong.append('the lines of the log are in another order')
    elif logs[0] != logs[1]:
        for line in sorted(set(logs[0]) - set(logs[1])):
            wrong.append(f'only the original prints: {line}')
        for line in sorted(set(logs[1]) - set(logs[0])):
            wrong.append(f'only Blood prints: {line}')
    return wrong, sum(map(len, left.values())), len(shots[0].get('view', {}))


def main():
    sys.stdout.reconfigure(encoding='utf-8')
    args = sys.argv[1:]
    if args[:1] == ['--game']:
        return snapshot(args[1:])
    keep = '--keep' in args
    only_original = '--original' in args
    names = [a for a in args if not a.startswith('--')] or list(CASES)
    stand_in = WORK / 'bin'
    stand_in.mkdir(parents=True, exist_ok=True)
    (stand_in / 'probe.cmd').write_text(f'@"{sys.executable}" "{Path(__file__).resolve()}" --game %*\n')
    shutil.copy2(PORT / 'bin' / 'bb-gpu-capabilities.exe', stand_in)
    game_files()
    bad = 0
    for name in names:
        if not (WORK / 'original' / name / 'result.json').exists():
            run(name, 'original')
        if only_original:
            continue
        seconds = run(name, 'blood')
        wrong, files, seen = compare(name)
        before = json.loads((WORK / 'original' / name / 'result.json').read_text())['seconds']
        print(f'{"DIFFERS" if wrong else "same":8}{name:18}{files:5} files, {seen:5} in the view   original {before:6.2f} s, Blood {seconds:6.2f} s', flush=True)
        for line in wrong[:40]:
            print('    ' + line[:400])
        bad += bool(wrong)
        if not keep and not wrong:
            remove(WORK / 'blood' / name)
    return bad


if __name__ == '__main__':
    sys.exit(main())
