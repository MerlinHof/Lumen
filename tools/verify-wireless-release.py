#!/usr/bin/env python3
"""Reject published OTA artifacts that the deployed Kindle updater cannot read."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import zipfile

from package import runtime_version_present


def require(condition, message):
    if not condition:
        raise ValueError(message)


def verify(dist, version, tag):
    stem = f'LUMEN-{version}'
    package = dist / (stem + '.lumen-system')
    meta = json.loads((dist / (stem + '.wireless.json')).read_text())
    url = f'https://github.com/MerlinHof/Lumen/releases/download/{tag}/{package.name}'
    require(meta.get('format') == 'lumen-system-1' and meta.get('version') == version and
            meta.get('url') == url, 'Bad wireless release identity')
    require(type(meta.get('size')) is int and 4096 <= meta['size'] <= 128 * 1024**2 and
            package.stat().st_size == meta['size'], 'Wrong wireless download size')
    require(hashlib.sha256(package.read_bytes()).hexdigest() == meta.get('sha256'),
            'Wrong wireless download checksum')
    with zipfile.ZipFile(package) as archive:
        manifest = archive.read('manifest.json')
        require(len(manifest) < 65536, 'Manifest is too large for deployed updaters')
        manifest = json.loads(manifest)
        # 8.1 reads this field before it knows the format; no missing or string API.
        require(type(manifest.get('api')) is int and manifest['api'] == 1,
                'Wireless package needs numeric api=1 for LUMEN 8.1')
        require(manifest.get('format') == 'lumen-system-1' and manifest.get('version') == version,
                'Bad wireless package identity')
        files = manifest.get('files')
        require(isinstance(files, list) and 1 <= len(files) <= 192,
                'Wireless package file count exceeds the deployed updater limit')
        expected = {'manifest.json'}
        total = 0
        for record in files:
            path = record['path']
            require(isinstance(path, str) and len(path.encode()) <= 255 and
                    re.fullmatch(r'[^\s\\]+', path) and
                    all(part not in ('', '.', '..') for part in path.split('/')),
                    'Invalid payload path')
            name = 'payload/' + path
            require(name not in expected, f'Duplicate payload path: {path}')
            expected.add(name)
            content = archive.read(name)
            require(type(record.get('size')) is int and record['size'] == len(content) and
                    record.get('sha256') == hashlib.sha256(content).hexdigest(),
                    f'Wrong payload digest or length: {path}')
            total += len(content)
        actual = archive.namelist()
        require(len(actual) == len(expected) and set(actual) == expected, 'Unexpected archive entries')
        require(type(meta.get('installed_size')) is int and total == meta['installed_size'] and
                4096 <= total <= 160 * 1024**2, 'Wrong installed size for wireless package')
        binary = archive.read('payload/lumen/bin/lumen')
        require(binary[:7] == b'\x7fELF\1\1\1' and binary[16:20] == b'\2\0\x28\0',
                'Wireless package does not contain the supported ARM executable')
        require(runtime_version_present(binary, version),
                f'Wireless package carries a native binary other than LUMEN {version}')
    print(f'PASS wireless metadata, legacy API and {len(files)} payload checksums ({version})')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('version')
    parser.add_argument('--tag')
    parser.add_argument('--dist', type=Path, default=Path('dist'))
    args = parser.parse_args()
    try:
        verify(args.dist, args.version, args.tag or 'v' + args.version)
    except (OSError, KeyError, TypeError, ValueError, zipfile.BadZipFile) as error:
        parser.exit(1, f'Wireless package verification failed: {error}\n')
