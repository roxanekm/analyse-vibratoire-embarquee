import csv
import json
import hashlib
from collections import Counter
from pathlib import Path
from tempfile import TemporaryDirectory
import joblib
import numpy as np
import sklearn
from sklearn.pipeline import make_pipeline
from sklearn.preprocessing import StandardScaler
from sklearn.svm import SVC
from threadpoolctl import threadpool_limits

SOURCE = Path("results/extended/features_all.csv")
DEST = Path("models/svm/final_v1")
COUNTS = {
    "normal": 735,
    "imbalance": 4995,
    "horizontal-misalignment": 2955,
    "vertical-misalignment": 4515,
    "underhang": 8370,
}
KEYS = [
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
COLS = [f"ax{i}_{k}" for i in range(1, 7) for k in KEYS]
GAMMA = 1 / 72


def check(ok, msg):
    if not ok:
        raise ValueError(msg)


def load():
    n = sum(COUNTS.values())
    x = np.empty((n, 72), dtype=np.float64)
    labels, files, seen = [], {}, set()
    with SOURCE.open(encoding="utf-8-sig", newline="") as f:
        reader = csv.DictReader(f)
        check(
            [c for c in reader.fieldnames if c.startswith("ax")] == COLS,
            "Colonnes ou ordre incompatibles avec les 72 indicateurs du M4",
        )
        for i, r in enumerate(reader):
            check(i < n, "Trop de lignes")
            fid, w, y = r["file_id"], int(r["window"]), r["label"]
            check(
                files.setdefault(fid, y) == y and 0 <= w < 15 and (fid, w) not in seen,
                f"Fenêtre ou classe incohérente : {fid}, {w}",
            )
            seen.add((fid, w))
            x[i] = [float(r[c]) for c in COLS]
            labels.append(y)
    check(Counter(labels) == COUNTS and len(files) == 1438, "Effectifs inattendus")
    check(np.isfinite(x).all(), "Indicateur non fini")
    return x, np.array(labels)


def export(x, y, d):
    pipeline = make_pipeline(
        StandardScaler(),
        SVC(C=10.0, gamma=GAMMA, kernel="rbf", class_weight="balanced", cache_size=128),
    )
    pipeline.fit(x, y)
    scaler, svm = pipeline.steps[0][1], pipeline.steps[1][1]
    check(svm.fit_status_ == 0, "SVM non convergé")
    classes = svm.classes_.tolist()
    joblib.dump(pipeline, d / "svm.joblib")
    ref = np.searchsorted(svm.classes_, pipeline.predict(x)).astype("u1")
    ref.tofile(d / "svm.ref")
    x.astype("<f8", copy=False).tofile(d / "inputs.bin")
    with (d / "svm.bin").open("wb") as f:

        def write(a, kind="<f8"):
            a = np.asarray(a, dtype=kind)
            check(np.isfinite(a).all(), "Paramètre invalide")
            a.tofile(f)

        write([701, 1, len(x)], "<u4")
        write(scaler.mean_)
        write(scaler.scale_)
        write(svm.intercept_)
        write([GAMMA])
        write(svm.n_support_, "<u4")
        write(svm.support_vectors_)
        write(svm.dual_coef_)
    n = int(svm.n_support_.sum())
    size = (d / "svm.bin").stat().st_size
    check(size == 1272 + 608 * n, "Taille du modèle incohérente")
    check(
        (d / "inputs.bin").stat().st_size == len(x) * 72 * 8
        and (d / "svm.ref").stat().st_size == len(x),
        "Références incomplètes",
    )
    schema = dict(
        features=COLS,
        classes=classes,
        windows=len(x),
        sklearn=sklearn.__version__,
        numpy=np.__version__,
        format=701,
        kernel="rbf",
        C=10,
        gamma=GAMMA,
        class_weight="balanced",
        supports=n,
        source_sha256=hashlib.sha256(SOURCE.read_bytes()).hexdigest(),
    )
    (d / "schema.json").write_text(json.dumps(schema, indent=2), encoding="utf-8")
    print("Classes dans l’ordre C++ :", classes)
    print(f"{n} vecteurs supports | svm.bin : {size} octets")


def main():
    if DEST.exists():
        raise SystemExit(f"{DEST} existe déjà. Aucun fichier modifié.")
    x, y = load()
    print(f"{len(x)} fenêtres | 72 indicateurs | 5 classes | C=10 | gamma=1/72", flush=True)
    DEST.parent.mkdir(parents=True, exist_ok=True)
    with TemporaryDirectory(dir=DEST.parent) as tmp, threadpool_limits(limits=1):
        d = Path(tmp) / "export"
        d.mkdir()
        export(x, y, d)
        d.rename(DEST)
    print("Export terminé :", DEST)


if __name__ == "__main__":
    main()
