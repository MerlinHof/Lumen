"""The production publication gate must catch 8.1-incompatible manifests."""
import hashlib
import json
from pathlib import Path
import runpy
import tempfile
import zipfile

ROOT = Path(__file__).resolve().parents[2]
verify = runpy.run_path(str(ROOT / 'tools/verify-wireless-release.py'))['verify']
VERSION = '8.8'
ARM = b'\x7fELF\1\1\1' + bytes(9) + b'\2\0\x28\0' + bytes(8192)


def digest(content):
    return hashlib.sha256(content).hexdigest()


with tempfile.TemporaryDirectory() as work:
    dist = Path(work)
    package = dist / f'LUMEN-{VERSION}.lumen-system'
    metadata = dist / f'LUMEN-{VERSION}.wireless.json'
    for api in (1, None, '1', True):
        manifest = dict(format='lumen-system-1', version=VERSION, files=[
            dict(path='lumen/bin/lumen', size=len(ARM), sha256=digest(ARM))])
        if api is not None:
            manifest['api'] = api
        with zipfile.ZipFile(package, 'w') as archive:
            archive.writestr('manifest.json', json.dumps(manifest))
            archive.writestr('payload/lumen/bin/lumen', ARM)
        metadata.write_text(json.dumps(dict(
            format='lumen-system-1', version=VERSION,
            url=f'https://github.com/MerlinHof/Lumen/releases/download/v{VERSION}/{package.name}',
            sha256=digest(package.read_bytes()), size=package.stat().st_size,
            installed_size=len(ARM))))
        try:
            verify(dist, VERSION, f'v{VERSION}')
        except ValueError as error:
            assert type(api) is not int and 'numeric api=1' in str(error), error
        else:
            assert type(api) is int, 'Malformed legacy API accepted despite a valid download hash'
print('PASS wireless release gate rejects absent, string and boolean legacy API fields.')
