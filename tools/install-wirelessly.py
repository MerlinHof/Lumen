#!/usr/bin/env python3
"""Prepare a verified LUMEN update through the Kindle's paired Terminal."""
import argparse
import getpass
import hashlib
import ipaddress
import json
from pathlib import Path
import re
import shlex
import time
from urllib.parse import urlsplit
from urllib.request import build_opener, HTTPRedirectHandler, ProxyHandler, Request

LOG = '/mnt/us/lumen/update-recovery.log'
READY = 'LUMEN RECOVERY READY'


class NoRedirect(HTTPRedirectHandler):
    def redirect_request(self, *args, **kwargs):
        return None


def recovery_command(name, digest):
    if not re.fullmatch(r'LUMEN-[1-9][0-9]{0,3}\.[0-9]-wireless-recovery\.arm', name):
        raise ValueError('Expected the recovery executable from a stable release.')
    if not re.fullmatch(r'[0-9a-f]{64}', digest):
        raise ValueError('Invalid recovery checksum.')
    version = name.removeprefix('LUMEN-').removesuffix('-wireless-recovery.arm')
    url = f'https://github.com/MerlinHof/Lumen/releases/download/v{version}/{name}'
    script = (
        'p=$(mktemp /var/tmp/lumen-repair.XXXXXX) || exit 1; '
        'trap \'rm -f "$p"\' EXIT; '
        f'curl -fsSL --connect-timeout 15 --max-time 120 --cacert /mnt/us/lumen/certs/ca-bundle.pem -o "$p" {url} && '
        f'printf "%s  %s\\n" {digest} "$p" | sha256sum -c - && '
        'chmod 700 "$p" && "$p" --prepare'
    )
    return f'nohup setsid sh -c {shlex.quote(script)} </dev/null >{LOG} 2>&1 &'


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('recovery', type=Path, help='Recovery .arm file from the downloaded kit')
    parser.add_argument('address', nargs='?', help='Address shown on the Kindle File Transfer screen')
    parser.add_argument('--command', action='store_true', help='Print the command for the Kindle Terminal')
    args = parser.parse_args()
    data = args.recovery.read_bytes()
    digest = hashlib.sha256(data).hexdigest()
    checksum = args.recovery.with_suffix('.arm.sha256').read_text().split()[0]
    if digest != checksum or data[:7] != b'\x7fELF\x01\x01\x01' or data[16:20] != b'\x02\0\x28\0':
        parser.error('The downloaded recovery file failed verification.')
    command = recovery_command(args.recovery.name, digest)
    if args.command:
        print(command)
        return
    if not args.address:
        parser.error('Enter the address shown on your Kindle, or use --command.')
    address = urlsplit(args.address if '://' in args.address else 'http://' + args.address)
    try:
        lan = ipaddress.ip_address(address.hostname)
    except ValueError:
        parser.error('Enter the local numeric IP address shown on your Kindle.')
    if (address.scheme != 'http' or not lan.is_private or lan.is_unspecified or lan.is_loopback
            or address.username or address.password or address.query or address.fragment):
        parser.error('Enter the Kindle’s local File Transfer address.')
    base = f'http://{address.netloc}'
    code = getpass.getpass('File Transfer pairing code: ').strip().upper()
    if not re.fullmatch(r'[A-Z0-9]{4}', code):
        parser.error('Enter the four-character pairing code shown on the Kindle.')
    client = build_opener(ProxyHandler({}), NoRedirect())

    def request(method, path, body=None):
        headers = {'Authorization': f'Bearer {code}'}
        with client.open(Request(base + path, data=body, method=method, headers=headers), timeout=12) as reply:
            return json.load(reply)

    status = request('GET', '/api/custom-app/status')
    current = tuple(map(int, status['version'].split('.')))
    target = tuple(map(int, re.search(r'([0-9]+\.[0-9])-wireless', args.recovery.name)[1].split('.')))
    if current >= target:
        parser.error(f'This Kindle already runs LUMEN {status["version"]} or newer.')
    if not request('GET', '/api/terminal').get('enabled'):
        parser.error('This Kindle does not expose its File Transfer terminal.')
    if input(f'Prepare the wireless update on this Kindle running {status["version"]}? [y/N] ').lower() != 'y':
        return
    started = request('POST', '/api/terminal', command.encode())
    if started.get('exit'):
        raise SystemExit(started.get('output') or 'The Kindle did not start recovery.')
    print('Preparing the verified update. Keep File Transfer open and the Kindle connected to Wi-Fi.', flush=True)
    for _ in range(120):
        time.sleep(5)
        status = request('POST', '/api/terminal', f'tail -n 8 {LOG}'.encode())
        output = status.get('output', '')
        if READY in output:
            print('Ready. Exit LUMEN to the Kindle home screen, then open LUMEN again to install.')
            return
        if status.get('exit') == 0 and any(message in output for message in (
                'staging failed', 'FAILED', 'Not enough free Kindle storage',
                'Could not install', 'already running', 'Cannot open', 'Unable to create',
                'not found', 'curl: (', 'Could not verify or queue')):
            raise SystemExit(output)
    raise SystemExit(f'Recovery preparation has not finished. Check {LOG} in the Kindle Terminal.')


if __name__ == '__main__':
    main()
