from pathlib import Path
import ctypes as ct
import sys
import struct
import zlib
import numpy as np

here = Path(__file__).resolve().parent
root = next(
    (d for d in here.parents if (d / "machine_learning/extract_features.py").exists()), None
)
if not root:
    raise SystemExit(
        "Racine introuvable. Vérifier la présence de machine_learning/extract_features.py."
    )
sys.path.insert(0, str(root / "machine_learning"))
from extract_features import features

keys = ("rms", "std", "kurtosis_excess", "skewness", "crest", "peak_to_peak")
fn = ct.CDLL(str(here / "build/temporel.so")).av_temporel
fn.argtypes = [ct.c_void_p, ct.c_void_p]
fn.restype = ct.c_int


def compare(x, label, invalid=0):
    x = np.ascontiguousarray(x, dtype=np.int16)
    if x.shape != (4096, 6):
        raise ValueError(label)
    y = np.full((6, 6), np.nan, dtype=np.float32)
    rc = fn(x.ctypes.data, y.ctypes.data)
    if rc != invalid:
        raise ValueError(f"{label} retour {rc}, attendu {invalid}")
    if invalid:
        if not np.isnan(y).all():
            raise ValueError("sortie partielle")
        return
    ref = features(x.astype(np.float64) / 2048)
    expected = np.array([[ref[f"ax{a}_{k}"] for k in keys] for a in range(1, 7)])
    delta = np.abs(y - expected)
    ratio = delta / (1.0e-5 + 1.0e-3 * np.abs(expected))
    if not np.all(ratio <= 1):
        a, j = np.unravel_index(ratio.argmax(), ratio.shape)
        raise ValueError(f"{label} axe {a + 1} {keys[j]} : C={y[a, j]}, Python={expected[a, j]}")
    return ratio.max()


def capture(name, session, count):
    data = (root / "simulateur/output" / name).read_bytes()
    if len(data) != count * 128 * 420:
        raise ValueError(f"{name} taille incorrecte")
    worst = 0.0
    for w in range(count):
        raw = bytearray()
        for b in range(128):
            off = (w * 128 + b) * 420
            frame = data[off : off + 420]
            header = struct.pack(
                "<2sBBIIHHIBBHHHHH",
                b"AV",
                1,
                1,
                session,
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
            if frame[:32] != header or zlib.crc32(frame[:416]) != int.from_bytes(
                frame[416:], "little"
            ):
                raise ValueError(f"{name} fenêtre {w}, bloc {b} invalide")
            raw.extend(frame[32:416])
        worst = max(
            worst, compare(np.frombuffer(raw, "<i2").reshape(4096, 6), f"{name} fenêtre {w}")
        )
    print(
        f"{name} | {count} fenêtres | {count * 36}/{count * 36} conformes | écart maximal en % de la tolérance : {100 * worst:.4f} %"
    )


capture("rampe_1.av", 1, 3)
capture("mafaulda_2.av", 2, 15)
t = np.arange(4096)[:, None]
sine = np.rint(20000 * np.sin(2 * np.pi * t * np.arange(1, 7) / 4096)).astype(np.int16)
compare(sine, "sinusoïdes")
pulse = np.zeros_like(sine)
pulse[7, :] = -32768
compare(pulse, "impulsion")
offset = np.full_like(sine, 32767)
offset[::2, :] = 32766
compare(offset, "fort décalage")
for i, v in [(0, 0), (5, 711)]:
    bad = sine.copy()
    bad[:, i] = v
    compare(bad, "axe constant", i + 1)
print("OK | sinusoïdes, impulsion, fort décalage, axe nul et axe constant")
