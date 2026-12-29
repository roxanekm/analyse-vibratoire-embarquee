"""Étude élargie MAFAULDA"""

import csv
import hashlib
import json
import sqlite3
import time
from pathlib import Path
from zipfile import ZipFile

import numpy as np
import scipy
import sklearn
from sklearn.linear_model import LogisticRegression
from sklearn.metrics import accuracy_score, confusion_matrix, f1_score
from sklearn.model_selection import StratifiedGroupKFold
from sklearn.pipeline import make_pipeline
from sklearn.preprocessing import StandardScaler
from sklearn.svm import SVC
from threadpoolctl import threadpool_limits

import extract_features as ef

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "results" / "extended"
EXPECTED = dict(
    normal=49,
    imbalance=333,
    underhang=558,
    **{"horizontal-misalignment": 197, "vertical-misalignment": 301},
)
PILOT = {
    19.6608,
    20.2752,
    21.7088,
    23.552,
    25.6,
    29.4912,
    33.5872,
    37.6832,
    40.3456,
    42.3936,
    44.6464,
    47.7184,
    49.5616,
    51.8144,
    61.44,
}


def save(name, rows):
    path = OUT / (name + ".csv")
    tmp = path.with_suffix(".csv.part")
    with tmp.open("w", encoding="utf-8", newline="") as f:
        writer = csv.DictWriter(f, fieldnames=list(rows[0]))
        writer.writeheader()
        writer.writerows(rows)
    tmp.replace(path)


def inventory():
    records = []
    for label in ef.LABELS:
        path = ROOT / "data" / (label + ".zip")
        if not path.is_file():
            raise FileNotFoundError(f"Archive ou lien WSL inaccessible: {path}")
        with ZipFile(path) as archive:
            files = [f for f in archive.infolist() if f.filename.lower().endswith(".csv")]
            if len(files) != EXPECTED[label] or len({f.filename for f in files}) != len(files):
                raise ValueError(f"{path.name} : {len(files)} CSV, inventaire inattendu")
            for f in sorted(files, key=lambda x: x.header_offset):
                speed = float(Path(f.filename).stem)
                if not 0 < speed < 100:
                    raise ValueError(f"Vitesse inattendue: {f.filename}")
                records.append(
                    dict(
                        label=label,
                        speed_hz=speed,
                        file_id=label + "/" + f.filename,
                        crc=f.CRC,
                        size=f.file_size,
                    )
                )
    if sum(r["speed_hz"] in PILOT for r in records) != 141:
        raise ValueError("Les 15 vitesses du pilote ne correspondent pas aux 141 fichiers")
    return records


def assign_folds(records):
    fresh = [r for r in records if r["speed_hz"] not in PILOT]
    y = np.array([r["label"] for r in fresh])
    bands = np.array([int(r["speed_hz"]) for r in fresh])
    for seed in range(42, 142):
        cv = StratifiedGroupKFold(5, shuffle=True, random_state=seed)
        splits = list(cv.split(bands, y, bands))
        if all(set(y[test]) == set(ef.LABELS) for _, test in splits):
            break
    else:
        raise ValueError("Impossible de répartir les cinq classes entre les groupes")
    mapping = {g: k for k, (_, test) in enumerate(splits, 1) for g in bands[test]}
    for r in records:
        r["pilot"] = int(r["speed_hz"] in PILOT)
        r["band_hz"] = int(r["speed_hz"])
        r["excluded_fold"] = mapping.get(r["band_hz"], 0)
    return seed


def extract(records, db):
    db.execute("CREATE TABLE IF NOT EXISTS cache (key TEXT PRIMARY KEY, payload TEXT)")
    source = hashlib.sha256(Path(ef.__file__).read_bytes()).hexdigest()
    version = (source, np.__version__, scipy.__version__)
    rows = []
    reused = done = 0
    start = time.monotonic()
    for label in ef.LABELS:
        with ZipFile(ROOT / "data" / (label + ".zip")) as archive:
            for r in records:
                if label != r["label"]:
                    continue
                name = r["file_id"].split("/", 1)[1]
                key = json.dumps([version, r["file_id"], r["crc"], r["size"]])
                cached = db.execute("SELECT payload FROM cache WHERE key=?", (key,)).fetchone()
                if cached:
                    part = json.loads(cached[0])
                    reused += 1
                else:
                    try:
                        with archive.open(name) as f:
                            raw = np.loadtxt(f, delimiter=",", comments=None)
                        part = [
                            dict(window=k, clipped_samples=c, **metrics)
                            for k, c, metrics in ef.windows(raw)
                        ]
                        if len(part) != 15 or any(len(w) != 74 for w in part):
                            raise ValueError("Dimensions des caractéristiques inattendues")
                        with db:
                            db.execute(
                                "INSERT OR REPLACE INTO cache VALUES (?,?)",
                                (key, json.dumps(part, allow_nan=False)),
                            )
                    except Exception as e:
                        raise RuntimeError(f"Erreur pendant la lecture de {name} : {e}") from e
                rows.extend(dict(**r, **w) for w in part)
                done += 1
                if done == 1 or done % 20 == 0 or done == len(records):
                    print(
                        f"[{done}/{len(records)}] {label} | cache {reused} | "
                        f"{time.monotonic() - start:.0f} s",
                        flush=True,
                    )
    save("features_all", rows)
    print(f"{len(rows)} fenêtres | {sum(r['clipped_samples'] for r in rows)} valeurs écrêtées")
    return rows


