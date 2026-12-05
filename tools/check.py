#!/usr/bin/env python3
"""Run the focused current checks, or add --http for a local transfer test."""
import argparse,os,subprocess,sys,shutil,tempfile,zipfile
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
def check_book_details():
    binary=compile_test('book-details','tools/tests/test_book_details.c')
    with tempfile.TemporaryDirectory(dir=OUT) as directory:
        names=[]
        for file,metadata in (
            ('sample.epub','<dc:description>&lt;p&gt;Eine Reise über das Meer.&lt;/p&gt;'
                '<p>Bücher &amp; Karten.</p></dc:description><dc:language>de-DE</dc:language>'
                '<dc:publisher>Testverlag</dc:publisher><dc:date>2025-02-25</dc:date>'
                '<dc:subject>Reise</dc:subject><dc:subject>Fiktion</dc:subject>'),
            ('empty.epub','<dc:title>Only a title</dc:title>'),
            ('long.epub','<dc:description>'+('x'*131100)+'</dc:description>')):
            path=Path(directory)/file
            names.append(str(path))
            with zipfile.ZipFile(path,'w',zipfile.ZIP_DEFLATED) as z:
                z.writestr('META-INF/container.xml','<container xmlns="urn:oasis:names:tc:opendocument:xmlns:container">'
                           '<rootfiles><rootfile full-path="Book/package.opf"/></rootfiles></container>')
                z.writestr('Book/package.opf','<package xmlns="http://www.idpf.org/2007/opf">'
                           '<metadata xmlns:dc="http://purl.org/dc/elements/1.1/">'+metadata+'</metadata></package>')
        # A minimal, normal one-page PDF with an Info subject.
        pdf=bytearray(b'%PDF-1.4\n')
        offsets=[0]
        for i,obj in enumerate((b'<< /Type /Catalog /Pages 2 0 R >>',
                b'<< /Type /Pages /Kids [3 0 R] /Count 1 >>',
                b'<< /Type /Page /Parent 2 0 R /MediaBox [0 0 100 100] >>',
                b'<< /Subject (An embedded PDF subject) >>'),1):
            offsets.append(len(pdf))
            pdf+=f'{i} 0 obj\n'.encode()+obj+b'\nendobj\n'
        start=len(pdf)
        pdf+=b'xref\n0 5\n0000000000 65535 f \n'
        for off in offsets[1:]:pdf+=f'{off:010d} 00000 n \n'.encode()
        pdf+=f'trailer\n<< /Size 5 /Root 1 0 R /Info 4 0 R >>\nstartxref\n{start}\n%%EOF\n'.encode()
        path=Path(directory)/'subject.pdf'
        path.write_bytes(pdf)
        subprocess.run([str(binary),*names,str(path)],check=True)
