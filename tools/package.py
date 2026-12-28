"""Make release files from a clean x86 build. Only explicitly named inputs ship."""
from pathlib import Path
from zipfile import ZipFile, ZIP_DEFLATED
import argparse
import hashlib
import json
import re
import subprocess
from fomod import installer

ROOT = Path(__file__).resolve().parents[1]
ASSETS = ROOT / 'assets'
BUILD = ROOT / 'build'
PREFIX = 'MojaveSense-1.1.0'
TRANSLATION = 'MCM/Translations/MojaveSense.ini'


def checked(path):
    if not path.is_file() or ROOT not in path.resolve().parents:
        raise ValueError(f'Bad input {path.name}')
    return path.read_bytes()


def write_zip(path, files):
    with ZipFile(path, 'w', compression=ZIP_DEFLATED, compresslevel=9) as output:
        for name, data in sorted(files.items()):
            if (name.startswith('/') or '..' in Path(name).parts or '\\' in name
                    or Path(name).suffix.lower() in {'.wav', '.ogg', '.mp3', '.bsa', '.esm',
                                                    '.esp', '.bin', '.log', '.tsv'}):
                raise ValueError(name)
            output.writestr(name, data)
    with ZipFile(path) as output:
        if output.testzip() is not None or set(output.namelist()) != files.keys():
            raise ValueError(path)


def assets():
    names = ['Config/MojaveSense.ini', 'MCM/MojaveSense.json', TRANSLATION,
             'textures/interface/MCMExtender/MojaveSense.dds']
    for glow in ('', 'glow_'):
        buttons = 'a b x y lb rb lt rt ls rs'.split()
        if glow:
            buttons += ['start', 'back']
        names += ['textures/interface/shared/button/' + glow + 'general_button_' + key + '.dds'
                  for key in buttons]
    return {name: checked(ASSETS / name) for name in names}


def layout(raw, expected):
    # Emit only binding names and numeric UV data. No source artwork or comments.
    rows = {}
    coords = set()
    for line in raw.decode('ascii').splitlines():
        if not line.strip() or line.lstrip().startswith('#'):
            continue
        name, values = line.split(None, 1)
        sheet, idx, dim, *uv = [v.strip() for v in values.split(',')]
        if (not re.fullmatch(r'[\w.-]+\.dds', name, re.I) or name.lower() in rows
                or len(uv) != 5 or dim != '2D' or not all(0 <= float(x) <= 1 for x in uv)):
            raise ValueError(name)
        button = name.lower() in expected
        if sheet != ('MojaveSense0.dds' if button else 'InterfaceShared0.dds') or idx != str(int(button)):
            raise ValueError(name)
        if button:
            coords.add(tuple(uv[:2]))
        rows[name.lower()] = name + '\t\t' + ', '.join(
            [sheet, idx, dim] + [format(float(x), '.6f') for x in uv])
    if len(coords) != 22 or not expected.issubset(rows):
        raise ValueError('Missing or overlapping PlayStation prompts')
    return ('# MojaveSense - HUD bindings\r\n' + '\r\n'.join(rows.values()) + '\r\n').encode('ascii')


def package(output, layouts):
    output.mkdir(parents=True, exist_ok=True)
    common = assets()
    ru = checked(ROOT / 'locales/ru/MojaveSense.ini').decode('utf-8')
    en = common[TRANSLATION].decode('ascii')
    keys = set(re.findall(r'"\$(\w+)"', common['MCM/MojaveSense.json'].decode('utf-8')))
    json.loads(common['MCM/MojaveSense.json'])
    for translation in (ru, en):
        if set(re.findall(r'^\$(\w+)=', translation, re.M)) != keys:
            raise ValueError('MCM translation keys do not match menu')
    base = {'xinput1_3.dll': checked(BUILD / 'xinput1_3.dll'),
            'MojaveSense.ini': checked(ROOT / 'src/MojaveSense.ini'),
            'Data/NVSE/Plugins/MojaveSense.dll': checked(BUILD / 'MojaveSense.dll')}
    base.update({'Data/' + k: v for k, v in common.items()})
    expected = {Path(k).name for k in common if '/button/' in k}
    packages, translations, tables = [], {}, {}
    for mode, source in layouts.items():
        dest = BUILD / mode
        subprocess.run([BUILD / 'buttons.exe', source, dest], check=True)
        for k, v in common.items():
            if '/button/' in k and checked(dest / 'Data' / k) != v:
                raise ValueError(k)
        hud = base.copy()
        idx = 'Data/textures/interface/InterfaceShared.tai'
        hud[idx] = layout(checked(dest / idx), expected)
        tables[mode] = hud[idx]
        for k in ['Data/textures/interface/MojaveSense0.dds'] + [
                'Data/textures/terminals/bb' + key + state + '.dds'
                for key in ('lt', 'rt', 'x') for state in ('on', 'off')]:
            hud[k] = checked(dest / k)
        if mode == 'Vanilla':
            standard = hud
        else:
            if [k for k in hud if hud[k] != standard[k]] != [idx]:
                raise ValueError('Unexpected differences in HUD assets')
            patch = output / f'{PREFIX}-Patch-{mode}.zip'
            write_zip(patch, {idx: hud[idx]})
            packages.append(patch)
            continue
        for lang, text, enc in [('EN', en, 'ascii'), ('RU', ru, 'cp1251')]:
            files = hud.copy()
            files['Data/' + TRANSLATION] = text.replace('\r\n', '\n').replace('\n', '\r\n').encode(enc)
            translations[lang] = files['Data/' + TRANSLATION]
            name = output / f'{PREFIX}-{lang}.zip'
            write_zip(name, files)
            packages.append(name)
    fomod = output / f'{PREFIX}-FOMOD.zip'
    write_zip(fomod, installer(standard, translations, tables, checked(ROOT / 'docs/vegas.gif')))
    packages.append(fomod)
    sums = ''.join(hashlib.sha256(p.read_bytes()).hexdigest() + '  ' + p.name + '\n'
                   for p in sorted(packages))
    (output / 'SHA256SUMS.txt').write_text(sums, encoding='ascii', newline='\n')
    print(sums, end='')


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('--out', type=Path, default=ROOT / 'dist')
    parser.add_argument('--game', type=Path, required=True)
    parser.add_argument('--vui', type=Path)
    parser.add_argument('--clean', type=Path)
    args = parser.parse_args()
    modes = {'Vanilla': args.game / 'Data/Fallout - Textures2.bsa'}
    for label, folder in [('VUIPlus', args.vui), ('CleanHUD', args.clean)]:
        if folder:
            modes[label] = folder / 'textures/interface/InterfaceShared.tai'
    package(args.out, modes)
