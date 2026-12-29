import os
import pty
import struct
import zlib
import subprocess
import tempfile
import threading
import select
import time
from pathlib import Path

N = int(os.getenv("TEST_N", "75"))
tests = Path(__file__).resolve().parent
src = tests.parents[1] / "application/cortex_a7"
import sys

sys.path.insert(0, str(src))
with tempfile.TemporaryDirectory() as d:
    os.chdir(d)
    m, s = pty.openpty()
    os.symlink(os.ttyname(s), "tty")
    for k, v in [("state", "running"), ("firmware", "moteur_optimisation.elf"), ("tainted", "0")]:
        Path(k).write_text(v)
    model = (
        struct.pack("<III", 701, 1, 21570)
        + bytes(576)
        + struct.pack("<72d", *([1] * 72))
        + struct.pack("<10d", *([1] * 10))
        + struct.pack("<d5I", 1 / 72, 1, 0, 0, 0, 0)
        + bytes(608)
    )

    def frame(w, b):
        f = struct.pack(
            "<2sBBIIHHIBBHHHHH",
            b"AV",
            1,
            1,
            w // 15 + 1,
            w % 15,
            b,
            128,
            12800,
            6,
            1,
            32,
            2048,
            384,
            0,
            0,
        ) + bytes(384)
        return f + struct.pack("<I", zlib.crc32(f))

    data = b"".join(b"".join(frame(w, b) for b in range(128)) + bytes(576) for w in range(75))
    Path("svm.bin").write_bytes(model)
    from prepare import prepare

    Path("essai.bin").write_bytes(data)
    prepare("essai.bin", Path("."))
    Path("essai.bin").unlink()
    Path("refs.hpp").write_text(
        "constexpr unsigned expected[75]={}, nsv=1, model_crc=%du, data_crc=%du;"
        % (zlib.crc32(model), zlib.crc32(data))
    )
    subprocess.run(
        [
            "g++",
            f"-DNB_FENETRES={N}",
            "-std=c++17",
            "-O2",
            "-Wall",
            str(tests / "test_screen.cpp"),
            "-o",
            "screen",
        ],
        check=True,
    )
    subprocess.run(
        [
            "g++",
            f"-DNB_FENETRES={N}",
            "-DTEST_PC",
            "-std=c++17",
            "-O2",
            "-Wall",
            "-I.",
            str(src / "supervise.cpp"),
            "-o",
            "app",
        ],
        check=True,
    )
    subprocess.run(["./app", "--check"], check=True)

    def peer():
        sid = pos = 0
        while True:
            try:
                f = b""
                while len(f) < 420:
                    f += os.read(m, 420 - len(f))
                session, window, block = struct.unpack_from("<IIH", f, 4)
                if sid != session:
                    sid, pos = session, 0
                assert (window, block) == divmod(pos, 128)
                assert zlib.crc32(f[:416]) == int.from_bytes(f[416:], "little")
                pos += 1
                if f[12] == 127:
                    f = f[:3] + b"M" + f[4:320] + struct.pack("<4I", 1000000, 1, 1, 2) + bytes(80)
                    f += struct.pack("<I", zlib.crc32(f))
                os.write(m, f)
            except OSError:
                return

    threading.Thread(target=peer, daemon=True).start()
    import csv
    import socket

    def trial(corrupt=False, gap=False, progress=False):
        with socket.socket() as sock:
            sock.bind(("127.0.0.1", 0))
            address = sock.getsockname()
        before = set(Path("logs").glob("session-*"))
        p = subprocess.Popen(
            ["./app", "./screen", address[0], str(address[1])], stderr=subprocess.PIPE
        )
        try:
            assert select.select([p.stderr], [], [], 5)[0]
            line = p.stderr.readline()
            assert b"En " in line, line
            payload = bytearray(Path("multi.av").read_bytes())
            if N <= 75:
                payload = payload[: N * 53760]
            if corrupt:
                payload[(24 * 128 + 42) * 420 + 70] ^= 1
            with socket.create_connection(address, timeout=300) as conn:
                if progress:
                    cut = 34 * 128 * 420
                    conn.sendall(payload[:cut])
                    time.sleep(1.65)
                    for j in range(8):
                        conn.sendall(payload[cut : cut + 16 * 420])
                        cut += 16 * 420
                        time.sleep(0.19)
                    payload = payload[cut:]
                if gap:
                    cut = (30 * 128 + 2) * 420 + 17
                    conn.sendall(payload[:cut])
                    time.sleep(7)
                    payload = payload[cut:]
                if N > 75:
                    for _ in range(N // 75):
                        conn.sendall(payload)
                    conn.sendall(payload[: (N % 75) * 53760])
                else:
                    for i in range(0, len(payload), 997):
                        conn.sendall(payload[i : i + 997])
                conn.shutdown(socket.SHUT_WR)
            _, err = p.communicate(timeout=300)
            assert p.returncode == int(corrupt or gap), err
            print(err.decode(), flush=True)
            (folder,) = set(Path("logs").glob("session-*")) - before
            subprocess.run(["python3", str(tests / "verifier.py"), str(folder), str(N)], check=True)
            rows = [
                r
                for part in sorted(folder.glob("part-*.csv"))
                for r in csv.DictReader(part.open(), delimiter=";")
            ]
            assert [r["fenetre"] for r in rows if r["statut"] == "rejet"] == (
                ["25"] if corrupt else ["31"] if gap else []
            )
            assert sum(r["statut"] == "decision" for r in rows) == N - int(corrupt or gap)
        finally:
            if p.poll() is None:
                p.kill()
                p.wait()

    trial()
    if N != 75:
        print("Test étendu OK", N)
        raise SystemExit(0)
    trial(True)
    trial(gap=True)
    trial(progress=True)
    print("TCP local et M4 simulé: 4 essais réussis")
