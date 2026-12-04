#!/usr/bin/env python3
"""Package only explicit runtime files; never sweep a workspace into a release."""
from pathlib import Path
import hashlib,json,shutil,zipfile,re,os,stat
ROOT=Path(__file__).resolve().parents[1]
def runtime_mapping():
    mapping=json.loads((ROOT/'tools/config/runtime.json').read_text())
    for manifest in sorted((ROOT/'lumen/apps').glob('*/package.json')):
        app_id=json.loads(manifest.read_text())['id']
        if not re.fullmatch(r'[a-z0-9][a-z0-9.-]{0,62}',app_id):
            raise RuntimeError('Invalid app ID in '+str(manifest))
        filename=app_id+'.lumen-app'
        destination='lumen/app-packages/'+filename
        if destination in mapping:
            raise RuntimeError('Duplicate shipped app: '+app_id)
        mapping[destination]=f'build/apps/kindle/{app_id}/{filename}'
    return mapping

def validate_runtime_mapping(mapping):
    from pathlib import PurePosixPath
    for destination,source in mapping.items():
        parts=PurePosixPath(destination)
        if parts.is_absolute() or '..' in parts.parts or any(p.startswith('._') for p in parts.parts):raise RuntimeError('Unsafe package destination')
        if destination!='documents/LUMEN.sh' and (not destination.startswith('lumen/') or (destination in ('lumen/data','lumen/appdata','lumen/backups','lumen/apps') or destination.startswith(('lumen/data/','lumen/appdata/','lumen/backups/','lumen/apps/','lumen/.update/')))):raise RuntimeError('Personal data or backups must never enter a release')
        path=(ROOT/source).resolve()
        if not path.is_relative_to(ROOT):raise RuntimeError('Unsafe package source')
        relative=path.relative_to(ROOT);parts=relative.parts
        if not (relative.is_relative_to('lumen/assets') or relative.is_relative_to('tools/device')
                or (len(parts)==5 and parts[:2]==('lumen','apps') and parts[3:]==('assets','icon.pgm'))
                or parts[0] in {'docs', 'build', 'LICENSE'}):
            raise RuntimeError('Non-runtime package source')
        if parts[0]=='build' and not relative.is_relative_to('build/apps/kindle') and relative.as_posix() not in {'build/kindle/lumen','build/kindle/mobitool','build/kindle/amazon-runtime.tar.gz','build/kindle/lumen-app-sdk.zip'}:raise RuntimeError('Build/test data must never enter a release')
        if any(p in {'.git','.local','dist','backups','data'} for p in parts):raise RuntimeError('Unsafe package source')

def validate_version(version):
    if not re.fullmatch(r'[1-9][0-9]{0,3}\.[0-9](?:\.[1-9][0-9]{0,2})?',version):
        raise RuntimeError('Use MAJOR.MINOR for stable or MAJOR.MINOR.PATCH for beta.')
    return version

def validate_app_coverage(mapping):
    """Guard the release against missing or stale built-in app archives."""
    apps = {name: path for name, path in mapping.items() if name.startswith('lumen/app-packages/')}
    expected=len(list((ROOT/"lumen/apps").glob("*/package.json")))
    if len(apps)!=expected:
        raise RuntimeError(f"Expected {expected} shipped apps, found {len(apps)}")
    for manifest in (ROOT/'lumen/apps').glob('*/package.json'):
        source = json.loads(manifest.read_text())
        filename = f"lumen/app-packages/{source['id']}.lumen-app"
        with zipfile.ZipFile(ROOT/apps[filename]) as archive:
            built = json.loads(archive.read('manifest.json'))
        for field in ('id','name','api','format','version','entry','surfaces','provides','operations','configuration','launcher','periodic'):
            if built.get(field) != source.get(field):
                raise RuntimeError(f'Stale app archive {filename}: {field}')
        if built['api'] != 2 or built['format'] != 'lumen-app-2':
            raise RuntimeError(f'Expected Protocol 2 archive: {filename}')

def add_zip_entry(archive, name, content, mode=0o644):
    # A repack of the same runtime must preserve the published checksum.
    info=zipfile.ZipInfo(str(name),date_time=(1980,1,1,0,0,0))
    info.create_system=3
    info.external_attr=(stat.S_IFREG | stat.S_IMODE(mode))<<16
    archive.writestr(info,content,compress_type=zipfile.ZIP_DEFLATED,compresslevel=6)

