#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Turn the real benchmark_raw.csv into a summary table, Markdown and charts.
Uses matplotlib (Anaconda Python here), never invents timings.
"""
from pathlib import Path
import csv, statistics
import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
import numpy as np

ROOT = Path(__file__).resolve().parents[1]
PERF = ROOT / "docs" / "performance"
raw_path = PERF / "benchmark_raw.csv"
rows = list(csv.DictReader(raw_path.open(encoding="utf-8")))
groups = {}
for r in rows:
    key = (r["density"], int(r["n"]), int(r["m"]))
    groups.setdefault(key, []).append(r)

summary = []
for (density, n, m), g in sorted(groups.items(), key=lambda kv: (kv[0][0] != "sparse", kv[0][1])):
    k = [float(x["kruskal_us"]) for x in g]
    p = [float(x["prim_us"]) for x in g]
    assert all(abs(float(x["kruskal_cost"]) - float(x["prim_cost"])) < 1e-6 for x in g)
    assert all(x["kruskal_selected"] == x["prim_selected"] == str(n - 1) for x in g)
    summary.append({
        "density": density, "n": n, "m": m, "repeats": len(g),
        "kruskal_median_us": round(statistics.median(k), 3),
        "prim_median_us": round(statistics.median(p), 3),
        "kruskal_mean_us": round(statistics.mean(k), 3),
        "prim_mean_us": round(statistics.mean(p), 3),
        "kruskal_min_us": round(min(k), 3),
        "prim_min_us": round(min(p), 3),
        "kruskal_max_us": round(max(k), 3),
        "prim_max_us": round(max(p), 3),
        "prim_over_kruskal_median": round(statistics.median(p) / statistics.median(k), 3),
        "kruskal_operations": g[0]["kruskal_operations"],
        "prim_operations": g[0]["prim_operations"],
        "kruskal_comparisons": g[0]["kruskal_comparisons"],
        "prim_comparisons": g[0]["prim_comparisons"],
        "total_cost": g[0]["kruskal_cost"],
    })

fields = list(summary[0].keys())
with (PERF / "benchmark_summary.csv").open("w", newline="", encoding="utf-8-sig") as f:
    w = csv.DictWriter(f, fieldnames=fields); w.writeheader(); w.writerows(summary)

md = ["# 真实性能测试汇总（由 benchmark_summary.csv 自动生成）", "",
      "运行环境：Windows、MSVC 19.51（Release / Ninja）、C17；时间为算法核心执行时间（关闭步骤采集），单位 μs；每个数据点 7 次重复，取中位数，范围为中位数所在组的最小–最大。", "",
      "| 密度 | 城市数 n | 道路数 m | Kruskal 中位 (μs) | Prim 中位 (μs) | Kruskal 范围 (μs) | Prim 范围 (μs) | Prim/Kruskal |",
      "|---|---:|---:|---:|---:|---|---|---:|---:|"]
for s in summary:
    md.append("| %s | %d | %d | %.3f | %.3f | %.3f–%.3f | %.3f–%.3f | %.3f |" % (
        "稀疏" if s["density"] == "sparse" else "稠密", s["n"], s["m"], s["kruskal_median_us"], s["prim_median_us"],
        s["kruskal_min_us"], s["kruskal_max_us"], s["prim_min_us"], s["prim_max_us"], s["prim_over_kruskal_median"]))
md += ["", "说明：两算法的操作计数口径不同（Kruskal 为排序比较+Find+边考察；Prim 为邻接扫描+堆 Push/Pop+松弛），不应直接比较该数值。表中时间为真实机器测量；稀疏图 Kruskal 较快，稠密图随着边数增加 Prim 逐渐更快，详见耗时比图。", ""]
(PERF / "benchmark_summary.md").write_text("\n".join(md) + "\n", encoding="utf-8")

# ---- chart styling ----
plt.rcParams["font.sans-serif"] = ["Microsoft YaHei", "SimHei", "DengXian"]
plt.rcParams["axes.unicode_minus"] = False
K = "#0b9883"; P = "#3e70d4"; INK = "#193b4c"; GRID = "#dfe9ee"

def style_axis(ax):
    ax.spines["top"].set_visible(False); ax.spines["right"].set_visible(False)
    ax.spines["left"].set_color("#aac0cb"); ax.spines["bottom"].set_color("#aac0cb")
    ax.tick_params(colors="#496775", labelsize=9.5)
    ax.grid(axis="y", color=GRID, linewidth=.8, alpha=.85); ax.set_axisbelow(True)
    ax.set_facecolor("#fbfdfe")

fig, axes = plt.subplots(1, 2, figsize=(12.4, 4.7), dpi=180, facecolor="white")
for ax, density, title in [(axes[0], "sparse", "稀疏图（约 4n 条边）"), (axes[1], "dense", "稠密图（接近完全图）")]:
    ss = [s for s in summary if s["density"] == density]
    xs = [s["m"] for s in ss]
    km = [s["kruskal_median_us"] for s in ss]; pm = [s["prim_median_us"] for s in ss]
    kerr = [[k - s["kruskal_min_us"] for k, s in zip(km, ss)], [s["kruskal_max_us"] - k for k, s in zip(km, ss)]]
    perr = [[p - s["prim_min_us"] for p, s in zip(pm, ss)], [s["prim_max_us"] - p for p, s in zip(pm, ss)]]
    ax.errorbar(xs, km, yerr=kerr, color=K, marker="o", markersize=5.5, linewidth=2.2, capsize=3, label="Kruskal", zorder=3)
    ax.errorbar(xs, pm, yerr=perr, color=P, marker="s", markersize=5.2, linewidth=2.2, capsize=3, label="Prim", zorder=3)
    style_axis(ax); ax.set_title(title, loc="left", fontsize=12, fontweight="bold", color=INK, pad=10)
    ax.set_xlabel("道路数 m（条）", color="#496775", fontsize=10); ax.set_ylabel("实测耗时（μs，中位数）", color="#496775", fontsize=10)
    ax.legend(frameon=False, fontsize=9.5, loc="upper left")
    # muted annotation of the final point
    ax.annotate("%.0f μs" % km[-1], (xs[-1], km[-1]), xytext=(0, -14), textcoords="offset points", ha="center", fontsize=8.5, color=K)
    ax.annotate("%.0f μs" % pm[-1], (xs[-1], pm[-1]), xytext=(0, 9), textcoords="offset points", ha="center", fontsize=8.5, color=P)
fig.suptitle("同一图数据分别运行 Kruskal 与 Prim：真实耗时随规模变化（7 次重复，误差线为最小–最大）", x=0.035, ha="left", fontsize=13, fontweight="bold", color=INK)
fig.text(0.035, 0.01, "时间由 QueryPerformanceCounter 在 C17 后端实测，关闭步骤采集；环境与原始数据见 docs/performance/。", fontsize=8.3, color="#748c98")
fig.tight_layout(rect=[0, 0.045, 1, 0.93])
fig.savefig(PERF / "performance_time.png", bbox_inches="tight", facecolor="white")
plt.close(fig)

fig, ax = plt.subplots(figsize=(8.4, 4.0), dpi=180, facecolor="white")
sp = [s for s in summary if s["density"] == "sparse"]; de = [s for s in summary if s["density"] == "dense"]
ax.axhline(1.0, color="#d2a23f", linewidth=1.3, linestyle="--", zorder=1)
ax.plot([s["m"] for s in sp], [s["prim_over_kruskal_median"] for s in sp], color=K, marker="o", markersize=5.5, linewidth=2.2, label="稀疏图（约 4n 条边）")
ax.plot([s["m"] for s in de], [s["prim_over_kruskal_median"] for s in de], color=P, marker="s", markersize=5.3, linewidth=2.2, label="稠密图（接近完全图）")
ax.set_xscale("log")
style_axis(ax)
ax.set_title("Prim 与 Kruskal 中位耗时之比（< 1 表示 Prim 更快）", loc="left", fontsize=12, fontweight="bold", color=INK, pad=10)
ax.set_xlabel("道路数 m（对数坐标）", color="#496775", fontsize=10); ax.set_ylabel("Prim 中位耗时 / Kruskal 中位耗时", color="#496775", fontsize=10)
ax.legend(frameon=False, fontsize=9.3, loc="lower left")
for s in de:
    ax.annotate("%.2f×" % s["prim_over_kruskal_median"], (s["m"], s["prim_over_kruskal_median"]), xytext=(0, -14), textcoords="offset points", ha="center", fontsize=8, color=P)
for s in sp:
    ax.annotate("%.2f×" % s["prim_over_kruskal_median"], (s["m"], s["prim_over_kruskal_median"]), xytext=(0, 8), textcoords="offset points", ha="center", fontsize=8, color=K)
fig.text(0.02, 0.01, "比值 >1：Kruskal 更快；比值 <1：Prim 更快。不同密度下两种算法的相对优势会改变。", fontsize=8.3, color="#748c98")
fig.tight_layout(rect=[0, 0.045, 1, 1])
fig.savefig(PERF / "performance_ratio.png", bbox_inches="tight", facecolor="white")
plt.close(fig)
print("summary rows:", len(summary))
for s in summary:
    print(s["density"], s["n"], s["m"], s["kruskal_median_us"], s["prim_median_us"], s["prim_over_kruskal_median"])
