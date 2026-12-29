import csv
import statistics
import sys
import subprocess
from pathlib import Path

if len(sys.argv) != 2:
    sys.exit("Usage : python3 verifier_wp.py mesures/session-XXXXXX")
d = Path(sys.argv[1])
subprocess.run([sys.executable, str(Path(__file__).with_name("latence.py")), str(d)], check=True)
if not (d / "weston.csv").exists():
    sys.exit("Mesures Weston absentes")
with (d / "weston.csv").open() as f:
    wp = list(csv.DictReader(f, delimiter=";"))
if sorted(int(r["fenetre"]) for r in wp) != list(range(1, 11251)):
    sys.exit("Mesure incomplète ou dupliquée. Retours reçus : " + str(len(wp)))
wp.sort(key=lambda r: int(r["fenetre"]))
rows = []
for p in d.glob("part-*.csv"):
    with p.open() as f:
        rows.extend(csv.DictReader(f, delimiter=";"))
rows.sort(key=lambda r: int(r["fenetre"]))
times = [int(r["presentation_ns"]) for r in wp]
if 0 in times:
    sys.exit(f"Images écartées ou sans horodatage : {times.count(0)}")
if any(b <= a for a, b in zip(times, times[1:])):
    sys.exit("Présentations simultanées ou hors séquence")
ns = [v - int(r["debut_us"]) * 1000 for v, r in zip(times, rows)]
if min(ns) < 0:
    sys.exit("Horloges incohérentes")
ordered = sorted(ns)
print("Dernière trame TCP → présentation Weston | 11 250 mesures")
print(
    "Médiane %.3f ms | P95 %.3f ms | Max %.3f ms"
    % (statistics.median(ns) / 1e6, ordered[10687] / 1e6, max(ns) / 1e6)
)
print("Délais > 200 ms", sum(v > 200000000 for v in ns))
print("Retours avec horodatage matériel", sum(bool(int(r["flags"]) & 2) for r in wp))
print("P95 Weston ≤ 200 ms", ordered[10687] <= 200000000)
print(
    "Intervalle moyen %.3f ms | Écart cumulé %.3f ms"
    % ((times[-1] - times[0]) / 11249e6, (times[-1] - times[0] - 11249 * 320000000) / 1e6)
)
if ordered[10687] > 200000000:
    sys.exit(1)
