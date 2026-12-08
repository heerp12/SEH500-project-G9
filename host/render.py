"""
render.py - live display of the fields streamed by the K64F.

  python render.py [--pkg silo|water] [--period 2000] [--port COM5]

2-D package: one heat map per channel, nodes drawn as dots (x = failed read).
3-D package: three orthogonal slices (XY, XZ, YZ) through the hottest voxel,
             with the argmax marked.
Keys: s = next scene, h = random hot spot, c = clear hot spots,
      i = toggle IDW implementation (C / asm), q = quit.

AI notice: drafted with Claude (Anthropic) on 2026-11-25, reviewed by the team.
"""
import argparse
import json
import os
import queue
import random

import matplotlib.pyplot as plt
import numpy as np

import protocol as P
from link import Link

HERE = os.path.dirname(os.path.abspath(__file__))
PKG_IDS = {"water": 1, "silo": 2}


def load_pkg(name):
    with open(os.path.join(HERE, "..", "packages", f"{name}.json")) as f:
        return json.load(f)


def extent(pkg, ax_a, ax_b):
    g = pkg["grid"]
    n = (g["nx"], g["ny"], g["nz"])
    lo = [g["origin"][i] - g["step"][i] / 2 for i in range(3)]
    hi = [g["origin"][i] + g["step"][i] * (n[i] - 0.5) for i in range(3)]
    return [lo[ax_a], hi[ax_a], lo[ax_b], hi[ax_b]]


class Viewer:
    def __init__(self, link, pkg):
        self.link, self.pkg, self.impl, self.scene = link, pkg, 1, 0
        n_ch = len(pkg["channels"])
        ncol = n_ch if pkg["dim"] == 2 else 3
        self.fig, axs = plt.subplots(1, ncol, figsize=(5 * ncol, 4.6))
        self.axs = np.atleast_1d(axs)
        self.ims, self.cbs = {}, {}
        self.fig.canvas.mpl_connect("key_press_event", self.on_key)
        self.title = self.fig.suptitle("waiting for data ...")

    def on_key(self, ev):
        L, g = self.link, self.pkg["grid"]
        if ev.key == "s":
            self.scene = (self.scene + 1) % len(self.pkg["sim"]["scenes"])
            L.send(P.cmd_set_scene(self.scene))
        elif ev.key == "h":
            p = [g["origin"][i] + random.random() * g["step"][i] * (n - 1)
                 for i, n in enumerate((g["nx"], g["ny"], g["nz"]))]
            d = self.pkg["sim"]["hot_default"]
            L.send(P.cmd_add_hotspot(*p, d["amp"], d["sigma"]))
        elif ev.key == "c":
            L.send(P.cmd(P.CLEAR_HOTSPOTS))
        elif ev.key == "i":
            self.impl ^= 1
            L.send(P.cmd_set_impl(self.impl))
        elif ev.key == "q":
            plt.close(self.fig)

    def show(self, hdr, arr):
        ch = self.pkg["channels"][hdr["ch"]]
        kz, ky, kx = np.unravel_index(hdr["argmax"], arr.shape)
        nodes = self.pkg["nodes"]
        raw = hdr["raw"].get(hdr["ch"])
        ok = [n["status"] == 0 for n in raw["nodes"]] if raw else [True] * len(nodes)
        if self.pkg["dim"] == 2:
            views = [(hdr["ch"], arr[0], 0, 1, "x (m)", "y (m)", None)]
        else:
            views = [(0, arr[kz], 0, 1, "x (m)", "y (m)", ("z", kz)),
                     (1, arr[:, ky, :], 0, 2, "x (m)", "z (m)", ("y", ky)),
                     (2, arr[:, :, kx], 1, 2, "y (m)", "z (m)", ("x", kx))]
        g = self.pkg["grid"]
        for idx, img, a, b, xl, yl, cut in views:
            ax = self.axs[idx]
            key = (hdr["ch"], idx)
            if key not in self.ims:
                ax.set_xlabel(xl)
                ax.set_ylabel(yl)
                self.ims[key] = ax.imshow(img, origin="lower", extent=extent(self.pkg, a, b),
                                          cmap=ch["cmap"], vmin=ch["vmin"], vmax=ch["vmax"],
                                          interpolation="nearest", aspect="auto")
                self.fig.colorbar(self.ims[key], ax=ax, label=f"{ch['name']} ({ch['unit']})")
                xs = [n[["x", "y", "z"][a]] for n in nodes]
                ys = [n[["x", "y", "z"][b]] for n in nodes]
                ax._nodes = ax.scatter(xs, ys, s=25, c="w", edgecolors="k")
                ax._mark, = ax.plot([], [], "c+", ms=16, mew=2)
            self.ims[key].set_data(img)
            ax._nodes.set_facecolors(["w" if o else "r" for o in ok])
            pos = [g["origin"][i] + g["step"][i] * k for i, k in enumerate((kx, ky, kz))]
            ax._mark.set_data([pos[a]], [pos[b]])
            t = ch["name"] if cut is None else f"slice {cut[0]} = {g['origin']['xyz'.index(cut[0])] + g['step']['xyz'.index(cut[0])] * cut[1]:.1f} m"
            ax.set_title(t)
        self.title.set_text(
            f"{self.pkg['name']}  field #{hdr['field_id']}  {'asm' if hdr['impl'] else 'C'} IDW "
            f"{hdr['gen_cycles'] / 120e3:.2f} ms  nodes {hdr['n_valid']}/{len(nodes)}  "
            f"max {hdr['max']:.2f} {ch['unit']}  [s]cene [h]otspot [c]lear [i]mpl")

    def loop(self):
        plt.ion()
        plt.show()
        while plt.fignum_exists(self.fig.number):
            try:
                while True:
                    self.show(*self.link.fields.get_nowait())
            except queue.Empty:
                pass
            plt.pause(0.1)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--pkg", choices=PKG_IDS.keys(), default="silo")
    ap.add_argument("--period", type=int, default=2000)
    ap.add_argument("--port")
    a = ap.parse_args()
    link = Link(a.port)
    pkg = load_pkg(a.pkg)
    link.command(P.cmd(P.STOP))
    if link.command(P.cmd_set_package(PKG_IDS[a.pkg])) != 0:
        raise SystemExit("SET_PACKAGE failed")
    link.command(P.cmd_set_period(a.period))
    link.command(P.cmd(P.START))
    try:
        Viewer(link, pkg).loop()
    finally:
        link.send(P.cmd(P.STOP))
        link.close()


if __name__ == "__main__":
    main()