def check_reader_spacing():
    binary=compile_test('reader-spacing','tools/tests/test_reader_spacing.c')
    with tempfile.TemporaryDirectory(dir=OUT) as directory:
        names=[]
        for styled in (False,True):
            path=Path(directory)/('styled.epub' if styled else 'plain.epub')
            names.append(str(path))
            with zipfile.ZipFile(path,'w') as z:
                z.writestr('mimetype','application/epub+zip')
                z.writestr('META-INF/container.xml','<container xmlns="urn:oasis:names:tc:opendocument:xmlns:container">'
                           '<rootfiles><rootfile full-path="package.opf" /></rootfiles></container>')
                z.writestr('package.opf','<package version="3.0" xmlns="http://www.idpf.org/2007/opf">'
                    '<metadata xmlns:dc="http://purl.org/dc/elements/1.1/"><dc:title>Paragraph test</dc:title></metadata>'
                    '<manifest><item id="text" href="text.xhtml" media-type="application/xhtml+xml" />'
                    '<item id="style" href="style.css" media-type="text/css" /></manifest>'
                    '<spine><itemref idref="text" /></spine></package>')
                z.writestr('text.xhtml','<html xmlns="http://www.w3.org/1999/xhtml"><head>'
                    '<link rel="stylesheet" type="text/css" href="style.css" /></head>'
                    '<body><p>First line of text.</p><p>Second line of text.</p></body></html>')
                z.writestr('style.css','p { margin: 0; text-indent: 1em; }' if styled else '')
        long=Path(directory)/'footer-layout.html'
        long.write_text('<!doctype html><meta charset="utf-8"><body>'+
                        ''.join(f'<p>Marker {i:03d} is a short reading line.</p>' for i in range(160))+
                        '</body>',encoding='utf-8')
        subprocess.run([str(binary),*names,str(long)],check=True)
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
    check_book_details()
    check_reader_spacing()
    tap_zones=compile_test('reader-tap-zones','tools/tests/test_reader_tap_zones.c',True)
    with tempfile.TemporaryDirectory(dir=OUT) as directory:
        packages=Path(directory)/'app-packages'
        packages.mkdir()
        for key in ('lumen.home','lumen.reader','lumen.status-bar'):
            filename=key+'.lumen-app'
            (packages/filename).symlink_to(ROOT/'build/apps/host'/key/filename)
        subprocess.run([str(tap_zones),directory],check=True)
    status_weather=compile_test('status-weather','tools/tests/test_status_weather.c',True)
    with tempfile.TemporaryDirectory(dir=OUT) as directory:
        profile=Path(directory)
        packages=profile/'app-packages'
        packages.mkdir()
        for key in ('lumen.home','lumen.settings','lumen.status-bar','lumen.weather'):
            filename=key+'.lumen-app'
            (packages/filename).symlink_to(ROOT/'build/apps/host'/key/filename)
        curl=profile/'curl'
        curl.write_text("""#!/bin/sh
for url do :; done
printf '%s\n' "$url" >> "$LUMEN_TEST_WEATHER_TRACE"
case "$url" in
  *geocoding-api.open-meteo.com*) printf '%s' '{"results":[{"name":"Prague","latitude":50.1,"longitude":14.4}]}';;
  *) printf '%s' '{"current":{"temperature_2m":-4,"weather_code":71,"is_day":0},"daily":{"time":["2026-12-05"],"weather_code":[71]}}';;
esac
""")
        curl.chmod(0o755)
        subprocess.run([str(status_weather),directory],check=True,
                       env=dict(os.environ,PATH=directory+os.pathsep+os.environ['PATH'],
                                LUMEN_TEST_WEATHER_TRACE=str(profile/'requests')))
    subprocess.run([sys.executable,'lumen/apps/weather/test_current.py'],check=True)
    binary=compile_test('virtual-hardware','tools/tests/test_virtual_hardware.c');subprocess.run([str(binary)],check=True)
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
    history=OUT/'battery-history'
    subprocess.run(['clang','-O1','-g','-fsanitize=address,undefined','tools/tests/test_battery_history.c','-o',str(history)],check=True)
    subprocess.run([str(history)],check=True)
    binary=compile_test('release-client','tools/tests/test_release_update.c');subprocess.run([str(binary)],check=True)
    subprocess.run([sys.executable,'tools/tests/test_packages.py'],check=True)
    subprocess.run([sys.executable,'tools/tests/test_adventures.py'],check=True)
    subprocess.run([sys.executable,'lumen/apps/maps/test_maps.py'],check=True)
    if not native_only: subprocess.run([sys.executable,'tools/tests/test_installation.py'],check=True)
    if http:
        binary=compile_test('http','tools/tests/http_server.c',release_bridge=sys.platform.startswith('linux'));subprocess.run([sys.executable,'tools/tests/test_http.py',str(binary)],check=True)
        subprocess.run([sys.executable,'tools/tests/test_web_apps.py'],check=True)
if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--http',action='store_true');p.add_argument('--native-only',action='store_true');a=p.parse_args();run(a.http,a.native_only)
