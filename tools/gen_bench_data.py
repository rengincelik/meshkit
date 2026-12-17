#!/usr/bin/env python3
"""Benchmark icin buyuk sentetik STL dosyalari uretir (numpy gerekir).

Kullanim: python tools/gen_bench_data.py OUT_DIR [--triangles 1000000] [--ascii-triangles 200000]

Uretilen dosyalar (hepsi ayni simit: R = 3, r = 1, float32 koordinatlar, ortak kose bit
bit ayni, yani gercek bir STL'deki gibi tam tekrarli vertex'ler):
  torus_closed.stl        kapali mesh, yuzler uzayda duzenli sirada (iyimser durum)
  torus_shuffled.stl      ayni mesh, yuz sirasi rastgele (onbellek icin kotu durum)
  torus_damaged.stl       %1 yuz silinmis, %0.1 yuz ters cevrilmis (cok sayida sorun)
  torus_closed_ascii.stl  ASCII format, daha az ucgenle (metin okumayi olcmek icin)

Kapali simitin analitik degerleri: alan = 4 pi^2 R r, hacim = 2 pi^2 R r^2.
"""
import argparse
import math
from pathlib import Path

import numpy as np

R, r = 3.0, 1.0
ANALYTIC_AREA = 4 * math.pi ** 2 * R * r
ANALYTIC_VOLUME = 2 * math.pi ** 2 * R * r ** 2

STL_RECORD = np.dtype([("n", "<f4", 3), ("v", "<f4", (3, 3)), ("a", "<u2")])
assert STL_RECORD.itemsize == 50


def torus_triangles(target):
    """~target ucgenli simit. Donus: (T, 3, 3) float32, disa bakan (CCW)."""
    m = max(3, round(math.sqrt(target / 6)))   # kucuk cember: ucgenler yaklasik kare kalsin
    n = 3 * m                                  # buyuk cember
    u = np.arange(n) * (2 * math.pi / n)
    v = np.arange(m) * (2 * math.pi / m)
    uu, vv = np.meshgrid(u, v, indexing="ij")
    ring = R + r * np.cos(vv)
    pts = np.stack([ring * np.cos(uu), ring * np.sin(uu), r * np.sin(vv)], axis=-1)
    pts = pts.reshape(n * m, 3).astype(np.float32)   # once float32'ye, sonra indeksle: ortak koseler ayni

    i = np.arange(n)[:, None]
    j = np.arange(m)[None, :]

    def idx(a, b):
        return ((a % n) * m + (b % m)).ravel()

    p00, p10, p11, p01 = idx(i, j), idx(i + 1, j), idx(i + 1, j + 1), idx(i, j + 1)
    faces = np.concatenate([np.stack([p00, p10, p11], axis=1), np.stack([p00, p11, p01], axis=1)])
    return pts[faces]


def normals(tris):
    a = tris[:, 1].astype(np.float64) - tris[:, 0]
    b = tris[:, 2].astype(np.float64) - tris[:, 0]
    c = np.cross(a, b)
    length = np.linalg.norm(c, axis=1, keepdims=True)
    length[length == 0] = 1.0
    return (c / length).astype(np.float32)


def write_binary(path, tris):
    rec = np.zeros(len(tris), dtype=STL_RECORD)
    rec["n"] = normals(tris)
    rec["v"] = tris
    with open(path, "wb") as f:
        f.write(b"meshkit benchmark data".ljust(80, b"\0"))
        f.write(np.uint32(len(tris)).tobytes())
        f.write(rec.tobytes())


def write_ascii(path, tris):
    nrm = normals(tris)
    with open(path, "w") as f:
        f.write("solid torus\n")
        for k in range(len(tris)):
            nx, ny, nz = nrm[k]
            f.write(f"facet normal {nx:.9g} {ny:.9g} {nz:.9g}\n outer loop\n")
            for p in tris[k]:
                f.write(f"  vertex {p[0]:.9g} {p[1]:.9g} {p[2]:.9g}\n")
            f.write(" endloop\nendfacet\n")
        f.write("endsolid torus\n")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("out_dir")
    ap.add_argument("--triangles", type=int, default=1_000_000)
    ap.add_argument("--ascii-triangles", type=int, default=200_000)
    args = ap.parse_args()

    out = Path(args.out_dir)
    out.mkdir(parents=True, exist_ok=True)
    rng = np.random.default_rng(1)

    tris = torus_triangles(args.triangles)
    write_binary(out / "torus_closed.stl", tris)
    write_binary(out / "torus_shuffled.stl", tris[rng.permutation(len(tris))])

    keep = rng.random(len(tris)) >= 0.01
    damaged = tris[keep].copy()
    flip = rng.random(len(damaged)) < 0.001
    damaged[flip] = damaged[flip][:, [0, 2, 1]]
    write_binary(out / "torus_damaged.stl", damaged)

    small = torus_triangles(args.ascii_triangles)
    write_ascii(out / "torus_closed_ascii.stl", small)

    print(f"torus_closed / shuffled: {len(tris):,} triangles")
    print(f"torus_damaged: {len(damaged):,} triangles ({(~keep).sum():,} removed, {flip.sum():,} flipped)")
    print(f"torus_closed_ascii: {len(small):,} triangles")
    print(f"analytic area {ANALYTIC_AREA:.6f}, analytic volume {ANALYTIC_VOLUME:.6f}")


if __name__ == "__main__":
    main()
