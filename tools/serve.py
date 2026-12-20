# static server for the web build: right types for .wasm/.js, no caching but for what is named by its hash,
# cross-origin isolation (so the threaded build can run), the build's .br / .gz copies, byte ranges of the start
# packs, optional https for phones on the lan. what a plain static host does (web/HOSTING.txt), for local use
# usage: python3 tools/serve.py PORT DIR [--https]
import functools, http.server, os, shutil, socket, socketserver, ssl, subprocess, sys, urllib.parse


class Handler(http.server.SimpleHTTPRequestHandler):
    extensions_map = {**http.server.SimpleHTTPRequestHandler.extensions_map,
                      ".wasm": "application/wasm", ".js": "text/javascript",
                      ".ogg": "audio/ogg", ".json": "application/json",
                      ".bmb": "application/octet-stream", ".bmz": "application/octet-stream",
                      ".webmanifest": "application/manifest+json"}

    # the wasm, the scripts and the data indexes go out brotli (or gzip) packed when buildweb.sh left a .br / .gz
    # beside them and the browser takes it; anything else as it is
    def send_packed(self):
        p = self.translate_path(self.path)
        if not p.endswith((".wasm", ".js", "/index.txt", "/manifest.txt")) or not os.path.isfile(p):
            return False
        took = self.headers.get("Accept-Encoding") or ""
        for enc, ext in (("br", ".br"), ("gzip", ".gz")):
            if enc in took and os.path.isfile(p + ext) and os.path.getsize(p + ext) > 0 and os.path.getmtime(p + ext) >= os.path.getmtime(p):
                with open(p + ext, "rb") as f:
                    b = f.read()
                self.send_response(200)
                self.send_header("Content-Type", self.guess_type(p))
                self.send_header("Content-Encoding", enc)
                self.send_header("Content-Length", str(len(b)))
                self.send_header("Vary", "Accept-Encoding")
                self.end_headers()
                if self.command != "HEAD":
                    try:
                        self.wfile.write(b)
                    except (BrokenPipeError, ConnectionResetError):
                        pass
                return True
        return False

    # a byte range of a start pack (web/bundle.js asks for a file of one, or a run of them, that way): one
    # "bytes=a-b" range, 206; anything else goes out whole
    def send_range(self):
        r = self.headers.get("Range") or ""
        p = self.translate_path(self.path)
        if not r.startswith("bytes=") or "," in r or not p.endswith(".bmz") or not os.path.isfile(p):
            return False
        a, _, b = r[6:].partition("-")
        size = os.path.getsize(p)
        if not a.isdigit() or (b and not b.isdigit()) or int(a) >= size:
            return False
        a, b = int(a), min(int(b), size - 1) if b else size - 1
        if b < a:
            return False
        self.send_response(206)
        self.send_header("Content-Type", self.guess_type(p))
        self.send_header("Content-Range", "bytes %d-%d/%d" % (a, b, size))
        self.send_header("Content-Length", str(b - a + 1))
        self.end_headers()
        if self.command != "HEAD":
            try:
                with open(p, "rb") as f:
                    f.seek(a)
                    left = b - a + 1
                    while left > 0:
                        d = f.read(min(left, 256 << 10))
                        if not d:
                            break
                        self.wfile.write(d)
                        left -= len(d)
            except (BrokenPipeError, ConnectionResetError):
                pass
        return True

    def do_GET(self):
        if self.send_packed() or self.send_range():
            return
        return super().do_GET()

    def do_HEAD(self):
        if self.send_packed() or self.send_range():
            return
        return super().do_HEAD()

    # what is named by its content never changes under its url: a start pack and a data file asked for with
    # their hash (?h=). they go out as they are (the pack deflated inside, the files webp and ogg) and may be
    # kept a year
    def immutable(self):
        u = urllib.parse.urlsplit(self.path)
        return u.path.startswith("/data/") and "h=" in u.query

    def send_response(self, code, message=None):
        self.status = code
        super().send_response(code, message)

    def end_headers(self):
        ok = getattr(self, "status", 0) in (200, 206)
        if ok and self.command in ("GET", "HEAD") and self.immutable():
            self.send_header("Cache-Control", "public, max-age=31536000, immutable")
        else:
            self.send_header("Cache-Control", "no-store, must-revalidate")
            self.send_header("Expires", "0")
        self.send_header("Cross-Origin-Opener-Policy", "same-origin")
        self.send_header("Cross-Origin-Embedder-Policy", "require-corp")
        self.send_header("Cross-Origin-Resource-Policy", "same-origin")
        super().end_headers()


def lan_ip():
    # the address other machines on the network reach us at (no packet is sent)
    try:
        s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        s.connect(("10.255.255.255", 1))
        ip = s.getsockname()[0]
        s.close()
        return ip
    except OSError:
        return None


def lan_ips():
    # every ipv4 address of this machine but loopback (wifi and ethernet both)
    out = []
    try:
        text = subprocess.run(["ifconfig"], capture_output=True, text=True).stdout
        for line in text.splitlines():
            parts = line.split()
            if len(parts) > 1 and parts[0] == "inet" and not parts[1].startswith("127."):
                out.append(parts[1])
    except OSError:
        pass
    return out


