#!/usr/bin/env python3
"""data/ altindaki STL test dosyalarini uretir. Kullanim: python tools/gen_test_data.py"""
import struct
from pathlib import Path

VERTS = [
    (0, 0, 0), (1, 0, 0), (1, 1, 0), (0, 1, 0),
    (0, 0, 1), (1, 0, 1), (1, 1, 1), (0, 1, 1),
]
# Dis normale bakan (CCW) 12 ucgen: alt, ust, on, arka, sol, sag
FACES = [
    (0, 3, 2), (0, 2, 1),
    (4, 5, 6), (4, 6, 7),
    (0, 1, 5), (0, 5, 4),
    (3, 7, 6), (3, 6, 2),
    (0, 4, 7), (0, 7, 3),
    (1, 2, 6), (1, 6, 5),
]


def sub(a, b):
    return tuple(x - y for x, y in zip(a, b))


def cross(a, b):
    return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])


def normal(f):
    a, b, c = (VERTS[i] for i in f)
    return cross(sub(b, a), sub(c, a))   # kup icin zaten birim uzunlukta


def ascii_stl():
    out = ["solid unit cube"]
    for f in FACES:
        n = normal(f)
        out.append(f"  facet normal {n[0]:e} {n[1]:e} {n[2]:e}")
        out.append("    outer loop")
        for i in f:
            v = VERTS[i]
            out.append(f"      vertex {v[0]:e} {v[1]:e} {v[2]:e}")
        out.append("    endloop")
        out.append("  endfacet")
    out.append("endsolid unit cube")
    return ("\n".join(out) + "\n").encode("ascii")


def binary_stl(header_text):
    header = header_text.encode("ascii")[:80].ljust(80, b" ")
    out = bytearray(header)
    out += struct.pack("<I", len(FACES))
    for f in FACES:
        out += struct.pack("<3f", *normal(f))
        for i in f:
            out += struct.pack("<3f", *VERTS[i])
        out += struct.pack("<H", 0)
    return bytes(out)


def tris_of(faces):
    return [tuple(VERTS[i] for i in f) for f in faces]


def unit_normal(tri):
    a, b, c = tri
    n = cross(sub(b, a), sub(c, a))
    length = sum(x * x for x in n) ** 0.5
    return tuple(x / length for x in n) if length > 0 else (0.0, 0.0, 0.0)


def binary_from_tris(tris, header_text):
    out = bytearray(header_text.encode("ascii")[:80].ljust(80, b" "))
    out += struct.pack("<I", len(tris))
    for tri in tris:
        out += struct.pack("<3f", *unit_normal(tri))
        for v in tri:
            out += struct.pack("<3f", *v)
        out += struct.pack("<H", 0)
    return bytes(out)


if __name__ == "__main__":
    data = Path(__file__).resolve().parent.parent / "data"
    data.mkdir(exist_ok=True)
    (data / "cube_ascii.stl").write_bytes(ascii_stl())
    (data / "cube_binary.stl").write_bytes(binary_stl("meshkit binary unit cube"))
    # binary ama baslik "solid" ile basliyor: format tespitinde tuzak
    (data / "bad_header_solid.stl").write_bytes(binary_stl("solid exported by some CAD tool"))

    # --- bozuk mesh'ler (validation testleri) ---
    cube = tris_of(FACES)
    # 1) ust yuz (FACES[2], FACES[3]) yok: 4 boundary kenar, kapali degil
    (data / "open_cube.stl").write_bytes(binary_from_tris(cube[:2] + cube[4:], "open cube: top face missing"))
    # 2) ilk ucgenin yonu ters: 3 tutarsiz yonlu kenar
    flipped = [(cube[0][0], cube[0][2], cube[0][1])] + cube[1:]
    (data / "flipped_face.stl").write_bytes(binary_from_tris(flipped, "cube with one flipped face"))
    # 3) kup + kupten ayri, uc noktasi dogrusal (alani sifir) bir ucgen:
    #    1 degenerate ucgen, 3 boundary kenar, 2 bagli bilesen
    sliver = ((2.0, 0.0, 0.0), (3.0, 0.0, 0.0), (4.0, 0.0, 0.0))
    (data / "degenerate.stl").write_bytes(binary_from_tris(cube + [sliver], "cube plus a zero-area triangle"))
    # 4) uc ucgen ayni kenari paylasiyor (acik kitap): 1 non-manifold kenar, 6 boundary kenar
    book = [
        ((0.0, 0.0, 0.0), (1.0, 0.0, 0.0), (0.0, 1.0, 0.0)),
        ((0.0, 0.0, 0.0), (1.0, 0.0, 0.0), (0.0, -1.0, 0.0)),
        ((0.0, 0.0, 0.0), (1.0, 0.0, 0.0), (0.0, 0.0, 1.0)),
    ]
    (data / "non_manifold.stl").write_bytes(binary_from_tris(book, "three triangles sharing one edge"))
    print("written to", data)
