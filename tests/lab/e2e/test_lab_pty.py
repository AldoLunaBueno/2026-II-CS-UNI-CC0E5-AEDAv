#!/usr/bin/env python3
"""
Pruebas End-to-End (E2E) headless sobre PTY real para AEDAv Lab (`./main --lab`).
Verifica inicio, navegación con flechas, cambio Lista <-> Herencia, toggles de vista,
ejecución de comandos en consola y salida limpia con Ctrl+D.
"""

import fcntl
import os
import pty
import re
import select
import struct
import subprocess
import sys
import tempfile
import termios
import time

ANSI_RE = re.compile(r"\x1b\[[0-9;?]*[A-Za-z]")


def strip_ansi(data: str) -> str:
    return ANSI_RE.sub("", data)


class PtyLabSession:
    def __init__(self, binary_path: str, workdir: str, cols: int = 132, rows: int = 36):
        self.master_fd, slave_fd = pty.openpty()
        fcntl.ioctl(
            self.master_fd,
            termios.TIOCSWINSZ,
            struct.pack("HHHH", rows, cols, 0, 0),
        )
        env = os.environ.copy()
        env["TERM"] = "xterm-256color"
        self.proc = subprocess.Popen(
            [binary_path, "--lab"],
            stdin=slave_fd,
            stdout=slave_fd,
            stderr=slave_fd,
            cwd=workdir,
            env=env,
            close_fds=True,
        )
        os.close(slave_fd)
        self.raw_output = bytearray()

    def drain(self, wait_s: float = 0.08) -> str:
        deadline = time.monotonic() + wait_s
        chunk = bytearray()
        while True:
            rem = deadline - time.monotonic()
            if rem <= 0:
                break
            r, _, _ = select.select([self.master_fd], [], [], rem)
            if not r:
                break
            try:
                data = os.read(self.master_fd, 65536)
            except OSError:
                break
            if not data:
                break
            chunk.extend(data)
            self.raw_output.extend(data)
            deadline = min(deadline, time.monotonic() + 0.03)
        return chunk.decode("utf-8", errors="replace")

    def wait_for_text(self, needle: str, timeout_s: float = 3.0) -> str:
        deadline = time.monotonic() + timeout_s
        while time.monotonic() < deadline:
            self.drain(0.05)
            plain = strip_ansi(self.raw_output.decode("utf-8", errors="replace"))
            if needle in plain:
                return plain
        raise AssertionError(f"Timeout esperando '{needle}' en PTY.")

    def send(self, payload: bytes) -> None:
        os.write(self.master_fd, payload)
        time.sleep(0.05)

    def close(self) -> int:
        try:
            self.send(b"\x04")  # Ctrl+D
            rc = self.proc.wait(timeout=3.0)
        except subprocess.TimeoutExpired:
            self.proc.kill()
            rc = self.proc.wait(timeout=2.0)
        finally:
            try:
                os.close(self.master_fd)
            except OSError:
                pass
        return rc


def main() -> int:
    binary = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else "./main")
    with tempfile.TemporaryDirectory() as tmpdir:
        sess = PtyLabSession(binary, tmpdir)
        try:
            plain = sess.wait_for_text("Ctrl+D Salir")
            assert "AEDAv Lab" in plain
            assert "Vector<TX>" in plain
            assert "1.Cajas+Cap (H)" in plain

            # Cambiar vista a vertical con tecla '2'
            sess.send(b"2")
            plain = sess.wait_for_text("(●) 2.Índices (V)")
            assert "(●) 2.Índices (V)" in plain

            # Cambiar a modo Árbol de Herencia con 'm'
            sess.send(b"m")
            plain = sess.wait_for_text("Árbol Herencia")
            assert "IterableCore" in plain

            # Bajar en el catálogo con flecha abajo varias veces hasta AVLTree o BPlusTree
            for _ in range(8):
                sess.send(b"\x1b[B")
            sess.drain(0.15)

            # Volver a Lista con 'm' y enfocar consola con ':'
            sess.send(b"m")
            sess.wait_for_text("Estructuras (Lista)")

            # Enfocamos consola y ejecutamos comando
            sess.send(b":")
            sess.send(b"preset\r")
            plain = sess.wait_for_text("Preset restaurado")
            assert "Preset restaurado" in plain

            rc = sess.close()
            assert rc == 0, f"Salida no limpia: {rc}"
        except Exception:
            sess.close()
            raise
    print("[PASS] test_lab_pty")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
