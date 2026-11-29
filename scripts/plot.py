#!/usr/bin/env python3
"""Plots and summary tables from the CSVs of scripts/bench.sh.

    python3 scripts/plot.py results/<host>

Writes results/<host>/figures/*.{pdf,png} and results/<host>/summary.md.
Needs numpy, pandas, matplotlib.
"""
import sys
from pathlib import Path

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt  # noqa: E402
import numpy as np  # noqa: E402
import pandas as pd  # noqa: E402

# Fixed colour per backend (validated categorical slots 1-3; seq is the
# reference, drawn in neutral grey). Markers give a second encoding.
STYLE = {
    "seq": dict(color="#52514e", marker="s"),
    "pthreads": dict(color="#2a78d6", marker="o"),
    "openmp": dict(color="#eb6834", marker="^"),
    "cilk": dict(color="#1baf7a", marker="D"),
}
GRAPH_ORDER = ["k49_norm_10NN", "com-Amazon", "coPapersDBLP"]
# Phases and graphs: categorical slots 1-5 in fixed order (validated).
SLOTS = ["#2a78d6", "#eb6834", "#1baf7a", "#eda100", "#e87ba4"]
PHASE_STYLE = {
    ph: dict(color=c, marker=m)
    for ph, c, m in zip(["P", "attraction", "tree_build", "centers_of_mass", "walk"], SLOTS,
                        ["o", "s", "^", "v", "D"])
}
GRAPH_STYLE = {g: dict(color=c, marker=m) for g, c, m in zip(GRAPH_ORDER, SLOTS, ["o", "s", "^"])}
PHASES = ["P", "attraction", "tree_build", "centers_of_mass", "walk"]
INK, MUTED, GRID = "#0b0b0b", "#52514e", "#e4e3df"

plt.rcParams.update({
    "figure.dpi": 110, "savefig.dpi": 200, "font.size": 9,
    "axes.edgecolor": MUTED, "axes.labelcolor": INK, "axes.titlesize": 9.5,
    "axes.spines.top": False, "axes.spines.right": False,
    "axes.grid": True, "grid.color": GRID, "grid.linewidth": 0.6,
    "xtick.color": MUTED, "ytick.color": MUTED, "legend.frameon": False,
    "lines.linewidth": 2, "lines.markersize": 5,
})


def load(path):
    if not path.exists():
        return None
    df = pd.read_csv(path)
    df["metric"] = df["metric"].str.strip()
    return df


def best(df, keys):
    """Minimum over repetitions of each configuration."""
    return df.groupby(keys + ["metric"], as_index=False)["value"].min()


def save(fig, out, name):
    out.mkdir(parents=True, exist_ok=True)
    for ext in ("pdf", "png"):
        fig.savefig(out / f"{name}.{ext}", bbox_inches="tight")
    plt.close(fig)
    print("  wrote", out / name)


def graphs_in(df):
    return [g for g in GRAPH_ORDER if g in set(df.graph)] + sorted(set(df.graph) - set(GRAPH_ORDER))


