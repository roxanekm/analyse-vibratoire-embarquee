from pysmt.shortcuts import Symbol, Int, Plus, LE, GE, GT, Equals, Solver
from pysmt.typing import INT
from pysmt.logics import QF_LIA
import z3
import pysmt

print("pySMT", pysmt.__version__, "Z3", z3.get_version_string())
d, i, r, t = [Symbol(n, INT) for n in ("dsp", "svm", "reste", "total")]
base = [GE(x, Int(0)) for x in (d, i, r)] + [
    LE(d, Int(60000)),
    LE(i, Int(40000)),
    Equals(t, Plus(d, i, r)),
]


def cas(n, contraintes, attendu):
    with Solver(name="z3", logic=QF_LIA) as s:
        for x in base + contraintes:
            s.add_assertion(x)
        ok = s.solve()
        print(n, "SAT" if ok else "UNSAT")
        if ok:
            print("  µs :", ", ".join(str(x) + "=" + str(s.get_value(x)) for x in (d, i, r, t)))
        if ok != attendu:
            raise RuntimeError("Résultat inattendu : " + n)


depasse = GT(t, Int(200000))
cas("1. Dépassement avec seuls budgets DSP et IA", [depasse], True)
cas("2. Frontière de 200 ms atteignable", [LE(r, Int(100000)), Equals(t, Int(200000))], True)
cas("3. Dépassement si reste <= 100 ms", [LE(r, Int(100000)), depasse], False)
cas("4. Dépassement si reste <= 100,001 ms", [LE(r, Int(100001)), depasse], True)
cas("5. Respecter 320 ms tout en dépassant 200 ms", [LE(t, Int(320000)), depasse], True)
print("5 contrôles SMT réussis. Borne conditionnelle sur le reste : 100 ms.")
