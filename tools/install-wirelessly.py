#!/usr/bin/env python3
"""Upload the verified LUMEN recovery executable using File Transfer pairing."""
import argparse
import getpass
import hashlib
import ipaddress
import json
from pathlib import Path
import re
from urllib.parse import urlsplit
from urllib.request import build_opener, HTTPRedirectHandler, ProxyHandler, Request


class NoRedirect(HTTPRedirectHandler):
    def redirect_request(self, *args, **kwargs):
        return None


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('recovery', type=Path, help='Downloaded LUMEN wireless recovery .arm file')
    parser.add_argument('address', help='Address shown on the Kindle File Transfer screen')
    args = parser.parse_args()
    address = urlsplit(args.address if '://' in args.address else 'http://' + args.address)
    try:
        lan = ipaddress.ip_address(address.hostname)
    except ValueError:
        parser.error('Enter the local numeric IP address shown on your Kindle.')
    if (address.scheme != 'http' or not lan.is_private or lan.is_unspecified or lan.is_loopback
            or address.username or address.password or address.query or address.fragment):
        parser.error('Enter the Kindle’s local File Transfer address.')
    base = f'http://{address.netloc}'
    data = args.recovery.read_bytes()
    digest = hashlib.sha256(data).hexdigest()
    checksum = args.recovery.with_suffix('.arm.sha256').read_text().split()[0]
    if digest != checksum or data[:7] != b'\x7fELF\x01\x01\x01' or data[16:20] != b'\x02\0\x28\0':
        parser.error('The downloaded recovery file failed verification.')
    code = getpass.getpass('File Transfer pairing code: ').strip().upper()
    if not re.fullmatch(r'[A-Z0-9]{4}', code):
        parser.error('Enter the four-character pairing code shown on the Kindle.')
    client = build_opener(ProxyHandler({}), NoRedirect())

    def request(method, path, body=None):
        headers = {'Authorization': f'Bearer {code}'}
        with client.open(Request(base + path, data=body, method=method, headers=headers), timeout=120) as reply:
            return json.load(reply)

    status = request('GET', '/api/custom-app/status')
    if status['trial']:
        parser.error('Finish the existing update trial before starting recovery.')
    if input(f'Install the LUMEN recovery update on this Kindle running {status["version"]}? [y/N] ').lower() != 'y':
        return
    if request('PUT', '/api/custom-app', data).get('sha256') != digest:
        raise SystemExit('The Kindle did not verify the uploaded recovery file.')
    request('POST', '/api/custom-app/install?sha256=' + digest, b'')
    print('Recovery started. Keep the Kindle connected to Wi-Fi while LUMEN downloads and installs the release.')


if __name__ == '__main__':
    main()
