"""Exercise Browser and Home Assistant against a loopback HTTP server."""
from datetime import datetime
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from tempfile import TemporaryDirectory
from threading import Thread
from urllib.parse import parse_qs, urlsplit
import json
import os
import queue
import struct
import subprocess
import time
import zlib

ROOT = Path(__file__).resolve().parents[2]
requests = queue.Queue()
toggles = queue.Queue()


def png_chunk(tag, data):
    return struct.pack(">I",len(data))+tag+data+struct.pack(">I",zlib.crc32(tag+data))


def fixture_image():
    header=struct.pack(">IIBBBBB",2,2,8,0,0,0,0)
    return (b"\x89PNG\r\n\x1a\n"+png_chunk(b'IHDR',header)+
            png_chunk(b'IDAT',zlib.compress(b'\x00\xe0\x10'*2))+png_chunk(b'IEND',b''))


class Fixture(BaseHTTPRequestHandler):
    def log_message(self, *_):
        pass

    def do_POST(self):
        if self.path=='/preferences':
            request=self.rfile.read(int(self.headers['Content-Length'])).decode()
            assert parse_qs(request)=={'state':['ready']},request
            assert self.headers.get('Origin')==f'http://127.0.0.1:{self.server.server_port}'
            assert 'stage=ZG9uZQ==' in self.headers.get('Cookie','')
            self.send_response(303)
            self.send_header('Location','/finished')
            self.end_headers()
            return
        assert self.path=='/api/services/switch/toggle'
        assert self.headers.get('Authorization')=='Bearer fixture-token'
        body=self.rfile.read(int(self.headers['Content-Length']))
        toggles.put(json.loads(body))
        self.send_response(200)
        self.end_headers()
        self.wfile.write(b'[]')

    def do_GET(self):
        request = urlsplit(self.path)
        if request.path == '/go':
            self.send_response(302)
            self.send_header('Location', '/article/start')
            self.end_headers()
            return
        pages = {
            '/article/start': ('text/html', b'''<!doctype html><html><head>
                <title>Module pending</title><link rel="stylesheet" href="base.css">
                <style>.story {font-style:italic}
                .cards {display:block} @media screen and (max-width: 600px) {
                .cards {display:flex;gap:10px} .cards section {width:45%;min-height:32px}
                .cards section:first-child {background:#aaa} .cards section:last-child {background:#bbb}
                .story {background-color:#ddd;width:80vw}}
                @media (min-width: 900px) {.story {color:#008}}</style></head>
                <body><p id="headline" class="story" style="padding:7px">Reading on Kindle</p>
                <img src="picture.png" alt="Photo"><a href="next">Next page</a>
                <div class="cards"><section>Left column</section><section>Right column</section></div>
                <button id="count">Count</button><div id="result"></div><p id="async"></p>
                <form action="/catalog"><input name="q" placeholder="Search fixture">
                <input name="src" value="book" type="hidden"><input name="extra" placeholder="Optional"><button>Go</button></form>
                <script src="fixture.js"></script>
                <script type="module">import {caption} from './lib.js';
                document.title=caption; document.body.classList.add(location.pathname.split('/')[1]);</script>
                <script>let count=0; document.querySelector('#headline').textContent='JavaScript ran';
                document.getElementById('count').addEventListener('click',()=>{
                    document.querySelector('#result').innerHTML='<strong>Count '+(++count)+'</strong>';
                });</script><script>while(true){}</script></body></html>'''),
            '/article/picture.png': ('image/png', fixture_image()),
            '/article/fixture.js': ('application/javascript', b'''
                document.addEventListener('DOMContentLoaded',()=>setTimeout(async()=>{
                    const response=await fetch('message.json');
                    document.querySelector('body #async').textContent=(await response.json()).message;
                },0));'''),
            '/article/lib.js': ('application/javascript', b'export const caption="Browser fixture";'),
            '/article/message.json': ('application/json', b'{"message":"Async update"}'),
            '/article/base.css': ('text/css', b'.story { color:#555; margin:20px; }'),
            '/article/next': ('text/html', b'<title>Next fixture</title><p>A second page.</p>'),
            '/catalog': ('text/html', b'''<title>Following form</title><script>
                document.cookie="stage="+btoa("done")+"; Path=/";
                if(sessionStorage.getItem("seen")===null)sessionStorage.setItem("seen","1");
                if(document.cookie.includes("stage=")&&sessionStorage.getItem("seen")==="1")
                    location.replace("/receipt");
                </script><noscript><meta http-equiv="refresh" content="0;url=/wrong"></noscript>'''),
            '/receipt': ('text/html', b'<title>Search results</title><p>Found a book.</p>'
                         b'<form action="/preferences" method="post"><input type="hidden" name="state" '
                         b'value="ready"><button>Continue</button></form>'),
            '/compat': ('text/html', b'''<!doctype html><title>Compatibility fixture</title>
                <style>@supports (height: 80dvh){.pad{max-height:80dvh;width:40svw}}
                .pad::after{content:"10dvh"}</style>
                <div class="pad" style="min-height:1dvh"><ul><li class="early">Start</li></ul></div>
                <a href="/finished" aria-label="Accessible icon link"><svg></svg></a>
                <noscript><p>Readable fallback content</p></noscript>
                <script>
                const item=document.querySelectorAll('li').item(0);
                if(item && !document.querySelectorAll('li').item(99) && document.body.contains(item)
                    && item.classList.replace('early','ready') && item.classList.length===1) {
                    let called=0;
                    item.addEventListener('change',()=>called++,{once:true});
                    item.dispatchEvent(new InputEvent('change',{data:'X'}));
                    item.dispatchEvent(new InputEvent('change',{data:'Y'}));
                    if(called===1 && item.classList.item(0)==='ready')item.textContent='Updated DOM APIs';
                }
                </script>'''),
            '/css-hidden': ('text/html', b'<title>Readable recovery</title><style>body{display:none}</style>'
                         b'<body><main><h1>Recovered fixture</h1><a href="/limited">Open link</a></main></body>'),
            '/xhr': ('text/html', b'''<title>Request pending</title><p id="note">Original</p><script>
                const uri=new URL('/xhr-data',location.href);uri.searchParams.set('q','ink & paper');
                const xhr=new XMLHttpRequest();xhr.open('GET',uri);xhr.onload=()=>{
                    if(xhr.status===200){document.title='XHR ready';document.querySelector('#note').textContent=xhr.responseText;}
                };xhr.send();</script>'''),
            '/xhr-data': ('text/plain', b'Fetched fixture'),
            '/modern': ('text/html', b'''<!doctype html><html><head><title>Loading modern fixture</title>
                <base href="/platform/"><script defer src="deferred.js"></script>
                <style>@layer base {details{display:block}}
                @supports (display:flex){.layout{display:flex}}
                @supports (display:grid){.unsupported{display:none}}</style></head>
                <body><details><summary>Open details</summary><p>Details are open</p></details>
                <picture><source type="image/png" media="(max-width: 40em)" srcset="small.png 1x">
                <img src="fallback.png" alt="Responsive fixture"></picture>
                <p id="phase" class="layout"></p><p id="timing"></p>
                <script>
                const notes=[];
                const timer=setTimeout(()=>notes.push('canceled'),10);clearTimeout(timer);
                let ticks=0;const repeating=setInterval(()=>{if(++ticks===2)clearInterval(repeating);},12);
                document.addEventListener('DOMContentLoaded',()=>{
                    queueMicrotask(()=>notes.push('microtask'));
                    requestAnimationFrame(t=>{if(t>0)notes.push('frame');});
                    const start=performance.now();
                    setTimeout(()=>{
                        const timersRan=performance.now()-start>=1100&&ticks===2&&notes.join(',')==='microtask,frame';
                        const platform=CSS.supports('display','flex')&&!CSS.supports('display','grid')&&
                            matchMedia('(max-width: 40em)').matches&&!matchMedia('(min-width: 900px)').matches&&
                            new TextEncoder().encode('caf'+String.fromCharCode(233)).length===5;
                        if(timersRan&&platform&&document.querySelector('#phase').textContent==='deferred interactive') {
                            document.title='Modern fixture ready';
                            document.querySelector('#timing').textContent='Timers, CSS detection and microtasks ready';
                        }
                    },1150);
                });
                </script></body></html>'''),
            '/platform/deferred.js': ('application/javascript', b"document.querySelector('#phase').textContent='deferred '+document.readyState;"),
            '/platform/small.png': ('image/png', fixture_image()),
            '/controls': ('text/html', b'''<title>Control fixture</title>
                <style>@supports (display:flex) and (color: black){.working{display:flex}}</style>
                <form action="/chosen"><label for="kind">Kind</label>
                <select id="kind" name="kind"><option value="a">First</option>
                <optgroup label="Other"><option disabled>Unavailable</option><option value="b">Second</option></optgroup></select>
                <button type="submit">Go</button></form><p class="working"></p><img src="/art.svg">
                <script>
                localStorage.setItem('fixture','persisted');
                const kind=document.querySelector('label + select:not([disabled])');
                kind.onchange=()=>{document.title='Changed to '+kind.value;
                    sessionStorage.setItem('choice',kind.value);};
                </script>'''),
            '/art.svg': ('image/svg+xml', b'<svg xmlns="http://www.w3.org/2000/svg" width="64" height="64">'
                          b'<rect width="64" height="64" fill="#606060"/></svg>'),
            '/chosen': ('text/html', b'''<title>Form submitted</title><script>
                if(localStorage.getItem('fixture')==='persisted'&&sessionStorage.getItem('choice')==='b')
                    document.title='Stored selection received';
                </script>'''),
            '/finished': ('text/html', b'<title>Submission complete</title>'),
            '/api/states': ('application/json', json.dumps([
                dict(entity_id='sensor.room', state='23', attributes=dict(unit_of_measurement='C')),
                dict(entity_id='sensor.mode', state='idle', attributes={}),
                dict(entity_id='switch.office', state='off', attributes={}),
            ]).encode())
        }
        if request.path=='/limited':
            self.send_error(429)
            return
        if request.path=='/xhr-data':
            assert parse_qs(request.query)=={'q':['ink & paper']}
        if request.path=='/chosen':
            assert parse_qs(request.query)=={'kind':['b']}
        if request.path=='/catalog':
            assert parse_qs(request.query)=={'q':['ink & paper'],'src':['book']}
        if request.path=='/receipt':
            assert 'stage=ZG9uZQ==' in self.headers.get('Cookie','')
        if request.path.startswith('/api/history/period/'):
            if self.headers.get('Authorization') != 'Bearer fixture-token':
                self.send_error(401)
                return
            params = parse_qs(request.query, keep_blank_values=True)
            requests.put((request.path, params))
            now = time.time()
            if params['filter_entity_id']==['sensor.mode']:
                if 'minimal_response' in params:
                    self.send_error(400)
                    return
                response=[[dict(entity_id='sensor.mode',state='heating',last_updated=now-1200),
                           dict(state='idle',last_changed=now-60)]]
            else:
                response=[[dict(s='20',lu=(now-1200)*1000),dict(s='23',lu=now-60)]]
            page = ('application/json', json.dumps(response).encode())
        else:
            page = pages.get(request.path)
        if page is None:
            self.send_error(404)
            return
        self.send_response(200)
        self.send_header('Content-Type', page[0])
        self.send_header('Content-Length', str(len(page[1])))
        self.end_headers()
        try:
            self.wfile.write(page[1])
        except (BrokenPipeError, ConnectionResetError):
            pass


