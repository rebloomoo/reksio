# tools/serve.py, the static server, on a made up data folder: python3 tests/web/serve_test.py
import os, socket, subprocess, sys, tempfile, time, urllib.error, urllib.request

if "-h" in sys.argv[1:] or "--help" in sys.argv[1:]:
    print("""usage: python3 tests/web/serve_test.py
tools/serve.py, the static server, on a made up data folder. ctest runs it as web_serve.

  -h, --help  this text

example:
  python3 tests/web/serve_test.py""")
    sys.exit(0)

HERE = os.path.dirname(os.path.abspath(__file__))
SERVE = os.path.join(HERE, "..", "..", "tools", "serve.py")


def free_port():
    s = socket.socket()
    s.bind(("127.0.0.1", 0))
    p = s.getsockname()[1]
    s.close()
    return p


def main():
    root = tempfile.mkdtemp()
    data = os.path.join(root, "data")
    os.makedirs(os.path.join(data, "dane", "game"))
    blobs = {"dane/game/a.ann": b"A" * 5000, "wavs/b.ogg": os.urandom(700000), "c.txt": b""}
    index = []
    for i, (p, b) in enumerate(blobs.items()):
        os.makedirs(os.path.dirname(os.path.join(data, p)), exist_ok=True)
        with open(os.path.join(data, p), "wb") as f:
            f.write(b)
        logical = p.replace(".ogg", ".wav").upper()
        index.append(f"{logical}\t{p}\t{len(b)}\t{i:016x}")
    with open(os.path.join(data, "index.txt"), "w") as f:
        f.write("\n".join(index) + "\n")
    port = free_port()
    srv = subprocess.Popen([sys.executable, SERVE, str(port), root], stdout=subprocess.PIPE, stderr=subprocess.DEVNULL)
    try:
        base = f"http://127.0.0.1:{port}/"
        for _ in range(100):
            try:
                urllib.request.urlopen(base + "data/index.txt").read()
                break
            except OSError:
                time.sleep(0.05)
        # the indexes go out packed from a copy beside them, unstored, a stale copy never
        idx = os.path.join(data, "index.txt")
        def ask(enc):
            return urllib.request.urlopen(urllib.request.Request(base + "data/index.txt", headers={"Accept-Encoding": enc}))
        assert "Content-Encoding" not in ask("gzip").headers
        import gzip
        with open(idx, "rb") as f:
            plain = f.read()
        with open(idx + ".gz", "wb") as f:
            f.write(gzip.compress(plain))
        r = ask("gzip")
        assert r.headers["Content-Encoding"] == "gzip" and gzip.decompress(r.read()) == plain, r.headers
        assert "no-store" in r.headers["Cache-Control"], r.headers
        assert "Content-Encoding" not in ask("identity").headers
        os.utime(idx + ".gz", (1, 1))
        r = ask("gzip")
        assert "Content-Encoding" not in r.headers and r.read() == plain, "a stale copy is not served"
        os.remove(idx + ".gz")
        # what is named by its content is kept a year: a start pack and a data file asked for with their
        # hash; a plain data url, a pack without one and a 404 never
        os.makedirs(os.path.join(data, "packs"))
        pack = b"BMZ1" + bytes(range(256)) * 4
        with open(os.path.join(data, "packs", "PARYZ.bmz"), "wb") as f:
            f.write(pack)
        def cache(path):
            try:
                return urllib.request.urlopen(base + path).headers["Cache-Control"]
            except urllib.error.HTTPError as e:
                return e.headers["Cache-Control"]
        assert "immutable" in cache("data/packs/PARYZ.bmz?h=0123456789abcdef") and "max-age=31536000" in cache("data/packs/PARYZ.bmz?h=0123456789abcdef")
        assert "immutable" in cache("data/dane/game/a.ann?h=0000000000000000")
        assert "no-store" in cache("data/packs/PARYZ.bmz")
        assert "no-store" in cache("data/dane/game/a.ann")
        assert "no-store" in cache("data/packs/NONE.bmz?h=ffffffffffffffff")
        assert "no-store" in cache("data/index.txt")
        # a byte range of a pack (a file of it, a run): 206 with those bytes; no range, or one that is none, the
        # whole pack
        def part(r):
            return urllib.request.urlopen(urllib.request.Request(base + "data/packs/PARYZ.bmz?h=0123456789abcdef", headers={"Range": r} if r else {}))
        r = part("bytes=10-29")
        assert r.status == 206 and r.read() == pack[10:30] and r.headers["Content-Range"] == "bytes 10-29/%d" % len(pack), r.headers
        assert r.headers["Cross-Origin-Embedder-Policy"] == "require-corp" and "immutable" in r.headers["Cache-Control"]
        r = part("bytes=1000-")
        assert r.status == 206 and r.read() == pack[1000:]
        r = part("bytes=1000-99999")
        assert r.status == 206 and r.read() == pack[1000:]
        for whole in ("", "bytes=5-2", "bytes=99999-", "bytes=0-1,4-5", "lines=1-2"):
            r = part(whole)
            assert r.status == 200 and r.read() == pack, whole
        # static files
        assert urllib.request.urlopen(base + "data/dane/game/a.ann").read() == b"A" * 5000
        assert urllib.request.urlopen(base + "data/wavs/b.ogg").headers["Content-Type"] == "audio/ogg"
        # no api: a post is not answered (a host that only serves files)
        for path in ("api/bundle", "api/scene", "data/c.txt"):
            try:
                urllib.request.urlopen(urllib.request.Request(base + path, data=b'["c.txt"]'))
                assert False, path
            except urllib.error.HTTPError as e:
                assert e.code == 501, (path, e.code)
        print("serve: ok")
    finally:
        srv.terminate()
        srv.wait()


main()
