"""Validation croisée imbriquée par groupes de vitesse

Les pilotes servent seulement à l'apprentissage,quand la bande est addmissible
"""

import os

for key in ("OPENBLAS_NUM_THREADS", "MKL_NUM_THREADS", "OMP_NUM_THREADS", "BLIS_NUM_THREADS"):
    os.environ[key] = "1"
import argparse
import csv
import hashlib
import itertools
import json
import time
from pathlib import Path
import numpy as np
import sklearn
from sklearn.metrics import f1_score, confusion_matrix
from sklearn.pipeline import make_pipeline
from sklearn.preprocessing import StandardScaler
from sklearn.svm import SVC

LABELS = ["normal", "imbalance", "horizontal-misalignment", "vertical-misalignment", "underhang"]
FOLDS = (1, 2, 3, 4, 5)
GRID = list(itertools.product((1.0, 0.1, 10.0), (1 / 72, 0.001, 0.1)))
SOURCE = Path("results/extended/features_all.csv")
BASE = Path("results/optimisation")


def require(test, msg):
    if not test:
        raise ValueError(msg)


def atomic(path, write):
    tmp = path.with_suffix(path.suffix + ".tmp")
    with tmp.open("w", encoding="utf-8", newline="") as stream:
        write(stream)
    tmp.replace(path)


def table(path, rows):
    def write(f):
        w = csv.DictWriter(f, fieldnames=list(rows[0]))
        w.writeheader()
        w.writerows(rows)

    atomic(path, write)


