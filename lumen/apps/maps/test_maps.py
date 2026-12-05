#!/usr/bin/env python3
"""Drive the actual packaged app process; substitute deterministic HTTPS replies."""
import json
import os
from pathlib import Path
import queue
import struct
import subprocess
import tempfile
import threading
import time
import zlib

ROOT = Path(__file__).resolve().parents[3]
APP = ROOT / 'build/apps/host/lumen.maps/app'
CURL = r"""#!/usr/bin/env python3
import json, os, sys, time
from pathlib import Path
from urllib.parse import unquote
url = sys.argv[-1]
d = Path(os.environ["LUMEN_MAP_TEST_DIR"])
with (d/"requests").open("a") as out:
    print(url, file=out)
if "tile.openstreetmap.org/" in url:
    reason=d/"tile-error"
    if reason.exists():
        raise SystemExit(int(reason.read_text()))
    time.sleep(.13)
    print("", end="")
    sys.stdout.buffer.write((d/"tile.png").read_bytes())
elif "photon.komoot.io/" in url:
    end = "Munich" in unquote(url)
    lon, lat = (12.145,47.860) if end else (12.122,47.853)
    print(json.dumps({"features": [{"geometry":{"coordinates":[lon,lat]},
                        "properties":{"name":"Munich" if end else "Rosenheim","country":"Germany"}}]}))
elif "routing.openstreetmap.de/routed-" in url:
    assert "geometries=polyline6" in url and "generate_hints=false" in url
    # Model a curl build with neither compression nor useful metadata output.
    assert not set(sys.argv)&{"--compressed","--write-out","--fail","--insecure"}
    error=d/"route-error"
    if error.exists():
        raise SystemExit(int(error.read_text()))
    def polyline(coords):
        out=""
        last=[0,0]
        for c in coords:
            for i,value in enumerate(c):
                value=round(value*1_000_000)
                d=value-last[i]
                last[i]=value
                v=2*d if d>=0 else -2*d-1
                while v>=32:
                    out+=chr((v&31)+95)
                    v>>=5
                out+=chr(v+63)
        return out
    failed=(d/"route-no-path").exists()
    if failed:
        print(json.dumps({"code":"NoRoute","message":"No route found"}),end="")
    else:
        print(json.dumps({"code":"Ok","routes":[{"geometry":polyline([(47.853,12.122),
                         (47.860,12.143),(47.86,12.145)]),"distance":2023,"duration":480}]}),end="")
else:
    raise SystemExit(22)
"""


def make_png():
    def chunk(tag, b):
        return struct.pack('!I',len(b))+tag+b+struct.pack('!I',zlib.crc32(tag+b))
    data = b''.join(b'\0' + bytes([70 if (i+j)%61<2 else 240 for i in range(256)]) for j in range(256))
    return (b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',struct.pack('!IIBBBBB',256,256,8,0,0,0,0))
            +chunk(b'IDAT',zlib.compress(data))+chunk(b'IEND',b''))


class Maps:
    def __init__(self, base, surface=True):
        self.raster_dir = base/('surfaces' if surface else 'appdata')
        self.raster_dir.mkdir(exist_ok=True)
        env=dict(os.environ, PATH=f"{base}:{os.environ['PATH']}",
                 LUMEN_MAP_TEST_DIR=str(base), LUMEN_APP_DATA=str(base/'appdata'))
        if surface:
            env['LUMEN_APP_SURFACES']=str(self.raster_dir)
        else:
            env.pop('LUMEN_APP_SURFACES',None)
        self.messages = queue.Queue()
        self.process = subprocess.Popen([APP], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
            text=True, env=env)
        def reader():
            for line in self.process.stdout:
                self.messages.put(json.loads(line))
        threading.Thread(target=reader, daemon=True).start()
        self.send('open', language=1)

    def send(self, event, **params):
        self.process.stdin.write(json.dumps(dict(event=event, **params))+'\n')
        self.process.stdin.flush()

    def click(self, id):
        self.send('component', id=id, gesture='clicked')

    def wait(self, pred):
        until = time.monotonic()+9
        while time.monotonic()<until:
            self.send('tick')
            try:
                reply=self.messages.get(timeout=.01)
                if pred(reply):
                    return reply
            except queue.Empty:
                pass
            time.sleep(.017)
        raise AssertionError('Expected Maps frame did not arrive')

    def label(self, needle):
        return self.wait(lambda msg:any(needle in ui.get('text','') for ui in msg.get('ui',[])))

    def bitmap(self):
        return self.wait(lambda msg:any(ui.get('type')=='bitmap' for ui in msg.get('ui',[])))

    def close(self):
        self.process.stdin.close()
        try:
            assert self.process.wait(timeout=5)==0
        finally:
            if self.process.poll() is None:
                self.process.kill()
                self.process.wait()


