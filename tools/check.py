#!/usr/bin/env python3
"""Run the focused current checks, or add --http for a local transfer test."""
import argparse,os,subprocess,sys,shutil,tempfile
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parent))
import build
ROOT=build.ROOT
OUT=ROOT/'build/tests'
def compile_test(name,source,ui=False,release_bridge=False):
    mupdf,_,libs=build.dependencies('host');obj=OUT/(name+'.o');binary=OUT/name
    subprocess.run(['clang','-DLUMEN_HOST','-g','-fsanitize=address,undefined','-I'+str(mupdf/'include'),'-I'+str(ROOT/'build/generated'),'-c',str(ROOT/source),'-o',str(obj)],check=True)
    objects=[build.object_path('host',s) for s in build.sources() if s not in ('system/main.c','system/ui/ui.c')]
    if release_bridge:
        bridge=OUT/'connect-release-bridge.o'
        subprocess.run(['clang','-DLUMEN_HOST','-DLUMEN_TEST_RELEASE_BRIDGE','-g','-fsanitize=address,undefined',
                        '-I'+str(mupdf/'include'),'-I'+str(ROOT/'build/generated'),
                        '-c',str(ROOT/'lumen/system/connect.c'),'-o',str(bridge)],check=True)
        objects=[p for p in objects if p.name!='connect.o']+[bridge]
    subprocess.run(['clang++','-fsanitize=address,undefined',str(obj)]+[str(p) for p in objects+libs]+['-lm','-lpthread','-o',str(binary)],check=True)
    return binary
def run(http=False,native_only=False):
    os.chdir(ROOT);OUT.mkdir(parents=True,exist_ok=True)
    version=(ROOT/'VERSION').read_text().strip()
    identity=subprocess.check_output([str(ROOT/'build/host/lumen-host'),'--version'],text=True)
    if not identity.startswith(f'LUMEN {version} / MuPDF '):
        raise SystemExit(f'Stale host binary: expected LUMEN {version}, got {identity.strip()}')
    subprocess.run([sys.executable,'tools/check-architecture.py','--reading','--complete','--sdk'],check=True)
    shutil.rmtree(OUT/'test-data',ignore_errors=True)
    shutil.rmtree(OUT/'apps',ignore_errors=True)
    shutil.rmtree(OUT/'appdata',ignore_errors=True)
    binary=compile_test('integration','tools/tests/test_integration.c',True);subprocess.run([str(binary)],check=True)
    binary=compile_test('fresh-settings','tools/tests/test_fresh_settings.c');subprocess.run([str(binary)],check=True)
    sdk=OUT/'sdk'
    subprocess.run(['clang','-O1','-g','-fsanitize=address,undefined','tools/tests/test_sdk.c','-o',str(sdk)],check=True)
    with tempfile.TemporaryDirectory(dir=OUT) as data:
        subprocess.run([str(sdk),data],check=True)
    refresh=OUT/'refresh'
    subprocess.run(['clang','-O1','-fsanitize=address,undefined','tools/tests/test_refresh.c','-o',str(refresh)],check=True)
    subprocess.run([str(refresh)],check=True)
    signal=OUT/'signal';subprocess.run(['clang','-O1','-g','-fsanitize=address,undefined','tools/tests/test_signal.c','lumen/apps/sliding_puzzle/engine.c','-lm','-o',str(signal)],check=True);subprocess.run([str(signal)],check=True)
    power=OUT/'power-button'
    subprocess.run(['clang','-O1','-g','-fsanitize=address,undefined','tools/tests/test_power_button.c','-o',str(power)],check=True)
    subprocess.run([str(power)],check=True)
    device_poll=OUT/'device-poll'
    subprocess.run(['clang','-O1','-g','-fsanitize=address,undefined','tools/tests/test_device_poll.c','-o',str(device_poll)],check=True)
    subprocess.run([str(device_poll)],check=True)
    if sys.platform.startswith('linux'):
        power_refresh=OUT/'power-refresh'
        subprocess.run(['clang','-O1','-ffunction-sections','-fdata-sections','-Wl,--gc-sections',
                        'tools/tests/test_power_refresh.c','-o',str(power_refresh)],check=True)
        subprocess.run([str(power_refresh)],check=True)
        usb=OUT/'usb-event'
        subprocess.run(['clang','-O1','-ffunction-sections','-fdata-sections','-Wl,--gc-sections',
                        'tools/tests/test_usb_event.c','-o',str(usb)],check=True)
        subprocess.run([str(usb)],check=True)
    battery=OUT/'battery-warning'
    subprocess.run(['clang','-O1','-g','-fsanitize=address,undefined','tools/tests/test_battery_warning.c','-o',str(battery)],check=True)
    subprocess.run([str(battery)],check=True)
    binary=compile_test('release-client','tools/tests/test_release_update.c');subprocess.run([str(binary)],check=True)
    subprocess.run([sys.executable,'tools/tests/test_packages.py'],check=True)
    if not native_only: subprocess.run([sys.executable,'tools/tests/test_installation.py'],check=True)
    if http:
        binary=compile_test('http','tools/tests/http_server.c',release_bridge=sys.platform.startswith('linux'));subprocess.run([sys.executable,'tools/tests/test_http.py',str(binary)],check=True)
        subprocess.run([sys.executable,'tools/tests/test_web_apps.py'],check=True)
if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--http',action='store_true');p.add_argument('--native-only',action='store_true');a=p.parse_args();run(a.http,a.native_only)
