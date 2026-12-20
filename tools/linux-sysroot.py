#!/usr/bin/env python3
# linux-sysroot.py ARCH OUT: a debian 11 (bullseye) sysroot for the linux cross-build from macos, ARCH amd64 or arm64.
# downloads (only when run by the owner): the signed Release files and Packages indexes of archive.debian.org
# (bullseye main, bullseye-backports is not needed) and of apt.llvm.org (llvm-toolchain-bullseye-19), checks each
# Release's gpg signature (gpgv with the keyrings given in KEYRINGS), each Packages index's SHA256 against its Release,
# each .deb's SHA256 against its Packages entry, then unpacks the -dev packages and the libraries they depend on into
# OUT. nothing is installed on the system; OUT is the only thing written.
# linux-sysroot.py links OUT: only the step below on a sysroot already made (nothing downloaded)
import gzip, hashlib, io, lzma, os, re, subprocess, sys, tarfile, urllib.request


def relative_links(root):
    # debian's packages hold absolute links (libc.so's script names /lib64/ld-linux-x86-64.so.2, a link to
    # /lib/x86_64-linux-gnu/ld-2.31.so): on the mac they point into its own /, so each becomes relative inside root
    n = 0
    for d, dirs, files in os.walk(root):
        for f in dirs + files:
            p = os.path.join(d, f)
            if os.path.islink(p) and os.readlink(p).startswith('/'):
                to = os.path.relpath(root + os.readlink(p), d)
                os.remove(p)
                os.symlink(to, p)
                n += 1
    print(f'{n} absolute links made relative in {root}')


if len(sys.argv) == 3 and sys.argv[1] == 'links':
    relative_links(os.path.abspath(sys.argv[2]))
    sys.exit(0)
if len(sys.argv) != 3 or sys.argv[1] not in ('amd64', 'arm64'):
    print('usage: linux-sysroot.py amd64|arm64 OUT   (or: linux-sysroot.py links OUT)\n'
          'env KEYRINGS: debian-archive-bullseye + apt.llvm.org keyring files (gpgv --keyring), required')
    sys.exit(0 if set(sys.argv[1:]) & {'-h', '--help'} else 2)
ARCH, OUT = sys.argv[1], os.path.abspath(sys.argv[2])
KEYRINGS = os.environ.get('KEYRINGS', '').split(':')
if not all(os.path.isfile(k) for k in KEYRINGS if k) or not any(KEYRINGS):
    sys.exit('KEYRINGS must name the keyring files to check the Release signatures with')

REPOS = [
    ('http://archive.debian.org/debian', 'bullseye', 'main'),
    ('https://apt.llvm.org/bullseye', 'llvm-toolchain-bullseye-19', 'main'),
]
# what the build needs: the c library, libc++ 19, and sdl3's build dependencies (x11, wayland, alsa, pulse, gl)
WANT = ['libc6-dev', 'linux-libc-dev', 'libgcc-10-dev', 'libc++-19-dev', 'libc++abi-19-dev', 'libunwind-19-dev',
        'libx11-dev', 'libxext-dev', 'libxrandr-dev', 'libxcursor-dev', 'libxi-dev', 'libxss-dev', 'libxfixes-dev',
        'libxrender-dev', 'libxtst-dev', 'libxkbcommon-dev', 'libwayland-dev', 'wayland-protocols', 'libasound2-dev', 'libpulse-dev',
        'libdrm-dev', 'libgbm-dev', 'libegl-dev', 'libgl-dev', 'libgles-dev', 'libdbus-1-dev', 'libudev-dev']
# never pulled in: tools and runtimes the sysroot does not need
SKIP = re.compile(r'^(dpkg|perl|python.*|debconf|init-system-helpers|lsb-base|adduser|passwd|login|systemd.*|gcc-10-base)$')


def get(url):
    with urllib.request.urlopen(url) as r:
        return r.read()


def gpgv(data, sig):
    with open(OUT + '/.r', 'wb') as f:
        f.write(data)
    with open(OUT + '/.r.gpg', 'wb') as f:
        f.write(sig)
    # a Release may carry more signatures than the keys given (debian's bullseye Release is signed by the 12 key too):
    # one good signature from a given key and no bad one
    args = ['gpgv', '--status-fd', '1'] + sum((['--keyring', k] for k in KEYRINGS if k), []) + [OUT + '/.r.gpg', OUT + '/.r']
    st = subprocess.run(args, capture_output=True, text=True).stdout
    if '[GNUPG:] GOODSIG' not in st or '[GNUPG:] BADSIG' in st:
        sys.exit('bad signature on a Release file')


os.makedirs(OUT, exist_ok=True)
pkgs = {}
for base, dist, comp in REPOS:
    rel = get(f'{base}/dists/{dist}/Release')
    gpgv(rel, get(f'{base}/dists/{dist}/Release.gpg'))
    # the index as .xz, else .gz (apt.llvm.org has no .xz), its sha256 from the signed Release
    for ext, unpack in (('xz', lzma.decompress), ('gz', gzip.decompress)):
        path = f'{comp}/binary-{ARCH}/Packages.{ext}'
        m = re.search(r'^ ([0-9a-f]{64})\s+\d+\s+' + re.escape(path) + '$', rel.decode(), re.M)
        if m:
            break
    else:
        sys.exit(f'no Packages index for {ARCH} in {dist} Release')
    packed = get(f'{base}/dists/{dist}/{path}')
    if hashlib.sha256(packed).hexdigest() != m.group(1):
        sys.exit(f'{path}: sha256 mismatch')
    for block in unpack(packed).decode('utf-8', 'replace').split('\n\n'):
        f = dict(re.findall(r'^([\w-]+): (.*)$', block, re.M))
        if 'Package' in f:
            f['_base'] = base
            pkgs.setdefault(f['Package'], f)  # the first repo (debian) wins for a name both have, llvm's come only from llvm

todo, take = list(WANT), {}
while todo:
    n = todo.pop()
    if n in take or SKIP.match(n):
        continue
    if n not in pkgs:
        sys.exit(f'{n}: not in the indexes')
    take[n] = pkgs[n]
    for alt in re.split(r',\s*', pkgs[n].get('Depends', '') + ',' + pkgs[n].get('Pre-Depends', '')):
        dep = alt.split('|')[0].strip().split(' ')[0].split(':')[0]
        if dep:
            todo.append(dep)

total = sum(int(p['Size']) for p in take.values())
print(f'{len(take)} packages, {total / 1e6:.1f} MB of .deb for {ARCH}')
if os.environ.get('YES') != '1' and input('download them? [y/N] ').strip().lower() != 'y':
    sys.exit('nothing downloaded past the indexes')
for n, p in sorted(take.items()):
    deb = get(p['_base'] + '/' + p['Filename'])
    if hashlib.sha256(deb).hexdigest() != p['SHA256']:
        sys.exit(f'{n}: sha256 mismatch')
    # an ar archive: its data.tar.* member into OUT
    i = 8
    while i < len(deb):
        name, size = deb[i:i + 16].decode().strip(), int(deb[i + 48:i + 58])
        body = deb[i + 60:i + 60 + size]
        if name.startswith('data.tar'):
            with tarfile.open(fileobj=io.BytesIO(body)) as t:
                t.extractall(OUT, filter='tar')
        i += 60 + size + (size & 1)
    print('ok', n, p['Version'])
os.remove(OUT + '/.r')
os.remove(OUT + '/.r.gpg')
relative_links(OUT)
