import csv
import sys

if len(sys.argv) != 2:
    sys.exit("Usage : python3 ressources.py ressources-....csv")
with open(sys.argv[1], newline="") as f:
    rows = list(csv.DictReader(f, delimiter=";"))
if len(rows) < 2:
    sys.exit("Suivi incomplet")
t = [float(r["uptime_s"]) for r in rows]
if any(y < x for x, y in zip(t, t[1:])):
    sys.exit("Chronologie à vérifier")
print(
    len(rows),
    "relevés sur",
    round(t[-1] - t[0], 2),
    "s, attente maximale entre relevés",
    round(max(y - x for x, y in zip(t, t[1:])), 2),
    "s",
)
print("Relevés M4 hors running", sum(r["m4"] != "running" for r in rows))
for k in list(rows[0])[1:-1]:
    a = [int(r[k]) for r in rows if (r[k] or "").isdigit()]
    if k.startswith("rss_"):
        a = [v for v in a if v > 0]
    if not a:
        print(k, "aucune mesure exploitable")
        continue
    print(k, "n", len(a), "premier", a[0], "min", min(a), "max", max(a), "dernier", a[-1])
print(
    "Comparer la durée du flux au bilan émetteur. Le suivi inclut l’attente de connexion et la fermeture."
)
