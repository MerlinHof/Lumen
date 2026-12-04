#!/usr/bin/env python3
"""Build a version-matched, standalone LUMEN app SDK archive."""
import argparse
import json
from pathlib import Path
from tempfile import NamedTemporaryFile
import zipfile

root = Path(__file__).resolve().parents[1]
version = (root/'VERSION').read_text().strip()
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--output', type=Path)
args = parser.parse_args()
out = args.output or root/'dist'/f'LUMEN-{version}-sdk.zip'
out.parent.mkdir(parents=True, exist_ok=True)

example='''#include "lumen_app.h"
#include "lumen_storage.h"

static int count, dirty;

static void increment(void) {
    if(count < 1000000) { count++; dirty=1; }
}
static void draw(void) {
    char label[64];
    snprintf(label,sizeof(label),"Count: %d",count);
    lumen_page("Counter");
    lumen_component_button("increment",label,1);
}
static int input(const Input *event) {
    static const LumenAction actions[]={{"increment",increment}};
    return lumen_dispatch_click(event,actions,sizeof(actions)/sizeof(*actions));
}
static void save(void) {
    lumen_storage_checkpoint("counter",&count,sizeof(count),&dirty);
}
int main(void) {
    int saved;
    size_t length;
    if(lumen_storage_read("counter",&saved,sizeof(saved),&length) &&
       length==sizeof(saved) && saved>=0 && saved<=1000000)count=saved;
    lumen_run(draw,input,save);
    return 0;
}
'''
sdk = root/'tools/sdk'
# Shell/firmware management is internal, not part of the public app SDK.
files = {p.name: p.read_bytes() for p in sdk.glob('lumen_*.h') if p.name!='lumen_shell_session.h'}
files.update({
    'VERSION': version+'\n',
    'build-app.py': (root/'tools/build-app.py').read_bytes(),
    'main.c': example,
    'package.json': json.dumps(dict(format='lumen-app-2',api=2,entry='app',
        surfaces=['foreground'],id='example.counter',name='Counter',version='1.0.0',sources=['main.c']),indent=2)+'\n',
    'LICENSE': (root/'LICENSE').read_bytes(),
    'FSRS-LICENSE.txt': (root/'lumen/assets/licenses/FSRS-LICENSE.txt').read_bytes(),
    'README.md': f'# LUMEN {version} App SDK (Protocol 2)\n\n'
        'Install Zig 0.14.1 (or set ZIG). Run `python3 build-app.py package.json`. '
        'On LUMEN, enable Settings → Web Interface, pair, and upload the .lumen-app in Apps. '
        'This does not compile or replace LUMEN.\n\n'+(root/'docs/app-packages.md').read_text(),
})
with NamedTemporaryFile(dir=out.parent,prefix='.sdk-',suffix='.zip',delete=False) as temp:
    temporary=Path(temp.name)
try:
    with zipfile.ZipFile(temporary,'w',zipfile.ZIP_DEFLATED,compresslevel=6) as z:
        for name,value in sorted(files.items()):
            info=zipfile.ZipInfo('LUMEN-SDK-2/'+name,date_time=(1980,1,1,0,0,0))
            info.external_attr=0o100644<<16
            z.writestr(info,value,compress_type=zipfile.ZIP_DEFLATED,compresslevel=6)
    if not out.exists() or out.read_bytes()!=temporary.read_bytes():
        temporary.chmod(0o644)
        temporary.replace(out)
finally:
    temporary.unlink(missing_ok=True)
print(out)
