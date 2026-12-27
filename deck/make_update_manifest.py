import argparse
import hashlib
import hmac
import json
import os
import shutil
import time
from pathlib import Path

from packbits import unpackbits

ROOT = Path(__file__).resolve().parent.parent
GENERATED = ROOT / 'deck' / 'generated' / 'update'


def sha256(path):
    digest = hashlib.sha256()
    with path.open('rb') as source:
        for chunk in iter(lambda: source.read(1024 * 1024), b''):
            digest.update(chunk)
    return digest.hexdigest()



def valid_device_url(url):
    if len(url) >= 192 or not url.startswith('http://'):
        return False
    if any(ord(char) <= 0x20 or ord(char) == 0x7f or char in '#@' for char in url):
        return False
    rest = url[len('http://'):]
    authority, slash, target = rest.partition('/')
    if not authority or authority.startswith(':') or authority.endswith(':') or authority.count(':') > 1:
        return False
    host, colon, port_text = authority.partition(':')
    if not host or len(host) >= 96:
        return False
    if colon:
        if not port_text.isdigit() or not 0 < int(port_text) <= 65535:
            return False
    target = '/' + target if slash else '/'
    return 0 < len(target) < 128


def artifact(path, url):
    return {
        'url': url,
        'size': path.stat().st_size,
        'sha256': sha256(path),
    }


def canonical(version, firmware, deck, screen=None):
    lines = ['monica-update-v1', f'version={version}']
    for kind, item in (('firmware', firmware), ('deck', deck), ('screen', screen)):
        if item:
            lines.extend((
                f'{kind}.url={item["url"]}',
                f'{kind}.size={item["size"]}',
                f'{kind}.sha256={item["sha256"]}',
            ))
    return ('\n'.join(lines) + '\n').encode()


def main():
    parser = argparse.ArgumentParser(description='Build a signed Monica wireless-update manifest and copy its artifacts.')
    parser.add_argument('--firmware', type=Path, help='monica.bin to publish')
    parser.add_argument('--deck', type=Path, help='deck.bin to publish')
    parser.add_argument('--screen', type=Path, help='packed sleep-screen.rle to publish into the update partition')
    parser.add_argument('--url-prefix', required=True, help='plain-http URL prefix of the output directory, without a trailing slash')
    parser.add_argument('--key', default=os.environ.get('MONICA_UPDATE_KEY'), help='64-hex-character update HMAC key; may be supplied as MONICA_UPDATE_KEY')
    parser.add_argument('--version', type=int, default=int(time.time()), help='monotonically increasing manifest version (default: current Unix time)')
    parser.add_argument('--output', type=Path, default=GENERATED, help='directory receiving manifest.json and the artifacts')
    args = parser.parse_args()

    if not args.firmware and not args.deck and not args.screen:
        parser.error('select --firmware, --deck, --screen, or a combination')
    if not args.key or len(args.key) != 64:
        parser.error('the update key must be 64 hexadecimal characters')
    try:
        key = bytes.fromhex(args.key)
    except ValueError as error:
        parser.error(f'the update key is not hexadecimal: {error}')
    prefix = args.url_prefix.rstrip('/')
    if not prefix.startswith('http://') or '\n' in prefix or '\r' in prefix:
        parser.error('the URL prefix must be an http:// URL without a trailing slash')
    if args.version < 1 or args.version > 0xffffffff:
        parser.error('the manifest version must be a positive uint32')
    if args.screen:
        if args.screen.stat().st_size > 16 * 1024:
            parser.error('the packed sleep screen exceeds the 16 KiB update format')
        try:
            unpackbits(args.screen.read_bytes(), 400 * 300 // 8)
        except ValueError as error:
            parser.error(f'invalid packed sleep screen: {error}')

    artifacts = {}
    for kind, path in (('firmware', args.firmware), ('deck', args.deck), ('screen', args.screen)):
        if path:
            if not path.is_file():
                parser.error(f'missing {kind} artifact: {path}')
            publish_name = {'firmware': 'monica.bin', 'deck': 'deck.bin', 'screen': 'sleep-screen.rle'}[kind]
            url = f'{prefix}/{publish_name}'
            if not valid_device_url(url):
                parser.error(f'{kind} URL is not valid for the Note 4 updater: {url}')
            artifacts[kind] = artifact(path, url)
            artifacts[kind]['publish_name'] = publish_name
            artifacts[kind]['source'] = path

    firmware = {key: value for key, value in artifacts.get('firmware', {}).items() if key in ('url', 'size', 'sha256')} or None
    deck = {key: value for key, value in artifacts.get('deck', {}).items() if key in ('url', 'size', 'sha256')} or None
    screen = {key: value for key, value in artifacts.get('screen', {}).items() if key in ('url', 'size', 'sha256')} or None
    signed = canonical(args.version, firmware, deck, screen)
    signature = hmac.new(key, signed, hashlib.sha256).hexdigest()

    manifest = {'version': args.version, 'signature': signature}
    for kind, item in (('firmware', firmware), ('deck', deck), ('screen', screen)):
        if item:
            for field in ('url', 'size', 'sha256'):
                manifest[f'{kind}_{field}'] = item[field]

    args.output.mkdir(parents=True, exist_ok=True)
    for item in artifacts.values():
        shutil.copyfile(item['source'], args.output / item['publish_name'])
    output = args.output / 'manifest.json'
    output.write_text(json.dumps(manifest, indent=2) + '\n')
    print(output)
    print(f'Serve {args.output} at {prefix}, for example: cd {args.output} && python3 -m http.server 8000')


if __name__ == '__main__':
    main()
