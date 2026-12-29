from pathlib import Path
import zlib
import struct


def prepare(source, dest):
    data = Path(source).read_bytes()
    if len(data) != 4075200:
        raise ValueError("essai.bin multiclasse attendu")
    raw = bytearray()
    ref = bytearray()
    for i in range(75):
        n = i * 54336
        for b in range(128):
            f = data[n : n + 420]
            n += 420
            h = struct.pack(
                "<2sBBIIHHIBBHHHHH",
                b"AV",
                1,
                1,
                i // 15 + 1,
                i % 15,
                b,
                128,
                12800,
                6,
                1,
                32,
                2048,
                384,
                0,
                0,
            )
            if f[:32] != h or zlib.crc32(f[:416]) != int.from_bytes(f[416:], "little"):
                raise ValueError((i, b))
            raw += f
        ref += data[n : n + 576]
    (dest / "multi.av").write_bytes(raw)
    (dest / "ref.bin").write_bytes(ref)
    (dest / "control.hpp").write_text("constexpr unsigned ref_crc=%du;\n" % zlib.crc32(ref))
    print("75 fenêtres | 9600 trames |", len(raw), "octets TCP")


if __name__ == "__main__":
    import sys

    prepare(sys.argv[1], Path("build"))
