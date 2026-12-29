"""Étude MAFAULDA"""

import csv
import pickle
from pathlib import Path
from collections import Counter
import numpy as np
from sklearn.base import clone
from sklearn.model_selection import LeaveOneGroupOut
from sklearn.preprocessing import StandardScaler
from sklearn.pipeline import make_pipeline
from sklearn.linear_model import LogisticRegression
from sklearn.tree import DecisionTreeClassifier
from sklearn.ensemble import RandomForestClassifier
from sklearn.svm import SVC
from sklearn.neural_network import MLPClassifier
from sklearn.metrics import accuracy_score, f1_score, confusion_matrix
from threadpoolctl import threadpool_limits

ROOT = Path(__file__).resolve().parents[1]
LABELS = ["normal", "imbalance", "horizontal-misalignment", "vertical-misalignment", "underhang"]


def write(path, records):
    with path.open("w", newline="", encoding="utf-8") as f:
        writer = csv.DictWriter(f, fieldnames=list(records[0]))
        writer.writeheader()
        writer.writerows(records)


def load(path):
    with path.open(encoding="utf-8-sig", newline="") as f:
        rows = list(csv.DictReader(f))
    if not rows:
        raise ValueError("CSV vide")
    features = [k for k in rows[0] if k.startswith("ax")]
    X = np.array([[float(r[k]) for k in features] for r in rows])
    y = np.array([r["label"] for r in rows])
    speed = np.array([float(r["speed_hz"]) for r in rows])
    ids = [r["file_id"] for r in rows]
    if X.shape != (2115, 72) or not np.isfinite(X).all():
        raise ValueError("Le pilote attend 2115 lignes et 72 indicateurs finis")
    if len(set(speed)) != 15 or not np.isfinite(speed).all():
        raise ValueError("15 vitesses attendues")
    if len(set(zip(ids, speed, y))) != 141 or len(set(ids)) != 141:
        raise ValueError("Vérifier les identifiants, vitesses et classes des fichiers")
    if any(n != 15 for n in Counter(ids).values()) or len(
        {(r["file_id"], int(r["window"])) for r in rows}
    ) != len(rows):
        raise ValueError("15 fenêtres distinctes attendues par fichier")
    if any(set(y[speed == s]) != set(LABELS) for s in set(speed)):
        raise ValueError("Une classe manque pour une vitesse")
    return X, y, speed, ids, rows


def metrics(y, pred):
    normal = y == "normal"
    return dict(
        accuracy_pct=round(100 * accuracy_score(y, pred), 3),
        f1_macro_pct=round(100 * f1_score(y, pred, average="macro"), 3),
        false_alarm_pct=round(100 * np.mean(pred[normal] != "normal"), 3),
        false_alarms=int(np.sum(pred[normal] != "normal")),
        normal_windows=int(normal.sum()),
    )


def main():
    X, y, speed, ids, rows = load(ROOT / "results/features.csv")
    out = ROOT / "results/comparison"
    out.mkdir(exist_ok=True)
    models = {
        "Logistique": make_pipeline(
            StandardScaler(), LogisticRegression(class_weight="balanced", max_iter=2000)
        ),
        "Arbre": DecisionTreeClassifier(
            max_depth=10, min_samples_leaf=5, class_weight="balanced", random_state=42
        ),
        "RandomForest": RandomForestClassifier(
            n_estimators=100,
            max_depth=12,
            min_samples_leaf=2,
            class_weight="balanced",
            random_state=42,
            n_jobs=2,
        ),
        "SVM_RBF": make_pipeline(StandardScaler(), SVC(class_weight="balanced")),
        "MLP": make_pipeline(
            StandardScaler(),
            MLPClassifier(hidden_layer_sizes=(32, 16), max_iter=600, random_state=42),
        ),
    }
    folds = list(LeaveOneGroupOut().split(X, y, groups=speed))
    summary, by_speed, matrices = [], [], []
    predictions = [
        dict(file_id=r["file_id"], window=r["window"], speed_hz=r["speed_hz"], label=r["label"])
        for r in rows
    ]
    print("141 fichiers | 2115 fenêtres | 15 vitesses | 72 indicateurs")
    for name, estimator in models.items():
        pred = np.empty_like(y)
        for k, (train, test) in enumerate(folds, 1):
            print(f"\r{name}   {k}/15   ", end="", flush=True)
            model = clone(estimator).fit(X[train], y[train])
            pred[test] = model.predict(X[test])
            by_speed.append(
                dict(model=name, speed_hz=speed[test[0]], **metrics(y[test], pred[test]))
            )
        for r, value in zip(predictions, pred):
            r[name] = value
        cm = confusion_matrix(y, pred, labels=LABELS)
        for label, counts in zip(LABELS, cm):
            matrices.append(dict(model=name, actual=label, **dict(zip(LABELS, counts))))
        # Réentraînement sur toutes les données uniquement pour estimer la taille.
        full = clone(estimator).fit(X, y)
        size = len(pickle.dumps(full, protocol=5)) / 1024
        summary.append(dict(model=name, **metrics(y, pred), pickle_KiB=round(size, 1)))
        print()
    summary.sort(key=lambda r: -r["f1_macro_pct"])
    for filename, records in [
        ("scores", summary),
        ("speed", by_speed),
        ("confusion", matrices),
        ("predictions", predictions),
    ]:
        write(out / (filename + ".csv"), records)
    print("Modèle         Exactitude   F1 macro   Fausses alertes    KiB PC")
    for r in summary:
        print(
            "{model:14} {accuracy_pct:7.2f}%   {f1_macro_pct:7.2f}%   "
            "{false_alarm_pct:6.2f}% ({false_alarms}/{normal_windows})  "
            "{pickle_KiB:8.1f}".format(**r)
        )
    print("Résultats dans", out)


if __name__ == "__main__":
    with threadpool_limits(limits=1):
        main()
