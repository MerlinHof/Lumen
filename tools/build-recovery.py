#!/usr/bin/env python3
"""Build a short-lived recovery executable for a verified stable Kindle package."""
import hashlib
import json
import os
import runpy
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory
from zipfile import ZipFile

from build import ROOT, dependencies
from package import add_zip_entry


def build_recovery():
    version = (ROOT / 'VERSION').read_text().strip()
    package = ROOT / 'dist' / f'LUMEN-{version}'
    metadata = json.loads(package.with_suffix(package.suffix + '.wireless.json').read_text())
    archive = package.with_suffix(package.suffix + '.lumen-system')
    expected_url = f'https://github.com/MerlinHof/Lumen/releases/download/v{version}/{archive.name}'
    digest = hashlib.sha256(archive.read_bytes()).hexdigest()
    if (metadata['url'] != expected_url or metadata['sha256'] != digest
            or metadata['size'] != archive.stat().st_size):
        raise RuntimeError('Build the verified stable package before building recovery.')
    output = package.with_suffix(package.suffix + '-wireless-recovery.arm')
    mupdf, zig, libs = dependencies('kindle')
    flags = ['-target', 'arm-linux-musleabi', '-mcpu=cortex_a9']
    env = dict(os.environ, ZIG_GLOBAL_CACHE_DIR=str(ROOT / '.local/cache/zig'),
               ZIG_LOCAL_CACHE_DIR=str(ROOT / '.local/cache/zig-local'))
    with TemporaryDirectory() as temporary:
        temp = Path(temporary)
        with ZipFile(archive) as release:
            launcher = release.read('payload/lumen/launch.sh')
        (temp / 'recovery_release.h').write_text(
            'static const unsigned char recovery_launcher[] = {\n' +
            ',\n'.join(','.join(str(byte) for byte in launcher[i:i+24])
                        for i in range(0,len(launcher),24)) + '\n};\n' +

            f'#define RECOVERY_URL "{expected_url}"\n#define RECOVERY_SHA256 "{digest}"\n'
            f'#define RECOVERY_SIZE {metadata["size"]}\n#define RECOVERY_INSTALLED {metadata["installed_size"]}\n')
        objects = []
        for source in ['tools/device/wireless-recovery.c', 'lumen/system/system_update.c',
                       'lumen/system/packages.c', 'lumen/system/library.c', 'lumen/system/services.c']:
            obj = temp / (Path(source).stem + '.o')
            includes = [temp, mupdf / 'include', ROOT / 'lumen/system', ROOT / 'tools/sdk',
                        ROOT / 'build/generated']
            subprocess.run([zig, 'cc', *flags, '-Os', '-ffunction-sections', '-fdata-sections',
                            *[f'-I{directory}' for directory in includes],
                            '-c', ROOT / source, '-o', obj], check=True, env=env)
            objects.append(obj)
        subprocess.run([zig, 'c++', *flags, '-static', '-s', '-Wl,--gc-sections',
                        *objects, *libs, '-lm', '-o', output], check=True, env=env)
    if not 4096 <= output.stat().st_size <= 64 * 1024 * 1024:
        raise RuntimeError('Recovery executable is outside the Kindle upload limits.')
    checksum = output.with_suffix('.arm.sha256')
    checksum.write_text(f'{hashlib.sha256(output.read_bytes()).hexdigest()}  {output.name}\n')
    bundle = output.with_suffix('.zip')
    with ZipFile(bundle, 'w') as archive:
        add_zip_entry(archive, output.name, output.read_bytes())
        add_zip_entry(archive, checksum.name, checksum.read_bytes())
        script = ROOT / 'tools/install-wirelessly.py'
        add_zip_entry(archive, 'Install-LUMEN-Wirelessly.py', script.read_bytes())
        command=runpy.run_path(str(script))['recovery_command']
        command_text=command(output.name,checksum.read_text().split()[0])
        if len(command_text)>=512:
            raise RuntimeError('Recovery command exceeds the Kindle Terminal input limit.')
        add_zip_entry(archive,'Kindle-Recovery-Command.txt',(command_text+'\n').encode())
    print(bundle)


if __name__ == '__main__':
    build_recovery()
