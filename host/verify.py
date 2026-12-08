"""
verify.py - end-to-end checks and metrics for the report.

  python verify.py idw      [--pkg silo] [--rounds 10]
        Recompute every received field with numpy from the RAW_SAMPLE values
        and the node positions in packages/<pkg>.json; report max |error|.
        Runs once with the C implementation and once with the assembly one,
        and prints the cycle counts of both (speed comparison).

  python verify.py hotspot  [--pkg silo] [--trials 10]
        Injects one hot spot at a random known position (no noise), waits for
        the next field and measures the distance between the field maximum
        and the true centre (hot-spot localisation accuracy) and the RMSE
        against the noise-free true field.

AI notice: drafted with Claude (Anthropic) on 2026-11-25, reviewed by the team.
"""
import argparse
import json
import os
import random
import time

import numpy as np

import protocol as P
from link import Link

HERE = os.path.dirname(os.path.abspath(__file__))
PKG_IDS = {"water": 1, "silo": 2}
CPU_HZ = 120e6
EPS = 1e-6


def load_pkg(name):
    with open(os.path.join(HERE, "..", "packages", f"{name}.json")) as f:
        return json.load(f)


def grid_points(pkg):
    g = pkg["grid"]
    xs = [g["origin"][i] + g["step"][i] * np.arange(n, dtype=np.float32)
          for i, n in enumerate((g["nx"], g["ny"], g["nz"]))]
    z, y, x = np.meshgrid(xs[2], xs[1], xs[0], indexing="ij")   # shape (nz, ny, nx)
    return np.stack([x, y, z], axis=-1)


def idw_numpy(pkg, raw):
    """Reference IDW (p = 2) on the package grid from one RAW_SAMPLE."""
    nodes = pkg["nodes"]
    ok = [n for n in raw["nodes"] if n["status"] == 0]
    pos = np.array([[nodes[n["slot"]][k] for k in "xyz"] for n in ok], dtype=np.float64)
    val = np.array([n["value"] for n in ok], dtype=np.float64)
    pts = grid_points(pkg).astype(np.float64)
    d2 = ((pts[..., None, :] - pos) ** 2).sum(-1)              # (nz, ny, nx, n)
    w = 1.0 / np.maximum(d2, EPS)
    out = (w * val).sum(-1) / w.sum(-1)
    hit = d2 < EPS                                             # voxel on a node
    if hit.any():
        idx = np.argmax(hit, axis=-1)
        out = np.where(hit.any(-1), val[idx], out)
    return out


def true_field(pkg, ch, hotspots, now):
    """Noise-free model value (same formula as sim_model.c)."""
    s, pts = pkg["sim"], grid_points(pkg).astype(np.float64)
    v = s["base"][ch] + pts @ np.array(s["grad"][ch])
    acc = 0.0
    for h in hotspots:
        amp = min(h["amp"] + h["rate_per_min"] * (now - h["t0"]) / 60.0, s["amp_max"])
        d2 = ((pts - [h["x"], h["y"], h["z"]]) ** 2).sum(-1)
        acc = acc + amp * np.exp(-d2 / (2 * h["sigma"] ** 2))
    return v + s["gain"][ch] * acc


def next_field(link, timeout=10):
    return link.fields.get(timeout=timeout)


def drain(link):
    while not link.fields.empty():
        link.fields.get_nowait()


def check_idw(link, pkg, rounds):
    cycles = {}
    for impl, name in ((0, "C"), (1, "asm")):
        link.command(P.cmd(P.STOP))
        link.command(P.cmd_set_impl(impl))
        drain(link)
        link.command(P.cmd(P.START))
        errs, cyc = [], []
        while len(errs) < rounds:
            hdr, arr = next_field(link)
            if hdr["impl"] != impl:
                continue
            ref = idw_numpy(pkg, hdr["raw"][hdr["ch"]])
            errs.append(np.abs(arr - ref).max())
            cyc.append(hdr["gen_cycles"])
        cycles[name] = np.array(cyc)
        print(f"{name:3s}: max |K64F - numpy| = {max(errs):.2e}   "
              f"gen cycles mean {np.mean(cyc):.0f} (= {np.mean(cyc) / CPU_HZ * 1e3:.3f} ms), "
              f"min {min(cyc)}, max {max(cyc)}")
    link.command(P.cmd(P.STOP))
    print(f"speed-up asm vs C: {cycles['C'].mean() / cycles['asm'].mean():.2f} x")


def check_hotspot(link, pkg, trials, period):
    g, d = pkg["grid"], pkg["sim"]["hot_default"]
    link.command(P.cmd(P.STOP))
    link.command(P.cmd_set_noise(0.0, 0.0))
    link.command(P.cmd_set_period(period))
    dists, rmses = [], []
    for t in range(trials):
        link.command(P.cmd(P.CLEAR_HOTSPOTS))
        c = [g["origin"][i] + (0.15 + 0.7 * random.random()) * g["step"][i] * (n - 1)
             for i, n in enumerate((g["nx"], g["ny"], g["nz"]))]
        amp = 3 * d["amp"]                 # clearly above the background gradient
        link.command(P.cmd_add_hotspot(*c, amp, d["sigma"]))
        t0 = time.time()
        drain(link)
        link.command(P.cmd(P.START))
        hdr, arr = next_field(link)
        while hdr["ch"] != 0:
            hdr, arr = next_field(link)
        link.command(P.cmd(P.STOP))
        k = np.unravel_index(hdr["argmax"], arr.shape)
        p = [g["origin"][i] + g["step"][i] * k[2 - i] for i in range(3)]
        dist = float(np.linalg.norm(np.subtract(p, c)))
        hs = [dict(x=c[0], y=c[1], z=c[2], amp=amp, sigma=d["sigma"],
                   rate_per_min=d["rate_per_min"], t0=t0)]
        rmse = float(np.sqrt(((arr - true_field(pkg, 0, hs, time.time())) ** 2).mean()))
        dists.append(dist)
        rmses.append(rmse)
        print(f"trial {t}: true ({c[0]:.2f}, {c[1]:.2f}, {c[2]:.2f})  max at "
              f"({p[0]:.2f}, {p[1]:.2f}, {p[2]:.2f})  error {dist:.2f} m  RMSE {rmse:.3f}")
    link.command(P.cmd_set_noise(1.0, 0.0))
    print(f"localisation error mean {np.mean(dists):.2f} m, max {np.max(dists):.2f} m; "
          f"RMSE mean {np.mean(rmses):.3f}  (node spacing limits the resolution)")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("what", choices=["idw", "hotspot"])
    ap.add_argument("--pkg", choices=PKG_IDS.keys(), default="silo")
    ap.add_argument("--rounds", type=int, default=10)
    ap.add_argument("--trials", type=int, default=10)
    ap.add_argument("--period", type=int, default=2000)
    ap.add_argument("--port")
    a = ap.parse_args()
    pkg = load_pkg(a.pkg)
    link = Link(a.port)
    try:
        link.command(P.cmd(P.STOP))
        if link.command(P.cmd_set_package(PKG_IDS[a.pkg])) != 0:
            raise SystemExit("SET_PACKAGE failed")
        link.command(P.cmd_set_period(a.period))
        if a.what == "idw":
            check_idw(link, pkg, a.rounds)
        else:
            check_hotspot(link, pkg, a.trials, a.period)
    finally:
        link.send(P.cmd(P.STOP))
        link.close()


if __name__ == "__main__":
    main()
