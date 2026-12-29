import argparse
import json
import socket
import struct
import subprocess
import tempfile
import zipfile
import zlib
from pathlib import Path

import numpy as np
from scipy.signal import resample_poly

ROOT = Path(__file__).resolve().parent
HEADER = struct.Struct("<2sBBIIHHIBBHHHHH")
CRC = struct.Struct("<I")
FRAME = 420


def encode(session, window, block, payload):
    if not session or len(payload) != 384 or not 0 <= block < 128:
        raise ValueError("Champs invalides")
    head = HEADER.pack(b"AV", 1, 1, session, window, block, 128, 12800, 6, 1, 32, 2048, 384, 0, 0)
    body = head + payload
    return body + CRC.pack(zlib.crc32(body))


class Decoder:
    """récepteur strict du banc PC,arrêt au premier écart"""

    def __init__(self, session):
        self.session = session
        self.buf = bytearray()
        self.count = 0

    def feed(self, chunk):
        self.buf.extend(chunk)
        out = []
        while len(self.buf) >= HEADER.size:
            fields = HEADER.unpack_from(self.buf)
            if fields[12] != 384:
                raise ValueError("Longueur invalide")
            if len(self.buf) < FRAME:
                break
            frame = bytes(self.buf[:FRAME])
            del self.buf[:FRAME]
            if zlib.crc32(frame[:-4]) != CRC.unpack_from(frame, 416)[0]:
                raise ValueError("CRC incorrect")
            if fields[:4] != (b"AV", 1, 1, self.session) or fields[6:] != (
                128,
                12800,
                6,
                1,
                32,
                2048,
                384,
                0,
                0,
            ):
                raise ValueError("En-tête incompatible")
            if fields[4:6] != divmod(self.count, 128):
                raise ValueError(f"Séquence incorrecte au bloc global {self.count}")
            self.count += 1
            out.append(frame[32:416])
        return out

    def finish(self, expected):
        if self.buf or self.count != expected:
            raise ValueError("Flux incomplet")


def ramp(window):
    t = np.arange(4096, dtype=np.int64)[:, None] + window * 4096
    return ((t + 4093 * np.arange(6)) % 65536 - 32768).astype("<i2")


def load(path, member):
    if path.suffix.lower() == ".zip":
        with zipfile.ZipFile(path) as z:
            if not member:
                member = next((f for f in sorted(z.namelist()) if f.lower().endswith(".csv")), None)
            if not member:
                raise ValueError("Aucun CSV")
            with z.open(member) as f:
                raw = np.loadtxt(f, delimiter=",")
    else:
        if member:
            raise ValueError("--member exige une archive ZIP")
        raw = np.loadtxt(path, delimiter=",")
    if raw.shape != (250000, 8) or not np.isfinite(raw).all():
        raise ValueError("CSV attendu : 250000 lignes, 8 valeurs finies par ligne")
    q = np.rint(resample_poly(raw[:, 1:7], 32, 125, axis=0) * 2048)
    used = q[: 15 * 4096]
    clipped = int(np.count_nonzero((used < -32768) | (used > 32767)))
    return used.clip(-32768, 32767).astype("<i2").reshape(15, 4096, 6), member, clipped


def local_test(path, session, windows, signals):
    decoder = Decoder(session)
    with socket.socket() as server, tempfile.TemporaryFile() as output:
        server.bind(("127.0.0.1", 0))
        server.listen(1)
        server.settimeout(5)
        cmd = [str(ROOT / "replay"), str(path), "127.0.0.1", str(server.getsockname()[1])]
        with subprocess.Popen(cmd, stdout=output) as sender:
            conn, _ = server.accept()
            with conn:
                conn.settimeout(5)
                idx = 0
                while True:
                    data = conn.recv(997)
                    if not data:
                        break
                    for block in decoder.feed(data):
                        w, b = divmod(idx, 128)
                        if b == 0:
                            ref = ramp(w) if signals is None else signals[w]
                        if block != ref[32 * b : 32 * (b + 1)].tobytes():
                            raise ValueError(f"Écart fenêtre {w}, bloc {b}")
                        idx += 1
            if sender.wait(timeout=5):
                raise RuntimeError("Échec du simulateur C++")
        output.seek(0)
        print(output.read().decode().strip())
    decoder.finish(128 * windows)
    print(f"TCP local OK | {windows} fenêtres | {decoder.count} trames | 0 écart")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source", type=Path, help="CSV ou ZIP MAFAULDA")
    parser.add_argument("--member", help="Chemin exact du CSV dans le ZIP")
    parser.add_argument(
        "--windows", type=int, help="Nombre de fenêtres, par défaut 3 ou 15 avec un CSV"
    )
    parser.add_argument("--session", type=int, default=1)
    parser.add_argument("--out", type=Path, default=ROOT / "output")
    parser.add_argument("--local", action="store_true", help="Relecture TCP sur 127.0.0.1")
    args = parser.parse_args()
    if not 1 <= args.session <= 0xFFFFFFFF or (args.member and not args.source):
        parser.error("Session non valide ou archive manquante")
    signals, member, clipped = None, None, 0
    count = args.windows if args.windows is not None else (15 if args.source else 3)
    if not 1 <= count <= (15 if args.source else 1000):
        parser.error("Nombre de fenêtres hors limites")
    if args.source:
        signals, member, clipped = load(args.source, args.member)
        print("Source :", args.source, member or "", "| écrêtages sur 15 fenêtres :", clipped)
    args.out.mkdir(exist_ok=True, parents=True)
    name = "mafaulda" if args.source else "rampe"
    path = args.out / f"{name}_{args.session}.av"
    with path.open("wb") as stream:
        for w in range(count):
            values = ramp(w) if signals is None else signals[w]
            for b, block in enumerate(values.reshape(128, 32, 6)):
                stream.write(encode(args.session, w, b, block.tobytes()))
    metadata = dict(
        source=str(args.source or name),
        member=member,
        session=args.session,
        windows=count,
        frames=count * 128,
        clipped_full_record=clipped,
        discarded_per_axis=64000 - 4096 * count if args.source else 0,
    )
    path.with_suffix(".json").write_text(json.dumps(metadata, indent=2), encoding="utf-8")
    print(path, "|", path.stat().st_size, "octets", flush=True)
    if args.local:
        local_test(path, args.session, count, signals)


if __name__ == "__main__":
    main()