def runtime_version_present(binary, version):
    """The native --version banner is retained in the stripped ARM executable."""
    return f'LUMEN {version} / MuPDF '.encode('ascii') in binary

def package():
    version=validate_version((ROOT/'VERSION').read_text().strip());dist=ROOT/'dist';dist.mkdir(exist_ok=True)
    tag=os.environ.get('LUMEN_RELEASE_TAG','v'+version)
    if tag not in {'v'+version,'lumen-beta'}:raise ValueError('Invalid publication tag')
    mapping=runtime_mapping();validate_runtime_mapping(mapping);validate_app_coverage(mapping)
    native=ROOT/mapping['lumen/bin/lumen']
    if not native.is_file() or not runtime_version_present(native.read_bytes(),version):
        raise RuntimeError(f'Stale Kindle executable: build LUMEN {version} before packaging.')
    bundle=dist/('LUMEN-'+version);payload=bundle/'Kindle'
    if bundle.exists():shutil.rmtree(bundle)
    manifest={}
    for rel,local in mapping.items():
        source=ROOT/local
        if not source.is_file():raise RuntimeError('Missing runtime file: '+local+'; build Kindle first.')
        dest=payload/rel;dest.parent.mkdir(parents=True,exist_ok=True);shutil.copy2(source,dest)
        manifest[rel]=hashlib.sha256(dest.read_bytes()).hexdigest()
    (bundle/'manifest.json').write_text(json.dumps(manifest,indent=2)+'\n')
    (bundle/'release.json').write_text(json.dumps({'version':version,'firmware':'5.12.2.2','architecture':'armv7','runtime_files':len(manifest)},indent=2)+'\n')
    shutil.copy2(ROOT/'tools/config/legacy.json',bundle/'legacy-files.json')
    shutil.copy2(ROOT/'tools/update-device.py',bundle/'Install-LUMEN.py')
    command=bundle/'Install-LUMEN.command'
    command.write_text('''#!/bin/sh
base=$(CDPATH='' cd "$(dirname "$0")" && pwd)
/usr/bin/python3 "$base/Install-LUMEN.py" "$@"
result=$?
printf '\\nPress Enter to close.\\n'
read answer
exit "$result"
''');command.chmod(0o755)
    shutil.copy2(ROOT/'docs/installation.md',bundle/'INSTALL.md')
    shutil.copy2(ROOT/'docs/validation.md',bundle/'VALIDATION.md')
    shutil.copy2(ROOT/'docs/wireless-updates.md',bundle/'wireless-updates.md')
    archive=dist/('LUMEN-'+version+'.zip')
    with zipfile.ZipFile(archive,'w',zipfile.ZIP_DEFLATED,compresslevel=6) as z:
        for p in sorted(bundle.rglob('*')):
            if p.is_file():add_zip_entry(z,Path(bundle.name)/p.relative_to(bundle),p.read_bytes(),p.stat().st_mode)
    (archive.with_suffix('.zip.sha256')).write_text(hashlib.sha256(archive.read_bytes()).hexdigest()+'  '+archive.name+'\n')
    system_archive=dist/f'LUMEN-{version}.lumen-system'
    # Older updaters parse api as an integer before examining the package format.
    system_manifest={'format':'lumen-system-1','api':1,'version':version,'files':[
        {'path':rel,'size':(payload/rel).stat().st_size,'sha256':sha} for rel,sha in sorted(manifest.items())]}
    with zipfile.ZipFile(system_archive,'w',zipfile.ZIP_DEFLATED,compresslevel=6) as z:
        add_zip_entry(z,'manifest.json',json.dumps(system_manifest))
        for rel in sorted(manifest):
            file=payload/rel
            add_zip_entry(z,'payload/'+rel,file.read_bytes(),file.stat().st_mode)
    wireless={'format':'lumen-system-1','version':version,
              'url':f'https://github.com/MerlinHof/Lumen/releases/download/{tag}/{system_archive.name}',
              'size':system_archive.stat().st_size,'installed_size':sum((payload/r).stat().st_size for r in manifest),
              'sha256':hashlib.sha256(system_archive.read_bytes()).hexdigest()}
    (dist/f'LUMEN-{version}.wireless.json').write_text(json.dumps(wireless,indent=2)+'\n')
    size=sum((payload/r).stat().st_size for r in manifest)
    print(f'{len(manifest)} runtime files; {size/1048576:.1f} MiB installed; {archive.stat().st_size/1048576:.1f} MiB download.\n{archive}')
    return bundle
if __name__=='__main__':package()
