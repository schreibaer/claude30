"""The bridge's own TCP listener (--listen), which replaces socat: it accepts
calls, checks the caller's address and starts one bridge process per call.
Run with:
    python3 -m unittest discover -s tests
Standard library only; the supervisor runs as a subprocess on loopback.
"""
import os
import re
import shutil
import signal
import socket
import struct
import subprocess
import sys
import tempfile
import threading
import time
import unittest

sys.path.insert(0, os.path.dirname(__file__))
from test_bridge_lifecycle import alive, children, wait_gone  # noqa: E402
from v2client import BRIDGE, Client  # noqa: E402

sys.path.insert(0, os.path.join(os.path.dirname(__file__), ".."))
import bridge  # noqa: E402


class Supervisor:
    """bridge.py --listen 127.0.0.1:0 in --demo, port read from its log."""

    def __init__(self, *args, allow=("127.0.0.1",), env=None, port=0):
        self.state = tempfile.mkdtemp(prefix="se30state")
        e = dict(os.environ, SE30_EVICT_WAIT="3")
        e.update(env or {})
        cmd = [sys.executable, "-u", BRIDGE, "--demo", "--baud", "0",
               "--state-dir", self.state, "--listen", f"127.0.0.1:{port}"]
        for a in allow:
            cmd += ["--allow", a]
        self.p = subprocess.Popen(cmd + list(args), stderr=subprocess.PIPE, env=e)
        self.log = b""
        self.cond = threading.Condition()
        threading.Thread(target=self._read, daemon=True).start()
        self.port = None
        m = self.wait_log(r"listening on port (\d+)", 10, must=False)
        if m:
            self.port = int(m.group(1))

    def _read(self):
        while True:
            try:
                chunk = self.p.stderr.read1(4096)
            except ValueError:
                return
            if not chunk:
                return
            with self.cond:
                self.log += chunk
                self.cond.notify_all()

    def wait_log(self, pattern, timeout=10, must=True):
        end = time.monotonic() + timeout
        with self.cond:
            while True:
                m = re.search(pattern, self.log.decode(errors="replace"))
                if m:
                    return m
                left = end - time.monotonic()
                if left <= 0 or self.p.poll() is not None:
                    if must:
                        raise AssertionError(f"no {pattern!r} in log: {self.log!r}")
                    return None
                self.cond.wait(min(left, 0.2))

    def connect(self):
        return socket.create_connection(("127.0.0.1", self.port), timeout=10)

    def client(self):
        return Client.over_socket(self.connect())

    def stop(self, sig=signal.SIGTERM, timeout=15):
        if self.p.poll() is None:
            self.p.send_signal(sig)
        self.p.wait(timeout)

    def reap(self):
        if self.p.poll() is None:
            self.p.kill()
        self.p.wait()
        self.p.stderr.close()
        shutil.rmtree(self.state, ignore_errors=True)


class Base(unittest.TestCase):
    def sup(self, *args, **kw):
        s = Supervisor(*args, **kw)
        self.addCleanup(s.reap)
        return s

    def projects_root(self):
        root = tempfile.mkdtemp()
        for name in ("alpha", "beta"):
            os.mkdir(os.path.join(root, name))
        self.addCleanup(shutil.rmtree, root, True)
        return root


