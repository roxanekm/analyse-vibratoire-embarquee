from pathlib import Path
import tempfile
import hashlib
import subprocess
import shutil
import os
import sys
import datetime

base = Path(__file__).resolve().parent
root = Path(sys.argv[1]).resolve() if len(sys.argv) > 1 else base.parents[1]
fw = root / "firmware/cortex_m4"
dsp = fw / "dsp_profil"
pc = root / "application/cortex_a7"
out = base / "resultats" / datetime.datetime.now().strftime("%Y%m%d-%H%M%S-%f")
out.mkdir(parents=True)
files = (
    [fw / "dsp_temporel" / f for f in ("temporel.c", "temporel.h")]
    + [dsp / f for f in ("frequentiel.c", "frequentiel.h", "hann_lut.h")]
    + list(pc.glob("*.hpp"))
    + [pc / "supervise.cpp", pc / "worker.cpp"]
    + [pc / "build" / f for f in ("control.hpp", "refs.hpp", "svm.bin", "ref.bin")]
)
for f in files:
    if not f.is_file():
        sys.exit("Fichier manquant : " + str(f))
print("Rapport :", out, flush=True)
lines = []


def log(s):
    print(s, flush=True)
    lines.append(s)


with tempfile.TemporaryDirectory() as name:
    w = Path(name)
    for f in files + [base / "test.c", base / "compat.h"]:
        shutil.copy2(f, w / f.name)
    for f in ["stm32mp1xx.h", "arm_math.h", "arm_const_structs.h", "arm_common_tables.h"]:
        (w / f).write_text('#include "compat.h"\n')

    def run(*cmd):
        r = subprocess.run(
            cmd,
            cwd=w,
            env=dict(os.environ, LC_ALL="C"),
            stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT,
            text=True,
        )
        if r.returncode:
            sys.exit(r.stdout or f"Echec {cmd}")
        if cmd[0] != "gcov" and r.stdout:
            log(r.stdout.strip())

    for tool in ("gcc", "g++", "gcov"):
        log(subprocess.check_output([tool, "--version"], text=True).splitlines()[0])
    log("PC uniquement. FFT de substitution et compteur DWT simulé.")
    run(
        "gcc",
        "-std=gnu11",
        "-O0",
        "-ffp-contract=off",
        "--coverage",
        "-c",
        "temporel.c",
        "frequentiel.c",
    )
    run(
        "gcc",
        "-std=gnu11",
        "test.c",
        "temporel.o",
        "frequentiel.o",
        "--coverage",
        "-lm",
        "-o",
        "dsp",
    )
    run("./dsp")
    run("g++", "-std=c++17", "-O0", "--coverage", "-c", "supervise.cpp", "-o", "svm.o")
    run("g++", "--coverage", "svm.o", "-o", "controle")
    run("./controle", "--check")
    run("gcov", "temporel.gcno", "frequentiel.gcno", "svm.gcno")
    hits = total = 0
    for src in ("temporel.c", "frequentiel.c", "model.hpp"):
        file = w / (src + ".gcov")
        rows = {}
        for l in file.read_text(errors="replace").splitlines():
            fields = l.split(":", 2)
            if len(fields) != 3 or not fields[1].strip().isdigit():
                continue
            n = int(fields[1])
            v = fields[0].strip().rstrip("*")
            if n and (v.isdigit() or v in ("#####", "=====")):
                rows[n] = rows.get(n, False) or (v.isdigit() and int(v) > 0)
        if not rows:
            sys.exit("Aucune ligne trouvée pour " + src)
        shutil.copy2(file, out / file.name)
        a = sum(rows.values())
        b = len(rows)
        hits += a
        total += b
        log(
            f"{src} : {a}/{b} lignes ({100 * a / b:.2f} %), non exécutées : {[k for k in rows if not rows[k]]}"
        )
    log(f"Couverture consolidée PC : {hits}/{total} lignes ({100 * hits / total:.2f} %)")
    log(
        "Seuil de 80 % sur les trois fichiers : "
        + ("ATTEINT" if hits * 100 >= 80 * total else "NON ATTEINT")
    )
    log("NF05 : confirmer le périmètre et les versions avant qualification. Aucun temps M4 mesuré.")
    (out / "bilan.txt").write_text("\n".join(lines) + "\n")
    (out / "sha256.txt").write_text(
        "".join(
            hashlib.sha256((w / f.name).read_bytes()).hexdigest() + "  " + f.name + "\n"
            for f in files + [base / "compat.h", base / "test.c"]
        )
    )