def plot_scaling(df, out, md):
    b = best(df, ["graph", "backend", "threads"])
    graphs = graphs_in(b)
    # time vs threads, one panel per (graph, phase)
    fig, axes = plt.subplots(len(graphs), len(PHASES), figsize=(2.3 * len(PHASES), 2.1 * len(graphs)),
                             squeeze=False)
    for r, g in enumerate(graphs):
        for c, ph in enumerate(PHASES):
            ax = axes[r][c]
            d = b[(b.graph == g) & (b.metric == ph)]
            seq = d[d.backend == "seq"].value
            for be in ["pthreads", "openmp", "cilk"]:
                e = d[d.backend == be].sort_values("threads")
                if len(e):
                    ax.plot(e.threads, e.value * 1e3, label=be, **STYLE[be])
            if len(seq):
                t1 = seq.iloc[0] * 1e3
                p = np.array(sorted(set(d.threads)))
                ax.plot(p, t1 / p, ls="--", lw=1, color=MUTED, label="seq / p")
                ax.axhline(t1, lw=1, color=STYLE["seq"]["color"], ls=":", label="seq")
            ax.set_xscale("log", base=2)
            ax.set_yscale("log")
            if r == 0:
                ax.set_title(ph)
            if c == 0:
                ax.set_ylabel(f"{g}\ntime [ms]")
            if r == len(graphs) - 1:
                ax.set_xlabel("threads p")
    axes[0][-1].legend(loc="upper left", bbox_to_anchor=(1.02, 1))
    fig.tight_layout()
    save(fig, out, "scaling_time")

    # speedup over seq, per phase, at every p (one row per graph)
    fig, axes = plt.subplots(1, len(graphs), figsize=(3.4 * len(graphs), 2.8), squeeze=False)
    for c, g in enumerate(graphs):
        ax = axes[0][c]
        d = b[b.graph == g]
        pmax = d.threads.max()
        for ph in PHASES:
            seq = d[(d.backend == "seq") & (d.metric == ph)].value
            e = d[(d.backend == "openmp") & (d.metric == ph)].sort_values("threads")
            if len(seq) and len(e):
                ax.plot(e.threads, seq.iloc[0] / e.value, label=ph, **PHASE_STYLE[ph])
        p = np.array(sorted(set(d.threads)))
        ax.plot(p, p, ls="--", lw=1, color=MUTED, label="ideal")
        ax.set_xscale("log", base=2)
        ax.set_title(g)
        ax.set_xlabel("threads p")
        ax.set_ylim(0, pmax * 1.05)
    axes[0][0].set_ylabel("speedup T_seq / T_p (openmp)")
    axes[0][-1].legend(loc="upper left", bbox_to_anchor=(1.02, 1))
    fig.tight_layout()
    save(fig, out, "scaling_speedup")

    # summary tables
    md.append("## Phase times (min over repetitions, ms)\n")
    for g in graphs:
        d = b[b.graph == g]
        n, nnz = int(df[df.graph == g].n.iloc[0]), int(df[df.graph == g].nnz.iloc[0])
        md.append(f"### {g} (n = {n:,}, nnz = {nnz:,})\n")
        cols = sorted(set(zip(d.backend, d.threads)), key=lambda x: (list(STYLE).index(x[0]), x[1]))
        phases = [m for m in d.metric.unique() if not m.startswith(("err_", "cells_"))]
        md.append("| phase | " + " | ".join(f"{be} p={p}" for be, p in cols) + " |")
        md.append("|---|" + "---:|" * len(cols))
        for ph in phases:
            row = []
            for be, p in cols:
                v = d[(d.backend == be) & (d.threads == p) & (d.metric == ph)].value
                row.append(f"{v.iloc[0] * 1e3:.2f}" if len(v) else "")
            md.append(f"| {ph} | " + " | ".join(row) + " |")
        md.append("")

    # time vs problem size, at p = 1 (seq) and p = max (openmp)
    fig, axes = plt.subplots(1, 2, figsize=(7.4, 2.9))
    sizes = df.groupby("graph")[["n", "nnz"]].first()
    for ax, (be, sel) in zip(axes, [("seq", None), ("openmp", "max")]):
        d = b[b.backend == be]
        if sel == "max":
            d = d[d.threads == d.threads.max()]
        for ph in PHASES:
            e = d[d.metric == ph].set_index("graph")
            gs = [g for g in graphs if g in e.index]
            x = [sizes.loc[g, "nnz"] if ph in ("P", "attraction") else sizes.loc[g, "n"] for g in gs]
            ax.plot(x, e.loc[gs].value * 1e3, label=ph, **PHASE_STYLE[ph])
        ax.set_xscale("log")
        ax.set_yscale("log")
        ax.set_xlabel("size: nnz for P and attraction, n otherwise")
        ax.set_title(f"{be}" + (f", p = {int(d.threads.max())}" if sel else ""))
    axes[0].set_ylabel("time [ms]")
    axes[1].legend(loc="upper left", bbox_to_anchor=(1.02, 1))
    fig.tight_layout()
    save(fig, out, "size")


