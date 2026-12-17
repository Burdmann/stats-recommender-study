"""Plot the correlation experiment across cardinalities: rows scanned per configuration against the number of
distinct values per row group (D), one panel per query group.

Reads <folder>/D<D>_C<C>/processed/{pruning,contributing_rows}.csv as written by run_correlation.sh.
Usage: python3 experiments/plotting/plot_correlation_cardinality.py <folder> [output.png]
"""
import csv
import re
import sys
from pathlib import Path

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt

from plot_colors import PRESENTED_BEFORE_LINESTYLE, RED, is_presented_before

# configuration (without its size suffix, e.g. _50) -> label, color (as in the correlation bar plots)
CONFIGURATIONS = {
    "SINGLE_BLOOM": ("Single (presented before)", RED),
    "MULTI_BLOOM": ("Pair", "#c5b0d5"),
    "BOTH_HALF_BLOOM": ("Pair 50% + single 25% each", "#ff7f0e"),
    "BOTH_THIRD_BLOOM": ("Pair + single, 33% each", "#bcbd22"),
}
CASES = ["uncorrelated", "local correlation", "half correlation", "perfect correlation"]
KINDS = ["hit", "miss"]  # query q(2 * case + kind + 1)


def read(path):
    """query -> {configuration without size suffix: value}"""
    with open(path) as f:
        return {row["Query"]: {re.sub(r"_\d+$", "", k): v for k, v in row.items()} for row in csv.DictReader(f)}


folder = Path(sys.argv[1])
output = Path(sys.argv[2]) if len(sys.argv) > 2 else folder / "rows_scanned_by_cardinality.png"
runs = []
for run in folder.iterdir():
    m = re.fullmatch(r"D(\d+)_C(\d+)", run.name)
    if m and (run / "processed" / "pruning.csv").exists():
        runs.append((int(m.group(1)), int(m.group(2)), read(run / "processed" / "pruning.csv"),
                     read(run / "processed" / "contributing_rows.csv")))
runs.sort()
if not runs:
    sys.exit(f"no D<D>_C<C>/processed folders in {folder}")

fig, axes = plt.subplots(2, 4, figsize=(16, 7), sharex=True, sharey=True)
for c, case in enumerate(CASES):
    for k, kind in enumerate(KINDS):
        ax = axes[k][c]
        query = f"q{2 * c + k + 1}"
        present = [r for r in runs if query in r[2]]
        ds = [r[0] for r in present]
        for config, (label, color) in CONFIGURATIONS.items():
            ax.plot(ds, [float(r[2][query][config]) / 1e6 for r in present], marker="o", markersize=4,
                    linewidth=2, color=color, label=label,
                    linestyle=PRESENTED_BEFORE_LINESTYLE if is_presented_before(config) else "-")
        ax.plot(ds, [float(r[3][query]["SINGLE_BLOOM"]) / 1e6 for r in present], linestyle=":",
                linewidth=1.8, color="#555555", label="Minimum possible")
        missing = [r[0] for r in runs if query not in r[2]]
        if missing:
            ax.text(0.03, 0.97, f"no absent pairs for D ≤ {max(missing)}", transform=ax.transAxes,
                    va="top", fontsize=9, color="#555555")
        ax.set_title(f"{case} ({kind})", fontsize=11)
        ax.set_xscale("log")
        ax.set_xticks([r[0] for r in runs])
        ax.set_xticklabels([str(r[0]) for r in runs], fontsize=8)
        ax.minorticks_off()
        ax.grid(axis="y", color="#e5e5e5", linewidth=0.8)
        ax.set_axisbelow(True)
        for side in ("top", "right"):
            ax.spines[side].set_visible(False)
fig.supxlabel("distinct values per column per row group (D; global cardinality ≈ 2D)", fontsize=11)
fig.supylabel("rows scanned (millions, lower is better)", fontsize=11)
handles, labels = axes[0][0].get_legend_handles_labels()
fig.suptitle("Rows scanned by bloom configuration across cardinalities (equal bloom budget per queried column pair)",
             y=0.985, fontsize=13)
fig.legend(handles, labels, loc="upper center", bbox_to_anchor=(0.5, 0.945), ncol=5, frameon=False, fontsize=10)
fig.tight_layout(rect=(0, 0, 1, 0.9))
fig.savefig(output, dpi=200)
print(f"Saved {output}")