with tempfile.TemporaryDirectory() as tmp:
    base=Path(tmp)
    (base/'appdata').mkdir()
    (base/'curl').write_text(CURL)
    (base/'curl').chmod(0o755)
    (base/'tile.png').write_bytes(make_png())
    app=Maps(base)
    try:
        # A bitmap must be visible while the viewport is still downloading.
        partial=app.wait(lambda m:m.get('tick',0)>0 and
                         any(c.get('type')=='bitmap' for c in m.get('ui',[])))
        assert any('Loading streets' in c.get('text','') for c in partial['ui'])
        raster=next(c for c in partial['ui'] if c['type']=='bitmap')
        assert partial['fullscreen']==0 and (raster['x'],raster['y'],raster['w'],raster['h'])==(0,56,600,744)
        assert not any(c.get('id') in ('download','downloads','saved','back-map') for c in partial['ui'])
        app.wait(lambda m:not m.get('tick',0) and
                 any(c.get('type')=='bitmap' for c in m.get('ui',[])))
        first_urls=(base/'requests').read_text().splitlines()
        assert len(first_urls)==len(set(first_urls)) and 2<len(first_urls)<=20
        assert first_urls[0].endswith('/6/34/22.png'), first_urls # tile containing the viewport center
        app.click('search')
        app.wait(lambda m:m.get('request')=='input' and m.get('action')==1)
        app.send('text', action=1, text='Rosenheim')
        app.label('Rosenheim, Germany')
        app.click('place:0')
        app.bitmap()
        app.click('route')
        app.label('Plan a route')
        app.click('pick-from')
        app.label('Tap the map to set the start')
        app.send('input',kind=7,x=305,y=335)
        app.send('input',kind=1,x=305,y=335)
        app.wait(lambda m:any(c.get('id')=='from' and ',' in c.get('text','') for c in m.get('ui',[])))
        app.click('from')
        app.wait(lambda m:m.get('request')=='input' and m.get('action')==2)
        app.send('text', action=2, text='Rosenheim')
        app.label('Rosenheim, Germany')
        app.click('place:0')
        app.click('to')
        app.wait(lambda m:m.get('request')=='input' and m.get('action')==3)
        app.send('text', action=3, text='Munich')
        app.label('Munich, Germany')
        app.click('place:0')
        app.click('swap')
        app.wait(lambda m:any(c.get('id')=='from' and c.get('text')=='Munich, Germany'
                              for c in m.get('ui',[])))
        app.click('mode')
        app.wait(lambda m:m.get('request')=='select' and m.get('action')==4)
        app.send('select', action=4, value=1)
        (base/'route-error').write_text('60')
        app.click('plan')
        app.label('Secure route connection failed.')
        (base/'route-error').write_text('6')
        time.sleep(1.05)
        app.click('plan')
        app.label('Could not find the route server.')
        (base/'route-error').unlink()
        (base/'route-no-path').touch()
        time.sleep(1.05)
        app.click('plan')
        app.label('No route for this travel mode.')
        (base/'route-no-path').unlink()
        time.sleep(1.05) # Respect the service's one-request-per-second limit.
        app.click('plan')
        app.wait(lambda m:any(c.get('text')=='2.0 km  ·  8 min  ·  Bike' for c in m.get('ui',[])))
        frame=app.bitmap()
        pixels=(app.raster_dir/next(c['text'] for c in frame['ui'] if c['type']=='bitmap')).read_bytes()
        assert min(pixels)==0 # Black route on a contrasted map
        app.click('info')
        app.label('Map services')
        app.click('fix-map')
        app.wait(lambda m:m.get('request')=='intent' and m.get('operation')=='open_url' and
                 m.get('text','').startswith('https://www.openstreetmap.org/'))
    finally:
        app.close()
    # Upgrade cleanup is confined to the former download directory, including
    # interrupted old writes. Normal display cache and symlink targets survive.
    area_dir=base/'appdata'/'areas-v1'
    area_dir.mkdir()
    (area_dir/'0.bin').write_bytes(b'old directory entry')
    (area_dir/'.lumen-123-45').write_bytes(b'interrupted write')
    cache_marker=base/'appdata'/'tiles-v1'/'untouched'
    cache_marker.write_text('display cache marker')
    (area_dir/'1.bin').symlink_to(cache_marker)
    app=Maps(base)
    try:
        assert app.messages.get(timeout=3)['fullscreen']==0
        assert not area_dir.exists() and cache_marker.read_text()=='display cache marker'
    finally:
        app.close()
with tempfile.TemporaryDirectory() as tmp:
    base=Path(tmp)
    # Model a userstore where the app cannot create scratch files at all.
    (base/'appdata').write_text('unavailable userstore')
    (base/'curl').write_text(CURL)
    (base/'curl').chmod(0o755)
    (base/'tile.png').write_bytes(make_png())
    (base/'tile-error').write_text('60')
    app=Maps(base)
    try:
        # The very first frame works before receiving any ticks or network data.
        initial=app.messages.get(timeout=3)
        overview=lambda m:any(c.get('type')=='asset' and c.get('text')=='assets/world-overview.pgm'
                              for c in m.get('ui',[]))
        assert overview(initial) and not (base/'requests').exists()
        failure=app.label('Secure connection failed. Check device date and time.')
        assert overview(failure)
        assert any(c.get('id')=='retry' for c in failure['ui'])
        assert len((base/'requests').read_text().splitlines())==1
        (base/'tile-error').unlink()
        app.click('retry')
        loaded=app.bitmap()
        cmd=next(c for c in loaded['ui'] if c.get('type')=='bitmap')
        assert cmd.get('transient')==1
        assert (app.raster_dir/cmd['text']).stat().st_size==600*744
        assert (base/'appdata').read_text()=='unavailable userstore'
    finally:
        app.close()

print('Maps fixtures: standard status bar, progressive tiles, map selection, old curl + route diagnostics, scoped migration, fallback and retry')
