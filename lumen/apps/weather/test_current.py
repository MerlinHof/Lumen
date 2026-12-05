#!/usr/bin/env python3
"""Exercise the packaged Weather service without ever opening the app UI."""
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import time

ROOT = Path(__file__).resolve().parents[3]
APP = Path(sys.argv[1]) if len(sys.argv)>1 else ROOT/'build/apps/host/lumen.weather/app'
FORECAST = dict(current=dict(temperature_2m=-3.6, weather_code=71, is_day=0),
                daily=dict(time=['2026-12-05'], weather_code=[71]))

with tempfile.TemporaryDirectory() as handle:
    d = Path(handle)
    data = d/'state'
    data.mkdir()
    city = data/'city.txt'
    city.write_text('Paris')
    old = d/'old'
    old.mkdir()
    (old/'weather-city.txt').write_text('Rosenheim')
    (old/'weather.json').write_text(json.dumps(FORECAST))
    trace = d/'requests'
    blocked = d/'offline'
    curl = d/'curl'
    curl.write_text(f"""#!/bin/sh
for url do :; done
printf '%s\n' "$url" >> '{trace}'
test ! -f '{blocked}' || exit 6
case "$url" in
  *geocoding-api.open-meteo.com*) printf '%s' '{{"results":[{{"name":"Paris","latitude":48.8,"longitude":2.3}}]}}';;
  *) printf '%s' '{json.dumps(FORECAST)}';;
esac
""")
    curl.chmod(0o755)
    env = dict(os.environ, PATH=f"{d}"+os.pathsep+os.environ['PATH'],
               LUMEN_APP_DATA=str(data), LUMEN_LEGACY_DATA=str(old))

    def service(operation='current', payload=''):
        event = json.dumps(dict(event='service_call', language=1, operation=operation, data=payload))
        output = subprocess.run([APP], input=event+'\n', text=True, capture_output=True,
                                check=True, timeout=8, env=env)
        rows = [json.loads(row) for row in output.stdout.splitlines()]
        assert len(rows)==1 and rows[0]['request']=='service_result'
        return json.loads(rows[0]['data']) if rows[0]['ok'] and rows[0]['data'] else None

    # Status does not accept a location from the calling overlay.
    assert service(payload='other location') is None and not trace.exists()
    initial = service()
    assert initial['temperature']=='-4 °C' and initial['condition']==71 and initial['is_day']==0
    assert isinstance(initial['icon'],int) and initial['icon']>0
    assert initial['age_seconds']==0 and initial['refresh_after_seconds']==900
    assert len(trace.read_text().splitlines())==2 and '?name=Paris&' in trace.read_text()
    cache = data/'forecast-v1.bin'
    assert cache.is_file()

    # Repeat reads use the same local cache and preserve the forecast for the app.
    now = time.time()
    os.utime(cache,(now-600,now-600))
    trace.unlink()
    fresh = service()
    assert 299<=fresh['refresh_after_seconds']<=300 and fresh['temperature']=='-4 °C'
    assert not trace.exists()

    # A different selected city must never show the cached Paris snapshot.
    blocked.touch()
    city.write_text('Prague')
    assert service() is None
    city.write_text('Paris')
    os.utime(cache,(now-1050,now-1050))
    stale = service()
    assert stale['age_seconds']>=1050 and stale['refresh_after_seconds']==900
    os.utime(cache,(now-8000,now-8000))
    assert service() is None

    # Foreground's explicit reload is still served by the same API/cache.
    blocked.unlink()
    assert service('refresh_forecast','Paris') is None
    assert service()['temperature']=='-4 °C'
print('PASS Weather background current: selected city, shared cache, semantic icon, freshness and offline handling.')
