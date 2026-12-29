"""MAFAULDA"""

import csv
from pathlib import Path
from zipfile import ZipFile

import numpy as np
from scipy.signal import resample_poly

ROOT = Path(__file__).resolve().parents[1]
LABELS = ("normal", "imbalance", "horizontal-misalignment", "vertical-misalignment", "underhang")
FS, N = 12800, 4096
FREQ = np.fft.rfftfreq(N, 1 / FS)
HANN = np.hanning(N)[:, None]
BANDS = (0, 100, 500, 1500, 3000, 6400)


def inventory():
    entries = {}
    for label in LABELS:
        path = ROOT / "data" / (label + ".zip")
        with ZipFile(path) as archive:
            entries[label] = [
                (float(Path(f).stem), f) for f in archive.namelist() if f.lower().endswith(".csv")
            ]
    common = set.intersection(*[{v for v, _ in rows} for rows in entries.values()])
    selected = [
        (label, v, f) for label, rows in entries.items() for v, f in sorted(rows) if v in common
    ]
    print(f"{len(common)} vitesses communes, {len(selected)} fichiers")
    if not selected or len(selected) != len(set(selected)):
        raise ValueError("Sélection vide ou doublon dans les archives")
    return selected


def features(x):
    #RMS et facteur de crête sur données brutes, spectre sur données centrées
    c = x - x.mean(axis=0)
    std = c.std(axis=0)
    if np.any(std == 0):
        raise ValueError("Axe constant")
    u = c / std
    rms = np.sqrt((x * x).mean(axis=0))
    p = abs(np.fft.rfft(c * HANN, axis=0)) ** 2
    p[0] = 0
    p[1:-1] *= 2
    total = p.sum(axis=0)
    if np.any(total == 0):
        raise ValueError("Spectre nul")
    metrics = dict(
        rms=rms,
        std=std,
        kurtosis_excess=(u**4).mean(axis=0) - 3,
        skewness=(u**3).mean(axis=0),
        crest=abs(x).max(axis=0) / rms,
        peak_to_peak=np.ptp(x, axis=0),
        dominant_hz=FREQ[p.argmax(axis=0)],
    )
    for lo, hi in zip(BANDS, BANDS[1:]):
        mask = (FREQ >= lo) & ((FREQ < hi) | (hi == FS // 2))
        metrics[f"energy_fraction_{lo}_{hi}"] = p[mask].sum(axis=0) / total
    if not np.isfinite(list(metrics.values())).all():
        raise ValueError("Indicateur non fini")
    return {f"ax{i + 1}_{key}": values[i] for i in range(6) for key, values in metrics.items()}


def windows(raw):
    if raw.shape != (250000, 8) or not np.isfinite(raw).all():
        raise ValueError(f"CSV invalide, dimensions {raw.shape} ou valeur non finie")
    #50 000 Hz nominaux pour 12 800 Hz avec filtre anti-repliement
    y = resample_poly(raw[:, 1:7], 32, 125, axis=0)
    #Simulation int16 avec facteur2048
    q = np.rint(y * 2048)
    for k in range(len(q) // N):
        block = q[k * N : (k + 1) * N]
        clipped = int(((block < -32768) | (block > 32767)).sum())
        x = block.clip(-32768, 32767).astype(np.int16) / 2048.0
        yield k, clipped, features(x)


def main():
    files = inventory()
    out = ROOT / "results" / "features.csv"
    out.parent.mkdir(exist_ok=True)
    tmp = out.with_suffix(".csv.part")
    count = saturated = 0
    writer = None
    with tmp.open("w", newline="", encoding="utf-8") as stream:
        for i, (label, speed, name) in enumerate(files, 1):
            print(f"[{i}/{len(files)}] {name}", flush=True)
            with ZipFile(ROOT / "data" / (label + ".zip")) as z, z.open(name) as f:
                raw = np.loadtxt(f, delimiter=",", comments=None)
            for k, clipped, metrics in windows(raw):
                row = dict(
                    label=label,
                    speed_hz=speed,
                    file_id=f"{label}/{name}",
                    window=k,
                    clipped_samples=clipped,
                    **metrics,
                )
                if writer is None:
                    writer = csv.DictWriter(stream, fieldnames=list(row))
                    writer.writeheader()
                writer.writerow(row)
                count += 1
                saturated += clipped
    tmp.replace(out)
    print(f"{count} fenêtres, {len(metrics)} indicateurs par fenêtre")
    print(f"Valeurs écrêtées sur les fenêtres conservées : {saturated}")
    print(out)


if __name__ == "__main__":
    main()