def load():
    with SOURCE.open(encoding="utf-8-sig", newline="") as f:
        reader = csv.DictReader(f)
        cols = [k for k in reader.fieldnames if k.startswith("ax")]
        require(len(set(cols)) == len(cols) == 72, "72 indicateurs distincts attendus")
        X = np.empty((21570, 72), dtype=np.float64)
        meta = []
        files = {}
        bands = {}
        seen = set()
        for i, r in enumerate(reader):
            require(i < len(X), "Trop de fenêtres")
            X[i] = [float(r[k]) for k in cols]
            fid = r["file_id"]
            w, p, b, g = map(int, (r["window"], r["pilot"], r["band_hz"], r["excluded_fold"]))
            y = r["label"]
            v = float(r["speed_hz"])
            require(
                y in LABELS and g in FOLDS and p in (0, 1) and 0 < v < 100 and int(v) == b,
                "Métadonnées invalides",
            )
            require(bands.setdefault(b, g) == g, "Bande partagée entre plusieurs groupes")
            key = (y, v, p, b, g)
            require(files.setdefault(fid, key) == key, "Fichier partagé entre plusieurs groupes")
            require(0 <= w < 15 and (fid, w) not in seen, "Fenêtre dupliquée ou invalide")
            seen.add((fid, w))
            meta.append((fid, w, v, y, p, g))
    require(
        len(meta) == 21570 and len(files) == 1438 and len(bands) == 51, "Dimensions inattendues"
    )
    require(np.isfinite(X).all(), "Indicateur non fini")
    y = np.array([r[3] for r in meta])
    fresh = np.array([r[4] == 0 for r in meta])
    group = np.array([r[5] for r in meta])
    require(fresh.sum() == 19455, "Effectif hors pilote incorrect")
    for k, n in zip(FOLDS, (3780, 3900, 3840, 4005, 3930)):
        ix = fresh & (group == k)
        require(ix.sum() == n and set(y[ix]) == set(LABELS), f"Groupe {k} incohérent")
    print("OK : 21 570 fenêtres, 72 indicateurs, 1 438 fichiers, 51 bandes, 5 groupes")
    print(
        "Évaluation: 19 455 fenêtres hors pilote. Aucun fichier ni bande à cheval sur deux groupes"
    )
    return X, y, fresh, group, meta


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    opt = parser.add_mutually_exclusive_group()
    opt.add_argument("--check", action="store_true", help="Contrôles sans entraînement")
    opt.add_argument("--limit", type=int, help="Nombre maximal de nouveaux entraînements")
    args = parser.parse_args()
    require(args.limit is None or args.limit > 0, "Limite invalide")
    X, y, fresh, group, meta = load()
    if args.check:
        return
    h = hashlib.sha256(Path(__file__).read_bytes())
    h.update((sklearn.__version__ + "|" + np.__version__).encode())
    with SOURCE.open("rb") as f:
        for chunk in iter(lambda: f.read(1048576), b""):
            h.update(chunk)
    out = BASE / ("svm_" + h.hexdigest()[:16])
    cache = out / "cache"
    cache.mkdir(parents=True, exist_ok=True)
    print("Dossier :", out, flush=True)
    count = new = 0

    def predict(held, j):
        nonlocal count, new
        name = "-".join(map(str, held)) + f"_{j}"
        path = cache / (name + ".json")
        count += 1
        excluded = np.isin(group, held)
        test = excluded & fresh
        if path.exists():
            saved = json.loads(path.read_text())
            require(
                saved["id"] == name
                and len(saved["pred"]) == test.sum()
                and set(saved["pred"]) <= set(LABELS),
                "Cache invalide : " + str(path),
            )
            return np.array(saved["pred"])
        if args.limit and new >= args.limit:
            print("Pause demandée. Relancer sans --limit pour continuer")
            raise SystemExit(0)
        c, gamma = GRID[j]
        print(f"[{count}/95] groupes exclus {held}, C={c:g}, gamma={gamma:.7g}", flush=True)
        start = time.monotonic()
        model = make_pipeline(
            StandardScaler(),
            SVC(C=c, gamma=gamma, class_weight="balanced", kernel="rbf", cache_size=128),
        )
        model.fit(X[~excluded], y[~excluded])
        pred = model.predict(X[test])
        atomic(path, lambda f: json.dump(dict(id=name, pred=pred.tolist()), f))
        new += 1
        print(f"Sauvegardé en {time.monotonic() - start:.1f} s", flush=True)
        return pred

    inner = {}
    for pair in itertools.combinations(FOLDS, 2):
        test = fresh & np.isin(group, pair)
        for j in range(len(GRID)):
            pred = predict(pair, j)
            for outer, valid in (pair, pair[::-1]):
                ix = group[test] == valid
                inner[outer, j, valid] = float(
                    f1_score(y[test][ix], pred[ix], labels=LABELS, average="macro", zero_division=0)
                )
    scores = []
    choices = {}
    for outer in FOLDS:
        values = []
        for j, (c, gamma) in enumerate(GRID):
            fs = [inner[outer, j, v] for v in FOLDS if v != outer]
            avg = float(np.mean(fs))
            values.append(avg)
            scores.append(dict(outer_fold=outer, C=c, gamma=gamma, mean_f1_macro_pct=100 * avg))
        #si égalité, priorité à la première configuration de la grille
        choices[outer] = int(np.argmax(values))
    table(out / "reglage.csv", scores)

    def metrics(actual, pred):
        normal = actual == "normal"
        return dict(
            windows=len(actual),
            accuracy_pct=100 * np.mean(actual == pred),
            f1_macro_pct=100
            * f1_score(actual, pred, labels=LABELS, average="macro", zero_division=0),
            false_alarms=int(np.sum(normal & (pred != "normal"))),
            normal_windows=int(normal.sum()),
            missed_faults=int(np.sum(~normal & (pred == "normal"))),
            fault_windows=int((~normal).sum()),
        )

    result = np.full_like(y, "")
    detail = []
    for k, j in choices.items():
        ix = fresh & (group == k)
        result[ix] = predict((k,), j)
        c, gamma = GRID[j]
        detail.append(dict(fold=k, C=c, gamma=gamma, **metrics(y[ix], result[ix])))
    require(np.all(result[fresh] != "") and np.all(result[~fresh] == ""), "Couverture incorrecte")
    summary = metrics(y[fresh], result[fresh])
    table(out / "groupes.csv", detail)
    table(out / "scores.csv", [summary])
    table(
        out / "predictions.csv",
        [
            dict(
                file_id=r[0],
                window=r[1],
                speed_hz=r[2],
                label=r[3],
                excluded_fold=r[5],
                SVM_RBF=result[i],
            )
            for i, r in enumerate(meta)
            if fresh[i]
        ],
    )
    cm = confusion_matrix(y[fresh], result[fresh], labels=LABELS)
    table(
        out / "confusion.csv",
        [dict(actual=l, **dict(zip(LABELS, row))) for l, row in zip(LABELS, cm)],
    )
    print("Validation imbriquée terminée. Nouveaux entraînements:", new)
    for row in detail:
        print(
            "Groupe {fold} | C={C:g} gamma={gamma:.7g} | F1 macro {f1_macro_pct:.3f} %".format(
                **row
            )
        )
    print(
        "Exactitude {accuracy_pct:.3f} % | F1 macro {f1_macro_pct:.3f} % | Fausses alertes {false_alarms}/{normal_windows} | Défauts manqués {missed_faults}/{fault_windows}".format(
            **summary
        )
    )
    print("Résultats:", out)


if __name__ == "__main__":
    try:
        main()
    except KeyboardInterrupt:
        raise SystemExit("Interruption. Les entraînements terminés sont conservés")
