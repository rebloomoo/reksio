#!/usr/bin/env python3
# two starts of tools/serve.py --https keep the same certificate, and its folder is out of build/
import os, shutil, socket, subprocess, sys, tempfile, time

if "-h" in sys.argv[1:] or "--help" in sys.argv[1:]:
    print("usage: python3 tests/shell/cert_test.py\n\ntools/serve.py's certificate over two starts. no flags, no environment variables.")
    sys.exit(0)
here = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
t = tempfile.mkdtemp()
try:
    os.makedirs(t + "/tools")
    os.makedirs(t + "/dist/data")
    shutil.copy(here + "/tools/serve.py", t + "/tools/serve.py")
    def start():
        s = socket.socket(); s.bind(("127.0.0.1", 0)); port = s.getsockname()[1]; s.close()
        p = subprocess.Popen([sys.executable, t + "/tools/serve.py", str(port), t + "/dist", "--https"],
                             stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        for _ in range(100):
            if os.path.exists(t + "/.cert/cert.pem"):
                try:
                    socket.create_connection(("127.0.0.1", port), 0.2).close()
                    break
                except OSError:
                    pass
            time.sleep(0.1)
        p.terminate(); p.wait()
        return open(t + "/.cert/cert.pem", "rb").read()
    a = start()
    b = start()
    assert a and a == b, "the certificate changed between two starts"
    shutil.rmtree(t + "/dist/data")
    assert not os.path.isdir(t + "/build/cert"), "the certificate is in build/"
finally:
    shutil.rmtree(t, ignore_errors=True)
print("cert: ok")