class App:
    def __init__(self, key, folder, extra_env=None):
        self.frames = queue.Queue()
        self.process = subprocess.Popen(
            [str(ROOT/'build/apps/host'/key/'app')], stdin=subprocess.PIPE,
            stdout=subprocess.PIPE, text=True,
            env=dict({**os.environ, **(extra_env or {})}, LUMEN_APP_DATA=str(folder),
                     LUMEN_DOCUMENT_TOOL=str(ROOT/'build/host/lumen-host'),
                     LUMEN_APP_ASSETS=str(ROOT/'lumen/apps/browser')))
        Thread(target=self.read, daemon=True).start()
        self.send('open', language=1)

    def read(self):
        for line in self.process.stdout:
            self.frames.put(json.loads(line))

    def send(self, event, **params):
        self.process.stdin.write(json.dumps(dict(event=event, **params))+'\n')
        self.process.stdin.flush()

    def click(self, target):
        self.send('component', id=target, gesture='clicked')

    def wait(self, predicate):
        return self.wait_event(lambda frame: predicate(frame.get('ui',[]))).get('ui',[])

    def wait_event(self, predicate):
        until = time.monotonic()+8
        while time.monotonic()<until:
            self.send('tick')
            try:
                frame = self.frames.get(timeout=.03)
                if predicate(frame):
                    return frame
            except queue.Empty:
                pass
            time.sleep(.025)
        raise AssertionError('The expected app frame did not arrive')

    def close(self):
        self.process.stdin.close()
        try:
            assert self.process.wait(timeout=3)==0
        finally:
            if self.process.poll() is None:
                self.process.kill()
                self.process.wait()


