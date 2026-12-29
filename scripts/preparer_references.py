"""genere les références de décision depuis le modèle SVM local"""

import json
import struct
import zlib
from pathlib import Path
import joblib
import numpy as np

here = Path(__file__).resolve().parent
root = here.parent
dest = root / ".local/references"
dest.mkdir(exist_ok=True)
model = root / "models/svm/final_v1"
import sys
import zipfile
import csv

sys.path[:0] = [str(root / "simulateur"), str(root / "machine_learning")]
import simulator as sim
from extract_features import features


def check(ok, why):
    if not ok:
        raise ValueError(why)


s = json.loads((model / "schema.json").read_text())
keys = [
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
]
labels = ["horizontal-misalignment", "imbalance", "normal", "underhang", "vertical-misalignment"]
check(
    s["classes"] == labels and s["features"] == [f"ax{i}_{k}" for i in range(1, 7) for k in keys],
    "Ordre du schéma incompatible",
)
check(
    s["format"] == 701 and s["windows"] == 21570 and s["C"] == 10 and s["gamma"] == 1 / 72,
    "Modèle inattendu",
)
sources = {}
for label in labels:
    path = root / "data" / (label + ".zip")
    with zipfile.ZipFile(path) as z:
        sources[label] = sorted(
            (float(Path(n).stem), n) for n in z.namelist() if n.lower().endswith(".csv")
        )
common = set.intersection(*[{v for v, n in rows} for rows in sources.values()])
check(common, "Aucune vitesse commune")
speed = min(common, key=lambda v: (abs(v - 29.4912), v))
print(f"Vitesse commune : {speed} Hz")
refs, truth, manifest = [], [], []
raw = bytearray()
for i, label in enumerate(labels):
    name = next(n for v, n in sources[label] if v == speed)
    signals, _, clipped = sim.load(root / "data" / (label + ".zip"), name)
    check(signals.shape == (15, 4096, 6), "Dimensions incorrectes")
    print(label, name, "| 15 fenêtres | écrêtages", clipped, flush=True)
    for w, x in enumerate(signals):
        for b, block in enumerate(x.reshape(128, 32, 6)):
            raw.extend(sim.encode(i + 1, w, b, block.tobytes()))
        r = features(x.astype(np.float64) / 2048.0)
        vals = [r[c] for c in s["features"]]
        raw.extend(struct.pack("<72d", *vals))
        refs.append(vals)
        truth.append(i)
        manifest.append([label, name, speed, w])
check(len(raw) == 4075200 and np.isfinite(refs).all(), "Références invalides")

pipe = joblib.load(model / "svm.joblib")
check(pipe.classes_.tolist() == labels, "Classes Python incompatibles")
expected = [labels.index(y) for y in pipe.predict(np.array(refs))]
binary = (model / "svm.bin").read_bytes()
check(len(binary) == 1272 + 608 * s["supports"], "Taille de svm.bin incorrecte")
for name, buf in [("svm.bin", binary), ("essai.bin", raw)]:
    (dest / name).write_bytes(buf)
(dest / "refs.hpp").write_text(
    "constexpr unsigned expected[75]={" + ",".join(map(str, expected)) + "};\n"
    f"constexpr unsigned model_crc={zlib.crc32(binary)}u, data_crc={zlib.crc32(raw)}u;\n"
    f"constexpr unsigned nsv={s['supports']};\n"
)
with (dest / "sources.csv").open("w", newline="", encoding="utf-8") as f:
    writer = csv.writer(f)
    writer.writerow(["label", "member", "speed_hz", "window", "prediction_python"])
    for row, p in zip(manifest, expected):
        writer.writerow(row + [labels[p]])
print("5 classes | 75 fenêtres | 5 400 indicateurs |", s["supports"], "supports")
print("Python et étiquettes MAFAULDA :", sum(a == b for a, b in zip(truth, expected)), "/ 75")
