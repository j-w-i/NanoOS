#!/usr/bin/env python3
"""SDK PVRTC: tools/pvrtc.py encodes (tools/pvrtc_enc.c), its Python decoder and include/nano_pvrtc.h
decode the same bytes identically, and a photographic opaque image of 64x64 or more survives with PSNR > 28 dB."""
import math
import pathlib
import subprocess
import sys
import tempfile

import numpy as np

HERE = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / "tools"))
import pvrtc  # noqa: E402

DRIVER = r'''
#include <stdio.h>
#include "nano_pvrtc.h"
int main(int c, char **v) {
    unsigned size = (unsigned)atoi(v[1]); FILE *f = fopen(v[2], "rb");
    static uint8_t in[1 << 22], out[1 << 25];
    size_t n = fread(in, 1, sizeof in, f); fclose(f); (void)n;
    if (nano_pvrtc_decode(in, size, out)) return 1;
    f = fopen(v[3], "wb"); fwrite(out, 1, size * size * 4, f); fclose(f); return 0;
}
'''


def image(size, seed):
    rng = np.random.default_rng(seed)
    y, x = np.mgrid[0:size, 0:size] / size
    base = np.stack([0.4 + 0.3 * np.sin(6 * x), 0.6 + 0.2 * np.cos(5 * y), 0.3 + 0.2 * x * y], -1)
    noise = rng.normal(0, 0.03, (size, size, 3))     # grass-like texture
    rgb = np.clip((base + noise) * 255, 0, 255).astype(np.uint8)
    return np.concatenate([rgb, np.full((size, size, 1), 255, np.uint8)], -1)


def main():
    with tempfile.TemporaryDirectory() as tmp:
        tmp = pathlib.Path(tmp)
        drv = tmp / "dec"
        (tmp / "d.c").write_text(DRIVER)
        subprocess.run(["cc", "-O2", "-I", str(HERE.parent / "include"), "-o", str(drv), str(tmp / "d.c")], check=True)
        for size in (8, 64, 256, 2048):   # 2048: block coordinates past 8 bits (Morton order)
            im = image(size, size)
            data = pvrtc.encode(im.tobytes(), size)
            assert len(data) == size * size // 2, len(data)
            py = np.frombuffer(pvrtc.decode(data, size), np.uint8).reshape(size, size, 4)
            (tmp / "in.pvr").write_bytes(data)
            subprocess.run([str(drv), str(size), str(tmp / "in.pvr"), str(tmp / "out.raw")], check=True)
            c = np.frombuffer((tmp / "out.raw").read_bytes(), np.uint8).reshape(size, size, 4)
            assert (py == c).all(), "Python and C decoders differ"
            mse = ((py[..., :3].astype(float) - im[..., :3]) ** 2).mean()
            psnr = 10 * math.log10(255 ** 2 / mse) if mse else 99
            print("pvrtc %dx%d: %d bytes, PSNR %.1f dB" % (size, size, len(data), psnr))
            assert size < 64 or psnr > 28, psnr   # 8x8 is 2x2 blocks wrapping into each other
    print("test_pvrtc: ok")


if __name__ == "__main__":
    main()