def plot_leaf(df, out, md):
    b = best(df, ["graph", "backend", "threads", "leaf"])
    graphs = graphs_in(b)
    fig, axes = plt.subplots(2, len(graphs), figsize=(3.3 * len(graphs), 5.0), squeeze=False,
                             sharex=True)
    md.append("## Leaf capacity m (openmp, all threads; min ms)\n")
    md.append("| graph | m | tree_build | centers_of_mass | walk | cells/point |")
    md.append("|---|---:|---:|---:|---:|---:|")
    for c, g in enumerate(graphs):
        d = b[(b.graph == g) & (b.backend == "openmp")]
        for ph in ["walk", "tree_build", "centers_of_mass"]:
            e = d[d.metric == ph].sort_values("leaf")
            axes[0][c].plot(e.leaf, e.value * 1e3, label=ph, **PHASE_STYLE[ph])
        s = b[(b.graph == g) & (b.backend == "seq") & (b.metric == "walk")].sort_values("leaf")
        if len(s):
            axes[0][c].plot(s.leaf, s.value * 1e3, marker="s", color=MUTED, ls=":", label="walk (seq)")
        v = d[d.metric == "cells_per_point"].sort_values("leaf")
        axes[1][c].plot(v.leaf, v.value, marker="o", color=STYLE["pthreads"]["color"])
        axes[0][c].set_title(g)
        axes[0][c].set_yscale("log")
        axes[1][c].set_xscale("log", base=2)
        axes[1][c].set_xlabel("leaf capacity m")
        for m in sorted(d.leaf.unique()):
            row = [d[(d.leaf == m) & (d.metric == k)].value for k in
                   ("tree_build", "centers_of_mass", "walk", "cells_per_point")]
            f = [f"{x.iloc[0] * 1e3:.2f}" if len(x) else "" for x in row[:3]]
            md.append(f"| {g} | {m} | " + " | ".join(f) + f" | {row[3].iloc[0]:.0f} |")
    axes[0][0].set_ylabel("time [ms]")
    axes[1][0].set_ylabel("cells visited per point")
    axes[0][-1].legend(loc="upper left", bbox_to_anchor=(1.02, 1))
    fig.tight_layout()
    md.append("")
    save(fig, out, "leaf")


def plot_theta(df, out, md):
    b = best(df, ["graph", "backend", "threads", "theta"])
    graphs = graphs_in(b)
    fig, axes = plt.subplots(1, 2, figsize=(7.4, 2.9))
    md.append("## Opening angle theta (openmp, all threads)\n")
    md.append("| graph | theta | walk [ms] | cells/point | Frep error | Z error |")
    md.append("|---|---:|---:|---:|---:|---:|")
    for g in graphs:
        st = GRAPH_STYLE.get(g, dict(color=MUTED, marker="x"))
        d = b[b.graph == g]
        w = d[d.metric == "walk"].set_index("theta").value
        ef = d[d.metric == "err_frep"].set_index("theta").value
        ez = d[d.metric == "err_z"].set_index("theta").value
        cp = d[d.metric == "cells_per_point"].set_index("theta").value
        th = sorted(w.index)
        axes[0].plot(th, w.loc[th] * 1e3, label=g, **st)
        axes[1].plot(w.loc[th] * 1e3, ef.loc[th], label=g, **st)
        for t in th:
            axes[1].annotate(f"{t:g}", (w.loc[t] * 1e3, ef.loc[t]), fontsize=6.5, color=MUTED,
                             xytext=(3, 3), textcoords="offset points")
            md.append(f"| {g} | {t:g} | {w.loc[t] * 1e3:.2f} | {cp.loc[t]:.0f} | "
                      f"{ef.loc[t]:.2e} | {ez.loc[t]:.2e} |")
    axes[0].set_xlabel("theta")
    axes[0].set_ylabel("walk time [ms]")
    axes[0].set_yscale("log")
    axes[1].set_xlabel("walk time [ms] (labels: theta)")
    axes[1].set_ylabel("Frep error vs reference")
    axes[1].set_xscale("log")
    axes[1].set_yscale("log")
    axes[1].legend(loc="upper left", bbox_to_anchor=(1.02, 1))
    fig.tight_layout()
    md.append("\nThe reference is Barnes-Hut at theta = 0.1, so errors below ~1e-4 are not resolved.\n")
    save(fig, out, "theta")


