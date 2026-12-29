import os
import pty
import struct
import zlib
import subprocess
import tempfile
import threading
import select
from pathlib import Path

N = 75
if not __debug__:
    raise SystemExit("Exécuter sans -O")
src = Path(__file__).resolve().parents[2] / "application/cortex_a7"
import csv
import socket
import hashlib

for filename in ("worker.cpp", "supervise.cpp", "port.hpp", "main.cpp"):
    print(filename, hashlib.sha256((src / filename).read_bytes()).hexdigest())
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
    import sys

    sys.path.insert(0, str(src))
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
            str(Path(__file__).resolve().with_name("test_screen.cpp")),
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
    ancienne_injectee = False

    def peer():
        global ancienne_injectee
        old = None
        while True:
            try:
                f = b""
                while len(f) < 420:
                    f += os.read(m, 420 - len(f))
                window, block = struct.unpack_from("<IH", f, 8)
                if mode == "silence" and window == 4 and block == 42:
                    continue
                if block == 127:
                    f = f[:3] + b"M" + f[4:320] + struct.pack("<4I", 1000000, 1, 1, 2) + bytes(80)
                    f += struct.pack("<I", zlib.crc32(f))
                    if mode == "ancienne" and window == 4 and not ancienne_injectee:
                        f = old
                        ancienne_injectee = True
                    old = f
                os.write(m, f)
            except OSError:
                return

    threading.Thread(target=peer, daemon=True).start()

    def trial(mode):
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
            if mode in ("version", "frequence", "longueur", "crc"):
                pos = (24 * 128 + 42) * 420
                payload[pos + dict(version=2, frequence=16, longueur=26, crc=70)[mode]] ^= 1
                if mode != "crc":
                    struct.pack_into("<I", payload, pos + 416, zlib.crc32(payload[pos : pos + 416]))
            if mode == "silence":
                payload = payload[: 5 * 128 * 420]
            with socket.create_connection(address, timeout=20) as conn:
                conn.sendall(payload)
                conn.shutdown(socket.SHUT_WR)
            _, err = p.communicate(timeout=25)
            (folder,) = set(Path("logs").glob("session-*")) - before
            rows = [
                r
                for part in sorted(folder.glob("part-*.csv"))
                for r in csv.DictReader(part.open(), delimiter=";")
                if r["fenetre"]
            ]
            expected = 5 if mode == "silence" else 75
            assert [int(r["fenetre"]) for r in rows] == list(range(1, expected + 1)), err
            bad = [
                (int(r["fenetre"]), r["statut"], r["motif"])
                for r in rows
                if r["statut"] != "decision"
            ]
            if mode == "silence":
                assert p.returncode == 75 and bad == [(5, "interruption", "RPMsg")], (
                    p.returncode,
                    bad,
                    err,
                )
            elif mode == "nominal":
                assert p.returncode == 0 and not bad, err
            else:
                reason = {"ancienne": "sequence_M4", "crc": "CRC_source"}.get(
                    mode, "entete_sequence"
                )
                assert p.returncode == 1 and bad == [
                    (5 if mode == "ancienne" else 25, "rejet", reason)
                ], (p.returncode, bad, err)
            assert all(bool(r["classe"]) == (r["statut"] == "decision") for r in rows)
            print(mode, "OK", len(rows) - len(bad), "décisions", bad, flush=True)
        finally:
            if p.poll() is None:
                p.kill()
                p.wait()

    for mode in ("crc", "version", "frequence", "longueur", "ancienne", "silence", "nominal"):
        trial(mode)
    print("7/7 essais PC réussis, M4 et écran simulés")
