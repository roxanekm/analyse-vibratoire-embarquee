import csv
import statistics
import subprocess
import sys
from pathlib import Path

if len(sys.argv) != 2:
    sys.exit("Usage : python3 latence.py mesures/session-XXXXXX")
d = Path(sys.argv[1])
subprocess.run(
    [
        sys.executable,
        str(Path(__file__).resolve().parents[1] / "integration/verifier.py"),
        str(d),
        "11250",
    ],
    check=True,
)
rows = []
for part in sorted(d.glob("part-*.csv"), key=lambda p: int(p.stem.split("-")[1])):
    with part.open(newline="") as s:
        rows.extend(csv.DictReader(s, delimiter=";"))
if len(rows) != 11250 or any(r["statut"] != "decision" or r["vue"] != "supervision" for r in rows):
    sys.exit("Essai incomplet ou perturbé. Vérifier les événements et la vue.")
if len({(r["modele"], r["crc_modele"]) for r in rows}) != 1:
    sys.exit("Modèle variable")
ends = [int(r["fin_us"]) for r in rows]
if any(b <= a for a, b in zip(ends, ends[1:])):
    sys.exit("Chronologie invalide")
us = sorted(int(r["fin_us"]) - int(r["debut_us"]) for r in rows)
print("Dernier bloc → GTK after-paint (ms)")
print("Médiane", statistics.median(us) / 1000, "P95", us[10687] / 1000, "Max", us[-1] / 1000)
print("Dépassements de 200 ms", sum(v > 200000 for v in us))
print("P95 logiciel ≤ 200 ms", us[10687] <= 200000)
print("Intervalle moyen (ms)", (ends[-1] - ends[0]) / 11249000)
print("Le rendu GTK ne garantit pas la présentation physique de la vue.")
