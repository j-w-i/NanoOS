#!/usr/bin/env python3
"""NanoOS SDK: PVRTC 4bpp for the iPod's MBX (glCompressedTexImage2D, GL_COMPRESSED_RGB(A)_PVRTC_4BPPV1_IMG).

  from pvrtc import encode, decode
  data = encode(rgba_bytes, size, alpha=False)   # square power of two >= 8: (size/4)^2 * 8 bytes
  rgba = decode(data, size)                      # back to RGBA8888 (previews, quality checks)

encode() builds sdk/tools/pvrtc_enc.c with the host's cc on first use (cached next to it in
build/). 4 bits per pixel: a quarter of RGB565 / RGBA4444, an eighth of RGBA8888. Best for
photographic, opaque images (grounds, skies); sharp UI art with soft alpha keeps 16/32-bit.
include/nano_pvrtc.h is the same decoder in C for host builds.
"""
import pathlib
import subprocess
import tempfile

HERE = pathlib.Path(__file__).resolve().parent
SRC = HERE / "pvrtc_enc.c"
BIN = HERE / "build" / "pvrtc_enc"


def _encoder():
    if not BIN.exists() or BIN.stat().st_mtime < SRC.stat().st_mtime:
        BIN.parent.mkdir(exist_ok=True)
        subprocess.run(["cc", "-O2", "-o", str(BIN), str(SRC)], check=True)
    return BIN


def encode(rgba, size, alpha=False):
    if size < 8 or size & (size - 1) or len(rgba) != size * size * 4:
        raise ValueError("PVRTC: square power-of-two RGBA8888 of at least 8x8")
    with tempfile.TemporaryDirectory() as tmp:
        src, dst = pathlib.Path(tmp) / "in.raw", pathlib.Path(tmp) / "out.pvr"
        src.write_bytes(bytes(rgba))
        subprocess.run([str(_encoder()), str(size), str(size), "1" if alpha else "0", str(src), str(dst)], check=True)
        return dst.read_bytes()


def _spread(v):
    v = (v | (v << 8)) & 0x00FF00FF
    v = (v | (v << 4)) & 0x0F0F0F0F
    v = (v | (v << 2)) & 0x33333333
    return (v | (v << 1)) & 0x55555555


def decode(data, size):
    """PVRTC 4bpp -> RGBA8888 bytes (numpy), as include/nano_pvrtc.h"""
    import numpy as np
    bw = size // 4
    by, bx = np.meshgrid(np.arange(bw), np.arange(bw), indexing="ij")
    idx = (np.vectorize(_spread)(bx) << 1) | np.vectorize(_spread)(by)
    blk = np.frombuffer(data, dtype="<u4").reshape(-1, 2)[idx.reshape(-1)]
    w0, w1 = blk[:, 0].astype(np.int64), blk[:, 1].astype(np.int64)

    def colour(v, is_b):
        out = np.zeros((v.size, 4), np.int64)
        op = (v & (0x8000 if is_b else 0x4000)) != 0
        e5 = lambda c: (c << 3) | (c >> 2)
        e4 = lambda c: (c << 4) | c
        e3 = lambda c: (c << 5) | (c << 2) | (c >> 1)
        if is_b:
            out[op, 0], out[op, 1], out[op, 2] = e5(v[op] >> 10 & 31), e5(v[op] >> 5 & 31), e5(v[op] & 31)
            t = ~op
            out[t, 0], out[t, 1], out[t, 2], out[t, 3] = e4(v[t] >> 8 & 15), e4(v[t] >> 4 & 15), e4(v[t] & 15), e3(v[t] >> 12 & 7)
        else:
            out[op, 0], out[op, 1], out[op, 2] = e5(v[op] >> 9 & 31), e5(v[op] >> 4 & 31), e4(v[op] & 15)
            t = ~op
            out[t, 0], out[t, 1], out[t, 2], out[t, 3] = e4(v[t] >> 7 & 15), e4(v[t] >> 3 & 15), e3(v[t] & 7), e3(v[t] >> 11 & 7)
        out[op, 3] = 255
        return out.reshape(bw, bw, 4)

    ca, cb = colour(w1 >> 1 & 0x7FFF, False), colour(w1 >> 16, True)
    y, x = np.meshgrid(np.arange(size), np.arange(size), indexing="ij")
    gx, gy = x - 2, y - 2
    bx0, by0 = np.floor_divide(gx, 4), np.floor_divide(gy, 4)
    fx, fy = x - (bx0 * 4 + 2), y - (by0 * 4 + 2)
    x0, y0 = bx0 % bw, by0 % bw
    x1, y1 = (x0 + 1) % bw, (y0 + 1) % bw
    w00, w10, w01, w11 = ((4 - fx) * (4 - fy))[..., None], (fx * (4 - fy))[..., None], ((4 - fx) * fy)[..., None], (fx * fy)[..., None]
    a = (ca[y0, x0] * w00 + ca[y0, x1] * w10 + ca[y1, x0] * w01 + ca[y1, x1] * w11 + 8) >> 4
    b = (cb[y0, x0] * w00 + cb[y0, x1] * w10 + cb[y1, x0] * w01 + cb[y1, x1] * w11 + 8) >> 4
    mod = w0.reshape(bw, bw)[y >> 2, x >> 2] >> (((y & 3) * 4 + (x & 3)) * 2) & 3
    m = np.array([0, 3, 5, 8])[mod][..., None]
    return ((a * (8 - m) + b * m + 4) >> 3).astype(np.uint8).tobytes()
