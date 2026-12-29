import csv
import sys
from pathlib import Path

if len(sys.argv) not in (2, 3):
    sys.exit("Usage : python3 verifier.py chemin/session-XXXXXX")
d = Path(sys.argv[1])
rows = []
for part in sorted(d.glob("part-*.csv"), key=lambda f: int(f.stem.split("-")[1])):
    with part.open(encoding="utf-8", newline="") as stream:
        rows.extend(csv.DictReader(stream, delimiter=";"))
if not rows:
    sys.exit("Aucune ligne trouvée")
ids = []
for r in rows:
    if r["session"] != d.name or not r["modele"] or not r["crc_modele"]:
        sys.exit("Session ou modèle manquant")
    if not 0 < int(r["debut_us"]) <= int(r["fin_us"]):
        sys.exit("Temps incohérents")
    if not r["fenetre"]:
        continue
    i = int(r["fenetre"])
    ids.append(i)
    if (int(r["source"]), int(r["index_source"])) != ((i - 1) % 75 // 15 + 1, (i - 1) % 15):
        sys.exit("Source incohérente")
    if r["statut"] == "decision":
        if not r["classe"] or not r["heure"] or int(r["blocs"]) != 128:
            sys.exit("Décision incomplète")
    elif r["statut"] not in ("rejet", "interruption") or not r["motif"] or r["classe"]:
        sys.exit("Statut incohérent")
if ids != list(range(1, len(ids) + 1)):
    sys.exit("Trou ou doublon dans la session")
from collections import Counter

n = int(sys.argv[2]) if len(sys.argv) > 2 else 11250
print(d.name, len(ids), "/", n, "fenêtres", dict(Counter(r["statut"] for r in rows)))
if len(ids) != n:
    sys.exit("Session partielle")