def local_name():
    # the bonjour name phones on the lan can use (mac: scutil LocalHostName)
    try:
        n = subprocess.run(["scutil", "--get", "LocalHostName"], capture_output=True, text=True).stdout.strip()
        if n:
            return n + ".local"
    except OSError:
        pass
    n = socket.gethostname().split(".")[0]
    return n + ".local" if n else None


class QuickServer(http.server.ThreadingHTTPServer):
    # the stock one looks its own name up in dns first, and hangs for a minute on a bad network
    def server_bind(self):
        socketserver.TCPServer.server_bind(self)
        self.server_name, self.server_port = self.server_address[:2]


def cert_names(cert):
    # what a certificate is good for, [] when there is none or it can't be read
    try:
        out = subprocess.run(["openssl", "x509", "-in", cert, "-noout", "-ext", "subjectAltName"],
                             capture_output=True, text=True, check=True).stdout
    except (OSError, subprocess.CalledProcessError):
        return []
    found = []
    for part in out.replace("\n", ",").split(","):
        part = part.strip()
        for tag in ("DNS:", "IP Address:"):
            if part.startswith(tag):
                n = part[len(tag):]
                found.append("::1" if n in ("0:0:0:0:0:0:0:1", "0000:0000:0000:0000:0000:0000:0000:0001") else n)
    return found


def cert_kind(cert):
    try:
        out = subprocess.run(["openssl", "x509", "-in", cert, "-noout", "-issuer"],
                             capture_output=True, text=True, check=True).stdout
    except (OSError, subprocess.CalledProcessError):
        return None
    return "mkcert" if "mkcert" in out else "self-signed"


def cert_lasts(cert):
    # a month to go at least
    return subprocess.run(["openssl", "x509", "-in", cert, "-noout", "-checkend", "2592000"],
                          capture_output=True).returncode == 0


def make_cert(ip):
    # mkcert gives a certificate the phone can trust once its root is installed; openssl a
    # self-signed one the browser asks about
    # out of build/: a new certificate after a clean build is one a phone has not accepted
    d = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".cert")
    os.makedirs(d, exist_ok=True)
    cert, key = os.path.join(d, "cert.pem"), os.path.join(d, "key.pem")
    # once: a phone has accepted this one. a new one only for a name it doesn't cover, or near its end
    names = ["localhost", "127.0.0.1", "::1"]
    for n in ([ip] if ip else []) + lan_ips() + [local_name()]:
        if n and n not in names:
            names.append(n)
    kind = cert_kind(cert)
    have = cert_names(cert)
    if kind and all(n in have for n in names) and cert_lasts(cert):
        return cert, key, kind
    if have:
        print("https: a new certificate, phones have to accept it again (" +
              ("near its end" if all(n in have for n in names) else "not covered: " + " ".join(n for n in names if n not in have)) + ")")
    names += [n for n in have if n not in names]
    if shutil.which("mkcert"):
        subprocess.run(["mkcert", "-cert-file", cert, "-key-file", key] + names, check=True,
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        return cert, key, "mkcert"
    san = ",".join(("IP:" if n[0].isdigit() or ":" in n else "DNS:") + n for n in names)
    subprocess.run(["openssl", "req", "-x509", "-newkey", "rsa:2048", "-nodes", "-days", "365",
                    "-keyout", key, "-out", cert, "-subj", "/CN=bloomoo local",
                    "-addext", "subjectAltName=" + san], check=True,
                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    return cert, key, "self-signed"


if "-h" in sys.argv[1:] or "--help" in sys.argv[1:]:
    print("""usage: python3 tools/serve.py PORT DIR [--https]
static server for the web build (what a plain static host does, web/HOSTING.txt): right types
for .wasm and .js, no caching, cross-origin isolation for the threaded build, byte ranges of the
start packs. listens on all interfaces.

  --https       https with a local certificate (phones on the lan need it for the threaded build)
  -h, --help    this text

example:
  python3 tools/serve.py 8080 build/web/dist --https""")
    sys.exit(0)

port, root = int(sys.argv[1]), sys.argv[2]
https = "--https" in sys.argv[3:]
ip = lan_ip()
srv = QuickServer(("0.0.0.0", port), functools.partial(Handler, directory=root))
scheme = "http"
if https:
    cert, key, kind = make_cert(ip)
    ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    ctx.load_cert_chain(cert, key)
    srv.socket = ctx.wrap_socket(srv.socket, server_side=True)
    scheme = "https"
print(f"serving {root} on all interfaces (ctrl-c to stop)", flush=True)
print(f"  this machine: {scheme}://localhost:{port}/", flush=True)
if ip and not ip.startswith("127."):
    print(f"  on the lan:   {scheme}://{ip}:{port}/", flush=True)
    if local_name():
        print(f"            or {scheme}://{local_name()}:{port}/", flush=True)
if https:
    if kind == "mkcert":
        caroot = subprocess.run(["mkcert", "-CAROOT"], capture_output=True, text=True).stdout.strip()
        print(f"  certificate from mkcert: airdrop {os.path.join(caroot, 'rootCA.pem')} to the phone, install"
              " the profile, then trust it in settings > general > about > certificate trust settings",
              flush=True)
    else:
        print("  self-signed certificate: the phone browser asks once; accept it (on ios open the url in "
              "safari and continue past the warning)", flush=True)
elif ip:
    print("  note: plain http on the lan runs the single thread build; use --https for worker threads",
          flush=True)
try:
    srv.serve_forever()
except KeyboardInterrupt:
    pass
