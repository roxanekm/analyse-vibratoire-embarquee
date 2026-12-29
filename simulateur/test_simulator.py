import unittest
from simulator import encode, Decoder, ramp

ZERO = bytes(384)
FIRST = encode(1, 0, 0, ZERO)
SECOND = encode(1, 0, 1, ZERO)


class Protocol(unittest.TestCase):
    def test_reference(self):
        self.assertEqual(len(FIRST), 420)
        self.assertEqual(FIRST[-4:].hex(), "3e575e8a")

    def test_split(self):
        for i in range(1, 420):
            d = Decoder(1)
            self.assertEqual(d.feed(FIRST[:i]), [])
            self.assertEqual(d.feed(FIRST[i:]), [ZERO])
            d.finish(1)

    def test_stream(self):
        d = Decoder(1)
        self.assertEqual(d.feed(FIRST + SECOND), [ZERO, ZERO])
        d.finish(2)

    def test_damage(self):
        for index in (26, 75, 419):
            bad = bytearray(FIRST)
            bad[index] ^= 1
            with self.assertRaises(ValueError):
                Decoder(1).feed(bad)
        d = Decoder(1)
        d.feed(FIRST[:-1])
        with self.assertRaises(ValueError):
            d.finish(1)

    def test_sequence(self):
        frames = [encode(1, 0, b, ZERO) for b in range(128)]
        for stream in (
            frames[:42] + frames[43:],
            frames[:61] + frames[60:],
            frames[:80] + [frames[81], frames[80]] + frames[82:],
        ):
            with self.assertRaisesRegex(ValueError, "Séquence"):
                Decoder(1).feed(b"".join(stream))

    def test_ramp(self):
        for w in (0, 1, 16, 999):
            a = ramp(w)
            for i in (0, 31, 4095):
                for axis in range(6):
                    self.assertEqual(a[i, axis], (4096 * w + i + 4093 * axis) % 65536 - 32768)


if __name__ == "__main__":
    unittest.main()
