#!/usr/bin/env python3
"""Collect redistribution notices and source references for the reviewed macOS build."""
from pathlib import Path
import re
import shutil
import sys

out, prefix = [Path(p).absolute() for p in sys.argv[1:]]
licenses = out / 'LICENSES'
recipes = out / 'Source/Homebrew'
licenses.mkdir()
recipes.mkdir(parents=True)
files = {
    'dbus': 'COPYING AUTHORS',
    'double-conversion': 'LICENSE',
    'freetype': 'LICENSE.TXT',
    'gettext': '',
    'glib': 'LGPL-2.1-or-later.txt',
    'graphite2': 'COPYING LICENSE',
    'harfbuzz': 'COPYING',
    'icu4c@78': 'LICENSE',
    'libarchive': 'COPYING',
    'libb2': 'COPYING',
    'libpng': 'LICENSE',
    'lz4': 'LICENSE',
    'md4c': 'LICENSE.md',
    'pcre2': 'LICENCE.md COPYING',
    'qtbase': 'share/qt/sbom/qtbase-6.10.1.spdx',
    'sdl2': 'LICENSE.txt',
    'xz': 'COPYING COPYING.0BSD',
    'zstd': 'LICENSE',
}
kegs = dict(line.split() for line in (out / 'components.txt').read_text().splitlines())
if kegs.keys() != files.keys():
    raise ValueError(f'Review changed dependencies: {kegs.keys() ^ files.keys()}')
for name, src in {
    'MIT-Mobi2Dev.txt': 'LICENSE',
    'GPL-2.0.txt': 'emulator/COPYING',
    'Emulator-notice.txt': 'emulator/UPSTREAM-LICENSE',
    'FreeType-FTL.txt': 'packaging/macos/FTL.txt',
    'Homebrew.txt': prefix / 'Homebrew/LICENSE.txt',
    'GPL-3.0.txt': prefix / 'opt/ffmpeg/COPYING.GPLv3',
    'LGPL-3.0.txt': prefix / 'opt/ffmpeg/COPYING.LGPLv3',
    'LGPL-2.1.txt': prefix / 'opt/ffmpeg/COPYING.LGPLv2.1',
    'Apache-2.0.txt': prefix / 'opt/qtgrpc/LICENSE.Apache-2.0.txt',
}.items():
    shutil.copyfile(src, licenses / name)
source = ['# Runtime library source locations\n',
          'Use the source archives below with the matching Homebrew recipes and patches in this folder. '
          'Versions with an underscore include a Homebrew revision. SHA-256 values come from the recipes. '
          'The packager changes local library paths in staged binaries only. '
          'See ../mobi2dev/packaging/macos/README.md for the build and replacement procedure.\n']
for name, version in kegs.items():
    keg = prefix / 'Cellar' / name / version
    for item in files[name].split():
        shutil.copyfile(keg / item, licenses / (name + '-' + Path(item).name))
    formula = keg / '.brew' / (name + '.rb')
    shutil.copyfile(formula, recipes / formula.name)
    recipe = formula.read_text()
    urls = re.findall(r'^\s*url "(https://[^"]+)"\n(?:\s*mirror .*\n)*\s*sha256 "([a-f0-9]{64})"', recipe, re.M)
    if not urls:
        raise ValueError(f'Missing source URL for {name}')
    source.append(f'## {name} {version}\n')
    for url, digest in urls:
        if url == urls[0][0] or 'patch' in url or url.endswith('.diff'):
            source.append(f'- <{url}> — SHA-256 `{digest}`')
    source.append('')
    if name == 'qtbase':
        source.append('Archive mirror — <https://download.qt.io/archive/qt/6.10/6.10.1/submodules/qtbase-everywhere-src-6.10.1.tar.xz>\n')
    if name == 'lz4':
        header = (keg / 'include/lz4.h').read_text()
        (licenses / 'lz4-library.txt').write_text(header.split('*/', 1)[0] + '*/\n')
(recipes / 'SOURCES.md').write_text('\n'.join(source))
shutil.copyfile('packaging/macos/NOTICES.md', licenses / 'README.md')
shutil.copyfile('packaging/macos/RELEASE.md', out / 'README.txt')
