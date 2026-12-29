import subprocess
import tempfile
import sys
from pathlib import Path

with tempfile.TemporaryDirectory() as name:
    d = Path(name)
    header = "session;fenetre;source;index_source;statut;motif;classe;blocs;debut_us;fin_us;modele;crc_modele;vue;rms_R1_csv;heure;dsp_ms;ia_ms\n"
    data = "fenetre;presentation_ns;flags\n"
    for i in range(11250):
        t = (i + 1) * 320000
        header += f"{d.name};{i + 1};{i % 75 // 15 + 1};{i % 15};decision;;normal;128;{t};{t + 60000};test;abcd;supervision;0;00:00:00;23;1\n"
        data += f"{i + 1};{t * 1000 + 80000000};1\n"
    (d / "part-1.csv").write_text(header)

    def check(s, ok):
        (d / "weston.csv").write_text(s)
        r = subprocess.run(
            [sys.executable, str(Path(__file__).resolve().with_name("verifier_wp.py")), str(d)],
            capture_output=True,
            text=True,
        )
        assert (r.returncode == 0) == ok, (r.stdout, r.stderr)
        if ok:
            assert "P95 80.000 ms" in r.stdout

    check(data, True)
    check(data.rsplit("\n", 2)[0] + "\n", False)
    check(data + "11250;3600080000000;1\n", False)
    check(data.replace("1;400000000;1", "1;0;1"), False)
    print("Analyse Weston : 4 contrôles synthétiques réussis")