def plot_crossover(df, out, md):
    sub = df[df.nnz == 0]  # --subset runs: repulsion only
    b = best(sub, ["backend", "threads", "n"])
    fig, ax = plt.subplots(figsize=(4.6, 3.1))
    md.append("## Direct O(n^2) vs Barnes-Hut (k49 subsets, openmp)\n")
    md.append("| threads | n | direct [ms] | BH: tree+com+walk [ms] | direct / BH |")
    md.append("|---:|---:|---:|---:|---:|")
    for p, ls in zip(sorted(b.threads.unique()), ["-", "--"]):
        d = b[b.threads == p]
        piv = d.pivot_table(index="n", columns="metric", values="value")
        bh = piv[["tree_build", "centers_of_mass", "walk"]].sum(axis=1)
        ax.plot(piv.index, piv["direct"] * 1e3, ls=ls, marker="o", color=STYLE["openmp"]["color"],
                label=f"direct, p={p}")
        ax.plot(piv.index, bh * 1e3, ls=ls, marker="D", color=STYLE["pthreads"]["color"],
                label=f"Barnes-Hut, p={p}")
        for n in piv.index:
            md.append(f"| {p} | {n} | {piv.loc[n, 'direct'] * 1e3:.3f} | {bh.loc[n] * 1e3:.3f} | "
                      f"{piv.loc[n, 'direct'] / bh.loc[n]:.2f} |")
        faster = piv.index[(piv["direct"] < bh).values]
        if len(faster):
            md.append(f"\np = {p}: direct is faster up to n = {faster.max()}.\n")
    ax.set_xscale("log")
    ax.set_yscale("log")
    ax.set_xlabel("n (points)")
    ax.set_ylabel("repulsion time [ms]")
    ax.set_title("k49_norm_10NN subsets")
    ax.legend()
    fig.tight_layout()
    save(fig, out, "crossover")
    full = best(df[df.nnz > 0], ["backend", "threads"])
    if len(full):
        md.append("Full k49 (n = 38,547), min ms:\n")
        md.append("| backend | threads | Barnes-Hut (tree+com+walk) | direct | direct / BH |")
        md.append("|---|---:|---:|---:|---:|")
        for (be, p), d in full.groupby(["backend", "threads"]):
            v = d.set_index("metric").value
            bh = v[["tree_build", "centers_of_mass", "walk"]].sum()
            md.append(f"| {be} | {p} | {bh * 1e3:.2f} | {v['direct'] * 1e3:.2f} | {v['direct'] / bh:.1f} |")
        md.append("")


def plot_grain(df, out, md):
    graphs = graphs_in(df)
    fig, axes = plt.subplots(2, len(graphs), figsize=(3.6 * len(graphs), 5.2), squeeze=False)
    for c, g in enumerate(graphs):
        d = df[df.graph == g]
        # walk vs point grain (row_chunk at its default)
        dw = best(d[d.row_chunk == d.row_chunk.mode().iloc[0]], ["backend", "point_grain"])
        dr = best(d[d.point_grain == d.point_grain.mode().iloc[0]], ["backend", "row_chunk"])
        for be in ["pthreads", "openmp", "cilk"]:
            e = dw[(dw.backend == be) & (dw.metric == "walk")].sort_values("point_grain")
            if len(e):
                axes[0][c].plot(e.point_grain, e.value * 1e3, label=be, **STYLE[be])
            e = dr[(dr.backend == be) & (dr.metric == "attraction")].sort_values("row_chunk")
            if len(e):
                axes[1][c].plot(e.row_chunk, e.value * 1e3, label=be, **STYLE[be])
        axes[0][c].set_title(g)
        axes[0][c].set_xlabel("points per work block (walk)")
        axes[1][c].set_xlabel("nonzeros per row chunk (attraction)")
        for r in range(2):
            axes[r][c].set_xscale("log", base=2)
    axes[0][0].set_ylabel("walk time [ms]")
    axes[1][0].set_ylabel("attraction time [ms]")
    axes[0][-1].legend(loc="upper left", bbox_to_anchor=(1.02, 1))
    fig.tight_layout()
    save(fig, out, "grain")


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    res = Path(sys.argv[1])
    out = res / "figures"
    md = [f"# Measurements: {res.name}\n"]
    if (res / "machine.txt").exists():
        md += ["```", (res / "machine.txt").read_text().strip(), "```", ""]
    for name, fn in [("scaling", plot_scaling), ("leaf", plot_leaf), ("theta", plot_theta),
                     ("crossover", plot_crossover), ("grain", plot_grain)]:
        df = load(res / f"{name}.csv")
        if df is not None and len(df):
            fn(df, out, md)
    (res / "summary.md").write_text("\n".join(md) + "\n")
    print("  wrote", res / "summary.md")


if __name__ == "__main__":
    main()