def label(commands, text):
    return any(c.get('text')==text for c in commands)


with ThreadingHTTPServer(('127.0.0.1',0),Fixture) as server, TemporaryDirectory() as tmp:
    Thread(target=server.serve_forever, daemon=True).start()
    origin=f'http://127.0.0.1:{server.server_port}'
    base=Path(tmp)
    browser=base/'browser'
    browser.mkdir()
    app=App('lumen.browser',browser)
    try:
        home=app.wait(lambda ui: label(ui,'Standard Ebooks'))
        assert label(home,'Google Search') and any(c.get('id')=='home' for c in home)
        assert label(home,'Enter address or search') and label(home,'Web search uses Marginalia')
        assert any(c.get('id')=='search-web' for c in home)
        app.click('home-3')
        assert app.wait_event(lambda f:f.get('request')=='input')['action']==6
        app.click('search-web')
        assert app.wait_event(lambda f:f.get('request')=='input')['action']==4
        app.click('home-0')
        assert app.wait_event(lambda f:f.get('request')=='input')['action']==5
        app.send('text',action=1,text=origin+'/go')
        commands=app.wait(lambda ui: label(ui,'Browser fixture'))
        assert any(c.get('id')=='link:0' for c in commands), commands
        clean=(browser/'browser-0.html').read_text()
        assert 'base.css' in clean and 'font-style:italic' in clean
        assert 'padding:7px' in clean and 'while(true)' not in clean
        assert 'Async update' in clean
        assert 'JavaScript ran' in clean and 'Reading on Kindle' not in clean
        assert 'width:80vw' in clean and 'display:flex' in clean and 'class="article"' in clean
        assert 'lumen-control:' in clean and '<input class="lumen-field"' in clean
        assert f'src="{origin}/article/picture.png"' in clean
        assert f'href="{origin}/article/next"' in clean
        pixels=(browser/'browser-raster-0').read_bytes()
        assert len(pixels)==584*686 and min(pixels)<128 and max(pixels)==255
        assert any(170 in pixels[y*584:(y+1)*584] and 187 in pixels[y*584:(y+1)*584] for y in range(686))
        app.click('link:1')
        app.wait(lambda ui: any(c.get('text')=='browser-raster-1' for c in ui))
        assert '<strong>Count 1</strong>' in (browser/'browser-1.html').read_text()
        app.click('link:1')
        app.wait(lambda ui: any(c.get('text')=='browser-raster-0' for c in ui))
        assert '<strong>Count 2</strong>' in (browser/'browser-0.html').read_text()
        app.click('link:0')
        app.wait(lambda ui: label(ui,'Next fixture'))
        app.click('previous')
        app.wait(lambda ui: label(ui,'Browser fixture'))
        app.click('link:2')
        app.send('text',action=2,text='ink & paper')
        app.wait(lambda ui: any(c.get('text')=='browser-raster-1' and c.get('type')=='bitmap' for c in ui))
        assert 'ink &amp; paper' in (browser/'browser-1.html').read_text()
        app.click('link:4')
        app.wait(lambda ui: label(ui,'Search results'))
        app.click('link:0')
        app.wait(lambda ui: label(ui,'Submission complete'))
        app.send('text',action=1,text=origin+'/xhr')
        app.wait(lambda ui: label(ui,'XHR ready'))
        assert any('Fetched fixture' in f.read_text() for f in browser.glob('browser-[01].html'))
        app.send('text',action=1,text=origin+'/css-hidden')
        frame=app.wait(lambda ui: label(ui,'Readable recovery'))
        raster=next(c['text'] for c in frame if c.get('type')=='bitmap')
        assert min((browser/raster).read_bytes())<128
        app.click('link:0')
        frame=app.wait(lambda ui: label(ui,'Too many requests · HTTP 429'))
        assert label(frame,'Readable recovery') and label(frame,raster)
        app.send('text',action=1,text=origin+'/modern')
        frame=app.wait(lambda ui: label(ui,'Modern fixture ready'))
        page=next(f for f in browser.glob('browser-[01].html') if 'Timers, CSS detection' in f.read_text())
        modern=page.read_text()
        assert f'src="{origin}/platform/small.png"' in modern
        assert '.layout{display:flex}' in modern and '.unsupported{display:none}' not in modern
        assert 'Details are open' not in modern
        raster=next(c['text'] for c in frame if c.get('type')=='bitmap')
        app.click('link:0')
        app.wait(lambda ui: label(ui,'Modern fixture ready') and not label(ui,raster))
        assert any('Details are open' in f.read_text() for f in browser.glob('browser-[01].html'))
        app.send('text',action=1,text=origin+'/controls')
        frame=app.wait(lambda ui: label(ui,'Control fixture'))
        pixels=(browser/next(c['text'] for c in frame if c.get('type')=='bitmap')).read_bytes()
        assert pixels.count(96)>2000, 'SVG rectangle was not painted'
        assert any('.working{display:flex}' in f.read_text() for f in browser.glob('browser-[01].html'))
        app.click('link:0')
        app.send('select',action=3,value=1)
        app.wait(lambda ui: label(ui,'Changed to b'))
        app.click('link:1')
        app.wait(lambda ui: label(ui,'Stored selection received'))
        app.send('text',action=1,text=origin+'/compat')
        frame=app.wait(lambda ui: label(ui,'Compatibility fixture') and any(c.get('id')=='reader-mode' for c in ui))
        compat=next(f.read_text() for f in browser.glob('browser-[01].html') if 'Updated DOM APIs' in f.read_text())
        assert 'max-height:80vh;width:40vw' in compat and 'min-height:1vh' in compat
        assert 'content:"10dvh"' in compat and 'Accessible icon link' in compat
        assert 'Readable fallback content' not in compat
        prior=next(c['text'] for c in frame if c.get('type')=='bitmap')
        app.click('reader-mode')
        app.wait(lambda ui: label(ui,'Compatibility fixture') and any(
            c.get('type')=='bitmap' and c.get('text')!=prior for c in ui))
        assert any('Readable fallback content' in f.read_text() for f in browser.glob('browser-readable-*.html'))
        app.click('home')
        frame=app.wait(lambda ui: label(ui,'Wikipedia'))
        assert not any(c.get('type')=='bitmap' for c in frame)
    finally:
        app.close()
    print('PASS standalone Browser renders HTML and CSS, runs JavaScript and responsive layout, follows redirects and keeps navigation history.')

    assistant=base/'home-assistant'
    assistant.mkdir()
    (assistant/'connection.json').write_text(json.dumps(dict(url=origin,token='fixture-token')))
    (assistant/'ha-favorites.txt').write_text('sensor.room\nsensor.mode\nswitch.office\n')
    app=App('lumen.home-assistant',assistant)
    try:
        app.wait(lambda ui: any(c.get('id')=='device:0' for c in ui))
        app.click('device:0')
        app.wait(lambda ui: any(
            c.get('type')=='line' and c.get('weight')==2 and
            c.get('y')!=c.get('y2') and c.get('x2',0)>c.get('x',0)
            for c in ui))
        app.send('component',id='span',gesture='changed',changed=1,text='0')
        end=time.monotonic()+4
        spans=set()
        while 1 not in spans and time.monotonic()<end:
            path,params=requests.get(timeout=2)
            if params['filter_entity_id']!=['sensor.room'] or params.get('significant_changes_only')!=['0']:
                continue
            start=path.rsplit('/',1)[1]
            fmt='%Y-%m-%dT%H:%M:%SZ'
            duration=datetime.strptime(params['end_time'][0],fmt)-datetime.strptime(start,fmt)
            spans.add(duration.total_seconds()/3600)
        assert {1,24}<=spans
        app.send('back')
        app.wait(lambda ui: any(c.get('id')=='power:2' for c in ui))
        app.click('device:1')
        app.wait(lambda ui: label(ui,'heating'))
        app.send('back')
        app.wait(lambda ui: any(c.get('id')=='power:2' for c in ui))
        app.click('device:2')
        app.wait(lambda ui: any(c.get('id')=='span' for c in ui))
        while True:
            _,params=requests.get(timeout=3)
            if params['filter_entity_id']==['switch.office']:
                break
        app.send('back')
        commands=app.wait(lambda ui: any(c.get('id')=='power:2' for c in ui))
        assert any(c.get('id')=='power:2' and c.get('nested') for c in commands)
        app.send('component',id='power:2',gesture='changed',changed=1,text='1')
        assert toggles.get(timeout=3)=={'entity_id':'switch.office'}
    finally:
        app.close()
    print('PASS Home Assistant draws fullscreen compact numeric history and fetches the selected time range.')

