import csv
import sys
import subprocess
from pathlib import Path
from decimal import Decimal

p = (
    Path(sys.argv[1]).resolve()
    if len(sys.argv) > 1
    else Path(__file__).resolve().parents[2] / ".local"
)
d = p / "mesures/session-3T4JN0"
subprocess.run(
    [
        sys.executable,
        str(Path(__file__).resolve().parents[1] / "performance/verifier_wp.py"),
        str(d),
    ],
    check=True,
)


def lire(f):
    with f.open(newline="") as s:
        return list(csv.DictReader(s, delimiter=";"))


wp = {int(x["fenetre"]): int(x["presentation_ns"]) for x in lire(d / "weston.csv")}
a = []
for f in sorted(d.glob("part-*.csv")):
    for x in lire(f):
        n = int(x["fenetre"])
        total = wp[n] - int(x["debut_us"]) * 1000
        dsp, ia = [int(Decimal(x[k]) * 1000000) for k in ("dsp_ms", "ia_ms")]
        if min(dsp, ia) < 0:
            raise ValueError(n)
        a.append((n, total, dsp, ia, total - dsp - ia))
if len(a) != 11250:
    raise ValueError("Série partielle")
out = Path("resultats")
out.mkdir(exist_ok=True)
with (out / "comparaison_ns.csv").open("w", newline="") as f:
    w = csv.writer(f, delimiter=";")
    w.writerow(["fenetre", "total_ns", "dsp_ns", "svm_ns", "reste_estime_ns"])
    w.writerows(a)
for j, nom, budget in [(1, "Weston", 200), (2, "DSP", 60), (3, "IA", 40), (4, "Reste estimé", 100)]:
    vals = sorted(row[j] for row in a)
    print(
        f"{nom} (ms) : P95 {vals[(95 * len(vals) - 1) // 100] / 1e6:.3f}, max {vals[-1] / 1e6:.3f}, au-dessus de {budget} ms : {sum(v > budget * 1000000 for v in vals)}"
    )
print("Restes négatifs à examiner :", sum(row[4] < 0 for row in a))
print(
    "Le reste estimé est un diagnostic. Dépasser 100 ms de reste ne suffit pas à conclure à un échec NF02."
)
