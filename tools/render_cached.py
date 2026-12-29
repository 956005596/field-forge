#!/usr/bin/env python3
"""Opt-in content-addressed cache for FF render. No third-party dependencies."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile

CHANNELS = ("normal", "depth", "mask", "id", "albedo", "emissive")
PNG_SIGNATURE = b'\x89PNG\r\n\x1a\n'
CACHE_VERSION = 2


def digest(data):
    return hashlib.sha256(data).hexdigest()


def atomic_bytes(path, data):
    with tempfile.NamedTemporaryFile(dir=path.parent, delete=False) as f:
        temp = Path(f.name)
        try:
            f.write(data)
            f.close()
            os.replace(temp, path)
        finally:
            temp.unlink(missing_ok=True)


def channel_path(base, name):
    return base.with_name(base.stem + '_' + name + '.png')


def requested_channels(flags):
    # Match FF's last --channels option (including the comma-separated 'all').
    a = iter(flags)
    names = set()
    for opt in a:
        if opt == '--channels':
            names = {x.strip(' \t') for x in next(a, '').split(',')} - {''}
            if not names or names - (set(CHANNELS) | {'all'}):
                raise ValueError('invalid --channels: expected normal,depth,mask,id,albedo,emissive or all')
            if 'all' in names:
                names = set(CHANNELS)
        elif opt in ('--size', '--az', '--el', '--part', '--anim', '--phase'):
            next(a, None)
    return tuple(ch for ch in CHANNELS if ch in names)


def read_bundle(entry, paths):
    manifest = json.loads((entry/'report.json').read_bytes())
    report = manifest['report']
    hashes = manifest['sha256']
    if not report.get('ok') or set(hashes) != set(paths):
        raise ValueError('incomplete cached render')
    pngs = {}
    for name, p in paths.items():
        png = (entry/p.name).read_bytes()
        if not png.startswith(PNG_SIGNATURE) or digest(png) != hashes[name]:
            raise ValueError('corrupt cached render: ' + p.name)
        pngs[name] = png
    return report, pngs


def render(blueprint, dest, flags, binary, cache, cwd):
    if dest.suffix.lower() != '.png':
        raise ValueError('--out must end in .png')
    if '--out' in flags:
        raise ValueError('pass --out once, before --')
    channels = requested_channels(flags)
    shader_dir = binary.parent/'native_cli'
    dependencies = [digest(binary.read_bytes())]
    for name in ('ff_shader.metallib', 'ff_shader.metal'):
        p = shader_dir/name
        dependencies.append(digest(p.read_bytes()) if p.is_file() else None)
    render_env = [os.environ.get(name) for name in ('FF_GPU', 'FF_ACCEL', 'FF_MEM_CACHE')]
    key = digest(json.dumps([
        CACHE_VERSION, dependencies, render_env, digest(blueprint), flags
    ], separators=(',', ':')).encode())
    entry = cache / key
    base = Path('image.png')
    paths = {'png': base, **{ch: channel_path(base, ch) for ch in channels}}
    try:
        report, pngs = read_bundle(entry, paths)
        hit = True
    except (OSError, ValueError, KeyError, TypeError, AttributeError):
        cache.mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(dir=cache) as work:
            work = Path(work)
            p = subprocess.run([str(binary),'render','-','--out',str(work/base),*flags],
                               input=blueprint,stdout=subprocess.PIPE,stderr=subprocess.PIPE,cwd=cwd)
            if p.returncode:
                sys.stderr.buffer.write(p.stderr)
                report = json.loads(p.stdout) if p.stdout else {'ok': False, 'error': 'FF render failed'}
                return report, p.returncode
            report = json.loads(p.stdout)
            if not report.get('ok'):
                raise ValueError('FF reported success without a successful render')
            actual = report.pop('channels', {})
            if set(actual) != set(channels):
                raise ValueError('FF did not report all requested channels')
            report.pop('png', None)
            pngs = {}
            for name, relative in paths.items():
                src = work/relative
                try:
                    png = src.read_bytes()
                except FileNotFoundError:
                    raise ValueError('FF did not write ' + relative.name) from None
                if not png.startswith(PNG_SIGNATURE):
                    raise ValueError('FF did not write a PNG: ' + relative.name)
                pngs[name] = png

            entry.mkdir(exist_ok=True)
            for name, png in pngs.items():
                atomic_bytes(entry/paths[name].name, png)
            # Publish the completion record only after all files have been written.
            atomic_bytes(entry/'report.json', json.dumps({
                'report': report,
                'sha256': {name: digest(png) for name, png in pngs.items()},
            }).encode())
        hit = False

    dest.parent.mkdir(parents=True, exist_ok=True)
    outputs = {ch: channel_path(dest, ch) for ch in channels}
    for name, target in {'png': dest, **outputs}.items():
        atomic_bytes(target, pngs[name])
    result = {**report, 'png': str(dest), 'cache': 'hit' if hit else 'miss'}
    if outputs:
        result['channels'] = {name: str(path) for name, path in outputs.items()}
    return result, 0


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('blueprint',help='blueprint path or - for stdin')
    parser.add_argument('--out',required=True,type=Path)
    parser.add_argument('--cache-dir',required=True,type=Path)
    parser.add_argument('--ff',type=Path,default=Path(__file__).resolve().parents[1]/('ff.exe' if os.name == 'nt' else 'ff'))
    raw = sys.argv[1:]
    split = raw.index('--') if '--' in raw else len(raw)
    args = parser.parse_args(raw[:split])
    try:
        result, rc = render(sys.stdin.buffer.read() if args.blueprint == '-' else Path(args.blueprint).read_bytes(),
                            args.out.resolve(),raw[split+1:],args.ff.resolve(),args.cache_dir.resolve(),Path.cwd())
    except (OSError, ValueError) as e:
        result, rc = {'ok': False, 'error': str(e)}, 1
    print(json.dumps(result, ensure_ascii=False))
    return rc


if __name__ == '__main__':
    sys.exit(main())
