from pathlib import Path
import struct
import sys
import zlib
import numpy as np

root = next(
    p
    for p in Path(__file__).resolve().parents
    if (p / "machine_learning/extract_features.py").is_file()
)
sys.path.insert(0, str(root / "machine_learning"))
from extract_features import features

keys = (
    "rms",
    "std",
    "kurtosis_excess",
    "skewness",
    "crest",
    "peak_to_peak",
    "dominant_hz",
    "energy_fraction_0_100",
    "energy_fraction_100_500",
    "energy_fraction_500_1500",
    "energy_fraction_1500_3000",
    "energy_fraction_3000_6400",
)
with open("build/essai.bin", "wb") as out:
    for name, sid, n in [("rampe_1.av", 1, 3), ("mafaulda_2.av", 2, 15)]:
        data = (root / "simulateur/output" / name).read_bytes()
        if len(data) != n * 128 * 420:
            raise ValueError(name)
        for w in range(n):
            raw = bytearray()
            for b in range(128):
                i = (w * 128 + b) * 420
                f = data[i : i + 420]
                h = struct.pack(
                    "<2sBBIIHHIBBHHHHH",
                    b"AV",
                    1,
                    1,
                    sid,
                    w,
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
                )
                if f[:32] != h or zlib.crc32(f[:416]) != int.from_bytes(f[416:], "little"):
                    raise ValueError((name, w, b))
                out.write(f)
                raw.extend(f[32:416])
            ref = features(np.frombuffer(raw, "<i2").reshape(4096, 6) / 2048.0)
            out.write(struct.pack("<72d", *(ref[f"ax{a}_{k}"] for a in range(1, 7) for k in keys)))
        print(name, n, "fenêtres,", n * 72, "références Python")
