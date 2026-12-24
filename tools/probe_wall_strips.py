"""Host-only geometric error probe for fitting affine OBJs to Doorway A.

Each fit gets perfect visibility and a free fractional translation. Real
OBJs have a fixed center and a finite source rectangle. Fits are therefore
optimistic. Run with NumPy using python3 tools/probe_wall_strips.py.
"""
from itertools import product
from pathlib import Path
from PIL import Image

import numpy as np


def fit(u, y, uv, width, height):
    # Align horizontal cuts to the outside of each screen half. Stack
    # 64-pixel-high bounds around the horizon like the renderer.
    group = (u // width) * 10 + np.floor((y + (height * 3 - 160) / 2) / height)
    _, ids = np.unique(group, return_inverse=True)
    ids = ids.ravel()

    def total(values):
        return np.bincount(ids, weights=values)

    count = total(np.ones_like(u))
    x0, y0 = total(u) / count, total(y) / count
    dx, dy = u - x0[ids], y - y0[ids]
    xx, xy, yy = total(dx * dx), total(dx * dy), total(dy * dy)
    normal = np.stack((xx, xy, xy, yy), axis=1).reshape(-1, 2, 2)
    rhs = np.stack([total(d * uv[:, k]) for d in (dx, dy) for k in range(2)], axis=1)
    slope = np.linalg.pinv(normal, hermitian=True) @ rhs.reshape(-1, 2, 2)
    matrix = np.rint(slope * 256) / 256
    center = np.stack([total(v) / count for v in uv.T], axis=1)
    estimate = center[ids] + dx[:, None] * matrix[ids, 0] + dy[:, None] * matrix[ids, 1]
    return estimate, len(count)


def rays(x, z, pitch, fov, side):
    # Pixel-center intersections of the X = +/-8 side planes in room A.
    angle = np.deg2rad(pitch)
    c, s = np.cos(angle), np.sin(angle)
    focal = 80 / np.tan(np.deg2rad(fov / 2))
    y, u = np.indices((160, 120), dtype=float) + .5
    scale = (8 - side * x) / u
    a = 11 - scale * (focal * s + (80 - y) * c)
    b = z + scale * (focal * c - (80 - y) * s)
    hit = (a >= 0) & (a < 20.5) & (b >= 0) & (b < 16)
    if side > 0:
        b = 16 - b
    return u[hit], y[hit], np.stack((a[hit] * (64/20.5), b[hit] * 4), axis=1)


def main():
    sheet = Path(__file__).resolve().parents[1] / "gfx/lava-castle/walls.png"
    images = np.asarray(Image.open(sheet))[:64, 128:]

    def shade(points, side):
        row, col = np.clip(np.floor(points).astype(int).T, 0, 63)
        return images[row, col + (64 if side > 0 else 0)]

    shapes = [(64, 64), (32, 64), (16, 64), (8, 32)]
    for fov in (60, 90):
        errors = np.zeros((len(shapes), 4))
        slots = []
        for x, z, angle in product((-6, -3, 0, 3, 6), (0, 2, 4, 8, 12), (-25, -10, 0, 10, 25)):
            n = np.zeros(len(shapes), dtype=int)
            for side in (-1, 1):
                u, y, uv = rays(x, z, angle, fov, side)
                if not len(u):
                    continue
                color = shade(uv, side)
                for k, shape in enumerate(shapes):
                    approx, num = fit(u, y, uv, *shape)
                    n[k] += num
                    err = np.linalg.norm(approx - uv, axis=1)
                    errors[k] += len(err), err.sum(), (err > .5).sum(), (color != shade(approx, side)).sum()
            slots.append(n)
        print(f"FOV {fov}, 125 poses, {int(errors[0, 0]):,} visible wall pixels")
        print("bounds   mean UV  >0.5 texel  wrong shade  matrices p50/p95/max")
        for k, (w, h) in enumerate(shapes):
            pixels, dist, large, changed = errors[k]
            quantiles = np.percentile(np.array(slots)[:, k], [50, 95, 100], method="higher")
            print(f"{w:2}x{h}    {dist/pixels:.3f}     {large/pixels:6.2%}       "
                  f"{changed/pixels:6.2%}       {'/'.join(map(str, quantiles))}")


if __name__ == "__main__":
    main()
