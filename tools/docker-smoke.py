#!/usr/bin/env python3
"""Smoke test for the bridge image: python3 tools/docker-smoke.py IMAGE

  1. a demo call gets the demo banner,
  2. a caller outside --allow gets nothing,
  3. docker stop ends a container with a live call quickly and cleanly,
  4. the bundled `claude --version` runs as the image's default user,
  5. tmux, nvim and the pyte module are there for terminal tabs.

Standard library only. Needs docker; the container uses the host's network
(as it does on the Pi), so the ports are on 127.0.0.1.
"""
import socket
import subprocess
import sys
import time
import uuid

STOP_LIMIT = 20  # seconds; compose's stop_grace_period


def sh(*cmd, check=True):
    return subprocess.run(cmd, capture_output=True, text=True, check=check)


def free_port():
    with socket.socket() as s:
        s.bind(("127.0.0.1", 0))
        return s.getsockname()[1]


def connect(port, timeout=20):
    end = time.monotonic() + timeout
    while True:
        try:
            return socket.create_connection(("127.0.0.1", port), timeout=2)
        except OSError:
            if time.monotonic() > end:
                raise
            time.sleep(0.5)


def read_until(sock, word, timeout):
    data, end = b"", time.monotonic() + timeout
    sock.settimeout(1)
    while time.monotonic() < end and word not in data.lower():
        try:
            chunk = sock.recv(4096)
        except socket.timeout:
            continue
        except OSError:  # a refused caller is closed on at once
            break
        if not chunk:
            break
        data += chunk
    return data


def start(image, port, allow):
    name = "claude30-smoke-" + uuid.uuid4().hex[:8]
    sh("docker", "run", "-d", "--name", name, "--network", "host", "--init", image,
       "--demo", "--baud", "0", "--listen", f"127.0.0.1:{port}", "--allow", allow)
    return name


def main(image):
    failures = []

    def check(ok, what):
        print(("ok   " if ok else "FAIL ") + what)
        if not ok:
            failures.append(what)

    out = sh("docker", "run", "--rm", "--entrypoint", "claude", image, "--version", check=False)
    check(out.returncode == 0 and out.stdout.strip(), f"claude --version: {out.stdout.strip() or out.stderr.strip()}")

    out = sh("docker", "run", "--rm", "--entrypoint", "sh", image, "-c",
             "tmux -V && nvim --version | head -n 1 && python -c 'import pyte'", check=False)
    check(out.returncode == 0, f"terminal tab tools: {out.stdout.strip().replace(chr(10), '; ') or out.stderr.strip()}")

    port = free_port()
    name = start(image, port, "127.0.0.1")
    try:
        sock = connect(port)
        sock.sendall(b"\r")
        check(b"demo" in read_until(sock, b"demo", 15), "a demo call gets the demo banner")
        t0 = time.monotonic()
        r = sh("docker", "stop", name, check=False)
        took = time.monotonic() - t0
        code = sh("docker", "inspect", "-f", "{{.State.ExitCode}}", name).stdout.strip()
        check(r.returncode == 0 and took < STOP_LIMIT and code == "0",
              f"docker stop with a live call: {took:.1f}s, exit code {code}")
        sock.close()
    finally:
        sh("docker", "rm", "-f", name, check=False)

    port = free_port()
    name = start(image, port, "10.255.255.1")
    try:
        sock = connect(port)
        try:
            sock.sendall(b"\r")
        except OSError:
            pass
        check(read_until(sock, b"demo", 5) == b"", "a caller outside --allow gets nothing")
        sock.close()
    finally:
        sh("docker", "rm", "-f", name, check=False)

    return 1 if failures else 0


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    sys.exit(main(sys.argv[1]))
