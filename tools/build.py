#!/usr/bin/env python3
"""Build explicit source/object lists; never link stray files from an output directory."""
import argparse,json,os,shlex,subprocess
from pathlib import Path
from tempfile import NamedTemporaryFile
from concurrent.futures import ThreadPoolExecutor
ROOT=Path(__file__).resolve().parents[1]
def sources():
    return [s.strip() for s in (ROOT/'tools/config/sources.txt').read_text().splitlines() if s.strip() and not s.startswith('#')]
def dependencies(target):
    mupdf=Path(os.environ.get('MUPDF',ROOT/'.local/deps/mupdf')).resolve()
    zig=Path(os.environ.get('ZIG',ROOT/'.local/deps/zig/zig')).resolve()
    libdir=mupdf/'build'/('lumen-host' if target=='host' else 'lumen-arm')
    libs=[libdir/'libmupdf.a',libdir/'libmupdf-third.a']
    if not all(p.is_file() for p in libs):raise SystemExit('MuPDF libraries missing. Run python3 tools/setup.py '+target)
    if target=='kindle' and not zig.is_file():raise SystemExit('Zig missing. Run python3 tools/setup.py kindle')
    return mupdf,zig,libs
def object_path(target,source):return ROOT/'build'/target/'obj'/Path(source).with_suffix('.o')
def write_runtime_version():
    """Generate the C identity from the same VERSION read by release packaging."""
    from package import validate_version
    version=validate_version((ROOT/'VERSION').read_text().strip())
    header=ROOT/'build/generated/lumen-version.inc'
    content=f'#define LUMEN_VERSION "{version}"\n'
    header.parent.mkdir(parents=True,exist_ok=True)
    if not header.is_file() or header.read_text()!=content:
        with NamedTemporaryFile(mode='w',dir=header.parent,prefix='.lumen-version-',delete=False) as tmp:
            tmp.write(content)
        os.replace(tmp.name,header)
    return version
def build(target,jobs=None):
    jobs=jobs or min(os.cpu_count() or 1,4)
    write_runtime_version()
    subprocess.run([os.sys.executable,str(ROOT/"tools/pack-ui-fonts.py")],check=True)
    subprocess.run([os.sys.executable,str(ROOT/"tools/embed-runtime.py")],check=True)
    subprocess.run([os.sys.executable,str(ROOT/"tools/gen-app-catalog.py")],check=True)
    mupdf,zig,libs=dependencies(target)
    env=dict(os.environ,ZIG_GLOBAL_CACHE_DIR=str(ROOT/'.local/cache/zig'),ZIG_LOCAL_CACHE_DIR=str(ROOT/'.local/cache/zig-local'))
    compiler=['clang'] if target=='host' else [str(zig),'cc','-target','arm-linux-musleabi','-mcpu=cortex_a9']
    flags=['-O2' if target=='host' else '-Os','-Wall','-Wextra','-I'+str(mupdf/'include'),'-I'+str(ROOT/'build/generated')]
    if target=='host':flags+=['-DLUMEN_HOST']
    def compile_source(source):
        obj=object_path(target,source);obj.parent.mkdir(parents=True,exist_ok=True);dep=obj.with_suffix('.d');signature=obj.with_suffix('.command.json')
        unit_flags=flags+(['-O2'] if target=='kindle' and source in ('system/ui/ui.c','system/device.c','system/unicode.c') else [])
        if source=='system/markdown.c':
            unit_flags += ['-DCMARK_GFM_STATIC_DEFINE'] + ['-I'+str(mupdf/path) for path in
                ('thirdparty/cmark-gfm/src','scripts/cmark-gfm','thirdparty/cmark-gfm/extensions')]
        cmd=compiler+unit_flags+['-MMD','-MF',str(dep),'-c',str(ROOT/'lumen'/source),'-o',str(obj)]
        stale=not obj.exists() or not dep.exists() or not signature.exists()
        if not stale:
            try:
                paths=shlex.split(dep.read_text().replace('\\\n',' ').split(':',1)[1])
                stale=json.loads(signature.read_text())!=cmd or any(not Path(p).exists() or Path(p).stat().st_mtime_ns>obj.stat().st_mtime_ns for p in paths)
            except (OSError,ValueError,IndexError):stale=True
        if stale:subprocess.run(cmd,env=env,check=True);signature.write_text(json.dumps(cmd))
        return obj
    with ThreadPoolExecutor(max_workers=jobs) as pool:
        objects=list(pool.map(compile_source,sources()))
    binary=ROOT/'build'/target/('lumen-host' if target=='host' else 'lumen')
    link=['clang++'] if target=='host' else [str(zig),'c++','-target','arm-linux-musleabi','-mcpu=cortex_a9','-static','-s','-Wl,--gc-sections']
    subprocess.run(link+[str(p) for p in objects+libs]+['-lm']+(['-lpthread'] if target=='host' else [])+['-o',str(binary)],env=env,check=True)
    def compile_app(manifest):
        subprocess.run([os.sys.executable,str(ROOT/'tools/build-app.py'),str(manifest),'--target',target],env=env,check=True)
    with ThreadPoolExecutor(max_workers=jobs) as pool:
        list(pool.map(compile_app,sorted((ROOT/'lumen/apps').glob('*/package.json'))))
    subprocess.run([os.sys.executable,str(ROOT/'tools/export-sdk.py'),'--output',
                    str(binary.parent/'lumen-app-sdk.zip')],check=True)
    print(binary)
    return binary
if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('target',choices=['host','kindle'],default='host',nargs='?')
    parser.add_argument('--jobs',type=int)
    args=parser.parse_args()
    if args.jobs is not None and args.jobs<1:parser.error('--jobs must be positive')
    build(args.target,args.jobs)
