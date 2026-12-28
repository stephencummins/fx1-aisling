"""A made harp for the FX-1 tests: 24 s of plucked notes, one every 0.4 s, stereo s16 at 44.1 kHz."""
import math, struct, sys
SR, out = 44100, [0.0] * (24 * 44100)
for n in range(58):
    f = 523.25 * 2 ** ([0, 4, 7, 12, 9, 7, 4, 2][n % 8] / 12)
    for i in range(SR):
        k = int(n * 0.4 * SR) + i
        if k < len(out):
            out[k] += 0.15 * math.exp(-4 * i / SR) * (math.sin(6.283185 * f * i / SR) + 0.3 * math.sin(12.56637 * f * i / SR))
open(sys.argv[1], "wb").write(b"".join(struct.pack("<hh", *(int(max(-1, min(1, x)) * 32767),) * 2) for x in out))