# Exercise the exact public URL selection independently of transient network/provider state.
with TemporaryDirectory() as tmp:
    folder=Path(tmp)
    curl=folder/'curl'
    curl.write_text('''#!/bin/sh
for url; do :; done
case "$url" in
  'https://www.google.com/search?q=ink%20%26%20paper')
    printf '%s' '<html><body><a href="/httpservice/retry/enablejs?x=y">Enable JS</a></body></html>' ;;
  'https://old-search.marginalia.nu/search?query=ink%20%26%20paper')
    printf '%s' '<html><body><section class="card search-result"><h2><a class="title" href="https://example.org/books">Ink &amp; paper</a></h2><p class="description">Read <strong>more</strong> here.</p></section><script>unexpectedScript()</script></body></html>' ;;
  *) exit 22 ;;
esac
printf '\nLUMEN-EFFECTIVE-URL:%s\t200\n' "$url"
''')
    curl.chmod(0o700)
    app=App('lumen.browser',folder,{'PATH':str(folder)+os.pathsep+os.environ['PATH']})
    try:
        app.send('text',action=5,text='ink & paper')
        app.wait(lambda ui: label(ui,'Search with Marginalia'))
        app.click('search-alternative')
        commands=app.wait(lambda ui: label(ui,'Marginalia Search'))
        assert any(c.get('id')=='link:0' for c in commands), commands
        html=(folder/'browser-0.html').read_text()
        assert 'Ink &amp; paper' in html and 'Read more here.' in html
        assert 'https://example.org/books' in html and 'unexpectedScript' not in html
    finally:
        app.close()
print('PASS Google search interstitial retries the exact query and renders simplified independent results.')

status=subprocess.run(
    [str(ROOT/'build/apps/host/lumen.status-bar/app')], text=True, capture_output=True, check=True,
    input='\n'.join(map(json.dumps, [
        dict(event='open', role='overlay', surface_api=2, language=1),
        dict(event='system_state',back=1,show_battery=1,show_percent=1,show_wifi=1,
             show_clock=1,show_date=1,battery=100,clock='12:45',date='19.11.',timer='12 min')
    ]))+'\n')
commands=json.loads(status.stdout)['ui']
timer=next(c for c in commands if c.get('text')=='12 min')
timer_hit=next(c for c in commands if c.get('intent')=='clock-timer')
icon=next(c for c in commands if c.get('type')=='symbol' and c.get('x')==timer_hit['x'])
title=next(c for c in commands if c.get('live'))
assert timer['center']==0 and timer['x']-(icon['x']+icon['w'])==4
assert title['x']+title['w']<=timer_hit['x']
print('PASS status timer text sits next to its icon and leaves room for the app title.')
