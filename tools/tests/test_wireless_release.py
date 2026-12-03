"""The production publication gate must catch 8.1-incompatible manifests."""
import hashlib
import json
from pathlib import Path
import runpy
import sys
import tempfile
import zipfile

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0,str(ROOT / 'tools'))
verify = runpy.run_path(str(ROOT / 'tools/verify-wireless-release.py'))['verify']
VERSION = '8.8'
ARM = b'\x7fELF\1\1\1' + bytes(9) + b'\2\0\x28\0' + bytes(8192)


def digest(content):
    return hashlib.sha256(content).hexdigest()


with tempfile.TemporaryDirectory() as work:
    dist = Path(work)
    package = dist / f'LUMEN-{VERSION}.lumen-system'
    metadata = dist / f'LUMEN-{VERSION}.wireless.json'
    for api, binary_version in ((1, VERSION), (None, VERSION), ('1', VERSION), (True, VERSION), (1, '8.7')):
        binary=ARM + f'LUMEN {binary_version} / MuPDF '.encode('ascii')
        manifest = dict(format='lumen-system-1', version=VERSION, files=[
            dict(path='lumen/bin/lumen', size=len(binary), sha256=digest(binary))])
        if api is not None:
            manifest['api'] = api
        with zipfile.ZipFile(package, 'w') as archive:
            archive.writestr('manifest.json', json.dumps(manifest))
            archive.writestr('payload/lumen/bin/lumen', binary)
        metadata.write_text(json.dumps(dict(
            format='lumen-system-1', version=VERSION,
            url=f'https://github.com/MerlinHof/Lumen/releases/download/v{VERSION}/{package.name}',
            sha256=digest(package.read_bytes()), size=package.stat().st_size,
            installed_size=len(binary))))
        try:
            verify(dist, VERSION, f'v{VERSION}')
        except ValueError as error:
            if binary_version != VERSION:
                assert 'a native binary other than LUMEN' in str(error), error
            else:
                assert type(api) is not int and 'numeric api=1' in str(error), error
        else:
            assert type(api) is int and binary_version == VERSION, 'Invalid native version or API accepted despite a valid download hash'
print('PASS wireless release gate rejects legacy API errors and mismatched native versions.')
