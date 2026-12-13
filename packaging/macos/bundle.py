#!/usr/bin/env python3
"""Assemble the unsigned x86_64 macOS app and check its Mach-O dependencies."""
from pathlib import Path
import os
import plistlib
import re
import shutil
import subprocess
import sys

build, out, prefix = [Path(p).absolute() for p in sys.argv[1:]]
opt = prefix / 'opt'
app = out / 'Mobi2Dev.app/Contents'
frameworks = app / 'Frameworks'
queue = []
originals = {}
kegs = set()


def copy(src, dest):
    dest.parent.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(src, dest)


def binary(src, dest):
    if dest.exists():
        return
    copy(src, dest)
    dest.chmod(0o755)
    queue.append(dest)
    originals[dest] = src
    origin = src.resolve()
    if prefix / 'Cellar' in origin.parents:
        keg = origin.relative_to(prefix / 'Cellar')
        kegs.add(keg.parts[:2])


def dependency(path):
    if path.startswith("@rpath/Qt"):
        path = str(opt / "qtbase/lib" / path.removeprefix("@rpath/"))
    if not path.startswith((str(opt) + '/', str(prefix / 'Cellar') + '/')):
        raise ValueError(f'Unrecognized dependency {path}')
    src = Path(path)
    if '.framework/' not in path:
        dest = frameworks / src.name
    else:
        folder = frameworks / (src.name + '.framework')
        dest = folder / 'Versions/A' / src.name
        if not dest.exists():
            for resource in ('Info.plist', 'PrivacyInfo.xcprivacy'):
                original = src.parent / 'Resources' / resource
                if original.exists():
                    copy(original, dest.parent / 'Resources' / resource)
            (folder / 'Versions/Current').symlink_to('A')
            for name in (src.name, 'Resources'):
                (folder / name).symlink_to('Versions/Current/' + name)
    binary(src, dest)
    return dest


def lines(*args):
    return subprocess.check_output(args, text=True).splitlines()


def links(file):
    return [s.strip().split(' (compatibility')[0] for s in lines('otool', '-L', file)[1:]]


def system(path):
    return path.startswith(('/System/Library/', '/usr/lib/'))


def rpaths(file):
    text = '\n'.join(lines('otool', '-l', file))
    return re.findall(r'cmd LC_RPATH\s+cmdsize \d+\s+path (.*?) \(offset', text)


app.mkdir(parents=True)
original = build / 'mobi2dev.app/Contents'
info = plistlib.loads((original / 'Info.plist').read_bytes())
info.update(CFBundleName='Mobi2Dev', CFBundleDisplayName='Mobi2Dev', LSMinimumSystemVersion='26.0')
(app / 'Info.plist').write_bytes(plistlib.dumps(info))
copy(original / 'Resources/Mobi2Dev.icns', app / 'Resources/Mobi2Dev.icns')
(app / 'Resources/qt.conf').write_text('[Paths]\nPrefix = ..\nPlugins = PlugIns\n')
binary(original / 'MacOS/mobi2dev', app / 'MacOS/mobi2dev')
binary(build / 'mobi2dev Console.app/Contents/MacOS/mobigo2_emu', app / 'Helpers/mobigo2_emu')
for name in ('libqcocoa.dylib', 'libqoffscreen.dylib'):
    binary(opt / 'qtbase/share/qt/plugins/platforms' / name, app / 'PlugIns/platforms' / name)

# Process new dependencies as they are discovered. Only relocate the staged copies.
for file in queue:
    changes = []
    deps = links(file)
    if frameworks in file.parents:
        deps = deps[1:]  # LC_ID_DYLIB
        changes += ['-id', '@rpath/' + str(file.relative_to(frameworks))]
    for path in deps:
        if not system(path):
            original_path = path.replace("@loader_path/", str(originals[file].parent) + "/")
            target = dependency(original_path)
            changes += ['-change', path, '@loader_path/' + os.path.relpath(target, file.parent)]
    for path in rpaths(file):
        changes += ['-delete_rpath', path]
    if changes:
        subprocess.run(['install_name_tool', *changes, file], check=True)

for file in queue:
    if rpaths(file) or 'x86_64' not in lines('lipo', '-archs', file)[0]:
        raise ValueError(f'Unexpected architecture or rpath in {file}')
    for path in links(file)[int(frameworks in file.parents):]:
        if system(path):
            continue
        target = (file.parent / path.removeprefix('@loader_path/')).resolve()
        if not path.startswith('@loader_path/') or app not in target.parents or not target.is_file():
            raise ValueError(f'External library {path} in {file}')
(out / 'components.txt').write_text(''.join(f'{name} {version}\n' for name, version in sorted(kegs)))
print(f'Checked {len(queue)} Mach-O files from {len(kegs)} dependencies.')