class ListenTest(Base):
    def test_call_gets_hello_and_projects(self):
        s = self.sup()
        c = s.client()
        self.addCleanup(c.reap)
        c.hello()
        s.wait_log("call from 127.0.0.1")

    def test_options_pass_through(self):
        s = self.sup("--projects", self.projects_root())
        c = s.client()
        self.addCleanup(c.reap)
        c.hello()
        self.assertEqual(sorted(c.projects()), ["alpha", "beta"])

    def test_tty_call_gets_demo_banner(self):
        s = self.sup()
        sock = s.connect()
        self.addCleanup(sock.close)
        sock.sendall(b"\r")
        data = b""
        end = time.monotonic() + 10
        sock.settimeout(1)
        while time.monotonic() < end and b"demo" not in data.lower():
            try:
                data += sock.recv(4096)
            except socket.timeout:
                pass
        self.assertIn(b"demo", data.lower())

    def test_second_call_ends_the_first(self):
        s = self.sup()
        a = s.client()
        self.addCleanup(a.reap)
        a.hello()
        kids = children(s.p.pid)
        self.assertEqual(len(kids), 1)
        b = s.client()
        self.addCleanup(b.reap)
        b.hello()
        self.assertTrue(wait_gone(kids[0], 8))
        with a.cond:
            end = time.monotonic() + 5
            while not a.eof and time.monotonic() < end:
                a.cond.wait(0.2)
        self.assertTrue(a.eof)

    def test_disallowed_peer_is_closed_with_no_bytes(self):
        s = self.sup(allow=("127.0.0.2",))
        sock = s.connect()
        self.addCleanup(sock.close)
        sock.settimeout(5)
        self.assertEqual(sock.recv(100), b"")
        s.wait_log(r"refused a call from 127\.0\.0\.1")
        self.assertEqual(children(s.p.pid), [])

    def test_explicit_allow_replaces_default(self):
        s = self.sup(allow=("127.0.0.1",))
        log = s.log.decode()
        self.assertIn("for 127.0.0.1/32", log)
        self.assertNotIn("192.168.0.9", log)

    def test_default_allow_is_the_wifi232(self):
        s = self.sup(allow=())
        self.assertIn("192.168.0.9/32", s.log.decode())

    def test_hang_up_leaves_no_zombie(self):
        s = self.sup()
        c = s.client()
        c.hello()
        kid = children(s.p.pid)[0]
        c.p.kill()
        self.assertTrue(wait_gone(kid, 8))
        time.sleep(1.5)                       # the loop reaps once a second
        self.assertEqual(children(s.p.pid), [])

    def test_sigterm_ends_call_and_frees_port(self):
        s = self.sup()
        c = s.client()
        self.addCleanup(c.reap)
        c.hello()
        kid = children(s.p.pid)[0]
        s.stop()
        self.assertTrue(wait_gone(kid, 5))
        probe = socket.socket()
        self.addCleanup(probe.close)
        probe.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        probe.bind(("127.0.0.1", s.port))

    def test_restart_after_live_call_binds_at_once(self):
        s = self.sup()
        c = s.client()
        self.addCleanup(c.reap)
        c.hello()
        s.stop()
        s2 = self.sup(port=s.port)
        self.assertEqual(s2.port, s.port)

    def test_port_in_use(self):
        s = self.sup()
        s2 = self.sup(port=s.port)
        self.assertIsNone(s2.port)
        s2.p.wait(10)
        self.assertNotEqual(s2.p.returncode, 0)
        self.assertIn("cannot listen", s2.log.decode())

    def test_bad_allow_fails_before_binding(self):
        s = self.sup(allow=("notanip",))
        self.assertIsNone(s.port)
        s.p.wait(10)
        self.assertEqual(s.p.returncode, 2)
        self.assertIn("--allow", s.log.decode())

    def test_bad_listen_fails_before_binding(self):
        r = subprocess.run([sys.executable, BRIDGE, "--demo", "--listen", "abc"],
                           capture_output=True, text=True, timeout=20)
        self.assertEqual(r.returncode, 2)
        self.assertIn("--listen", r.stderr)

    def test_marker_child_does_not_listen(self):
        state = tempfile.mkdtemp(prefix="se30state")
        self.addCleanup(shutil.rmtree, state, True)
        c = Client("--demo", "--listen", "127.0.0.1:0", "--allow", "127.0.0.1",
                   state_dir=state, env={"SE30_CALL": "1"})
        self.addCleanup(c.reap)
        c.hello()
        self.assertNotIn(b"listening", c.stderr_now())

    def test_reset_ends_the_call(self):
        s = self.sup()
        sock = s.connect()
        self.addCleanup(sock.close)
        sock.sendall(b"\r")
        time.sleep(1)
        kid = children(s.p.pid)[0]
        sock.setsockopt(socket.SOL_SOCKET, socket.SO_LINGER, struct.pack("ii", 1, 0))
        sock.close()
        self.assertTrue(wait_gone(kid, 8))

    def test_stop_waits_then_kills(self):
        s = self.sup(env={"SE30_EVICT_WAIT": "1"})
        c = s.client()
        self.addCleanup(c.reap)
        c.hello()
        kid = children(s.p.pid)[0]
        os.kill(kid, signal.SIGSTOP)          # cannot act on SIGTERM
        t0 = time.monotonic()
        s.stop()
        self.assertTrue(wait_gone(kid, 5))
        self.assertLess(time.monotonic() - t0, 8)
        s.wait_log("waiting for the call to end")


class KeepaliveTest(unittest.TestCase):
    def test_helper_sets_keepalive_on_an_accepted_socket(self):
        srv = socket.socket()
        self.addCleanup(srv.close)
        srv.bind(("127.0.0.1", 0))
        srv.listen(1)
        cli = socket.create_connection(srv.getsockname())
        self.addCleanup(cli.close)
        conn, _ = srv.accept()
        self.addCleanup(conn.close)
        bridge.set_keepalive(conn)
        self.assertTrue(conn.getsockopt(socket.SOL_SOCKET, socket.SO_KEEPALIVE))
        idle = getattr(socket, "TCP_KEEPIDLE", None) or getattr(socket, "TCP_KEEPALIVE", None)
        for opt, want in ((idle, 60), (getattr(socket, "TCP_KEEPINTVL", None), 20),
                          (getattr(socket, "TCP_KEEPCNT", None), 3)):
            if opt is not None:
                self.assertEqual(conn.getsockopt(socket.IPPROTO_TCP, opt), want)


if __name__ == "__main__":
    unittest.main()