def scores(y, p):
    mask = y == "normal"
    fa = int(np.sum(mask & (p != "normal")))
    missed = int(np.sum(~mask & (p == "normal")))
    return dict(
        accuracy_pct=100 * accuracy_score(y, p),
        f1_macro_pct=100 * f1_score(y, p, labels=list(ef.LABELS), average="macro", zero_division=0),
        false_alarm_pct=100 * fa / int(mask.sum()),
        false_alarms=fa,
        normal_windows=int(mask.sum()),
        missed_faults=missed,
        fault_windows=int((~mask).sum()),
        windows=len(y),
    )


def evaluate(rows):
    columns = [k for k in rows[0] if k.startswith("ax")]
    X = np.asarray([[r[k] for k in columns] for r in rows], dtype=float)
    if X.shape != (len(rows), 72) or not np.isfinite(X).all():
        raise ValueError("Indicateurs invalides")
    y = np.array([r["label"] for r in rows])
    fold = np.array([r["excluded_fold"] for r in rows])
    fresh = np.array([not r["pilot"] for r in rows])
    bands = np.array([r["band_hz"] for r in rows])
    ids = np.array([r["file_id"] for r in rows])
    predictions = [
        {k: r[k] for k in ("label", "file_id", "speed_hz", "window", "excluded_fold")}
        for r in rows
        if not r["pilot"]
    ]
    summary, details, matrices = [], [], []
    for name, est in [
        ("Logistique", LogisticRegression(class_weight="balanced", max_iter=2000)),
        ("SVM_RBF", SVC(class_weight="balanced", cache_size=128)),
    ]:
        pred = np.full(y.shape, "", dtype=y.dtype)
        for k in range(1, 6):
            train = fold != k
            test = (fold == k) & fresh
            if set(ids[train]) & set(ids[test]) or set(bands[train]) & set(bands[test]):
                raise RuntimeError("Recouvrement entre apprentissage et test")
            print(f"{name} {k}/5 | {train.sum()} apprentissage, {test.sum()} test", flush=True)
            model = make_pipeline(StandardScaler(), sklearn.base.clone(est))
            model.fit(X[train], y[train])
            pred[test] = model.predict(X[test])
            details.append(dict(model=name, fold=k, **scores(y[test], pred[test])))
        if np.any(pred[fresh] == "") or np.any(pred[~fresh] != ""):
            raise RuntimeError("Répartition des prédictions incorrecte")
        for r, v in zip(predictions, pred[fresh]):
            r[name] = v
        summary.append(dict(model=name, **scores(y[fresh], pred[fresh])))
        cm = confusion_matrix(y[fresh], pred[fresh], labels=list(ef.LABELS))
        for actual, counts in zip(ef.LABELS, cm):
            matrices.append(dict(model=name, actual=actual, **dict(zip(ef.LABELS, counts))))
    for filename, table in [
        ("scores", summary),
        ("folds", details),
        ("confusion", matrices),
        ("predictions", predictions),
    ]:
        save(filename, table)
    print(f"\nÉvaluation hors pilote : {len(set(ids[fresh]))} fichiers, {fresh.sum()} fenêtres")
    for s in summary:
        print(
            "{model} | exactitude {accuracy_pct:.2f}% | F1 macro {f1_macro_pct:.2f}% | "
            "fausses alertes {false_alarm_pct:.2f}% ({false_alarms}/{normal_windows}) | "
            "défauts manqués {missed_faults}/{fault_windows}".format(**s)
        )
    print("Résultats :", OUT)


def main():
    records = inventory()
    seed = assign_folds(records)
    OUT.mkdir(parents=True, exist_ok=True)
    save("manifest", records)
    print(f"{len(records)} fichiers | 5 plis par bandes de 1 Hz | graine {seed}", flush=True)
    db = sqlite3.connect(OUT / "cache.sqlite")
    try:
        rows = extract(records, db)
    finally:
        db.close()
    with threadpool_limits(limits=1):
        evaluate(rows)


if __name__ == "__main__":
    try:
        main()
    except KeyboardInterrupt:
        raise SystemExit("Interruption. Relancer la même commande pour réutiliser le cache")
