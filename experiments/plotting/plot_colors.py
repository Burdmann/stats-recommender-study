import argparse
import re
import zlib

import matplotlib.colors as mcolors
import matplotlib.pyplot as plt
from matplotlib.patches import Patch

DARK_RED = "#860000"
RED = "#CA0000"
DARK_GREEN = "#007D02"
DARK_PURPLE = "#3F0054"
TEAL = "#008C95"
ORANGE = "#E68600"
BLUE = "#0050A0"

APPROACH_COLORS = {
    "MIN_MAX": DARK_RED,
    "BLOOM_1": RED,
    "GREEDY_SIMPLE_1": DARK_GREEN,
    "GREEDY_1": DARK_GREEN,
    "NULLSPACE_1": TEAL,
    "OCCUPANCY_1": ORANGE,
    "NGRAM_1": BLUE,
    "CLUSTER_10": DARK_RED,
    "BLOOM_10": RED,
    "GREEDY_SIMPLE_10": DARK_GREEN,
    "GREEDY_10": DARK_GREEN,
    "NULLSPACE_10": TEAL,
    "OCCUPANCY_10": ORANGE,
    "NGRAM_10": BLUE,
    "CLUSTER_50": DARK_RED,
    "BLOOM_50": RED,
    "GREEDY_SIMPLE_50": DARK_GREEN,
    "GREEDY_50": DARK_GREEN,
    "NULLSPACE_50": TEAL,
    "OCCUPANCY_50": ORANGE,
    "NGRAM_50": BLUE,
    "CLUSTER_200": DARK_RED,
    "BLOOM_200": RED,
    "GREEDY_SIMPLE_200": DARK_GREEN,
    "GREEDY_200": DARK_GREEN,
    "NULLSPACE_200": TEAL,
    "OCCUPANCY_200": ORANGE,
    "NGRAM_200": BLUE,
    "DICTIONARY": DARK_PURPLE,
    "NONE": "#9A9A9A",
}


def add_color_argument(parser: argparse.ArgumentParser):
    parser.add_argument(
        "--color",
        action="append",
        metavar="NAME=COLOR",
        help="override a configuration or statistic color (repeatable; e.g. BLOOM_1=#e15759)",
    )


def parse_color_overrides(color_specs, available_names, parser):
    if not color_specs:
        return {}

    overrides = {}
    for specification in color_specs:
        if "=" not in specification:
            parser.error(f"invalid color {specification!r}; expected NAME=COLOR")
        name, color = specification.split("=", 1)
        name = name.strip()
        color = color.strip()
        if not name or not color:
            parser.error(f"invalid color {specification!r}; expected NAME=COLOR")
        if name not in available_names:
            parser.error(f"unknown color name {name!r}")
        if name in overrides:
            parser.error(f"color for {name!r} was specified more than once")
        try:
            mcolors.to_rgba(color)
        except ValueError:
            parser.error(f"invalid Matplotlib color {color!r} for {name!r}")
        overrides[name] = color
    return overrides


def color_for(name, overrides, defaults=None):
    if name in overrides:
        return overrides[name]
    if defaults and name in defaults:
        return defaults[name]

    palette = plt.get_cmap("tab20")
    palette_index = zlib.crc32(name.encode("utf-8")) % palette.N
    return palette(palette_index)

# Approaches that were presented before (in earlier talks/papers) are drawn with
# their usual colour plus a hatch (bars) or a dashed line (line plots), so the
# new approaches stand out as the solid ones.
PRESENTED_BEFORE_PATTERN = re.compile(r"(MIN_MAX|CLUSTER_\d+|BLOOM_\d+|SINGLE_BLOOM(_\d+)?)")
PRESENTED_BEFORE_HATCH = "///"
PRESENTED_BEFORE_HATCH_COLOR = "#FFFFFF"
PRESENTED_BEFORE_LINESTYLE = (0, (5, 2.5))
PRESENTED_BEFORE_LABEL = "Hatched: presented before"
BAR_EDGE_COLOR = "#333333"


def add_presented_before_argument(parser: argparse.ArgumentParser):
    parser.add_argument(
        "--presented-before",
        action="append",
        metavar="NAME",
        help=(
            "configuration drawn as previously presented (repeatable; replaces the "
            "default: MIN_MAX, CLUSTER_<size>, BLOOM_<size>, SINGLE_BLOOM[_<size>]); pass "
            "--presented-before NONE to mark nothing"
        ),
    )


def is_presented_before(name, presented_before=None):
    if presented_before is not None:
        return name in presented_before
    return PRESENTED_BEFORE_PATTERN.fullmatch(name) is not None


def draw_bars(axis, offsets, heights, color, presented_before=False, **kwargs):
    """Bars with a dark outline; previously presented approaches get a white
    hatch (Matplotlib 3.10 draws hatches in the edge colour, so the hatch and
    the outline are drawn as two layers)."""
    if not presented_before:
        return axis.bar(
            offsets, heights, color=color, edgecolor=BAR_EDGE_COLOR,
            linewidth=0.35, **kwargs,
        )
    axis.bar(
        offsets, heights, color=color, edgecolor=PRESENTED_BEFORE_HATCH_COLOR,
        hatch=PRESENTED_BEFORE_HATCH, linewidth=0, **kwargs,
    )
    return axis.bar(
        offsets, heights, fill=False, edgecolor=BAR_EDGE_COLOR, linewidth=0.35,
        **kwargs,
    )


def legend_patch(color, label, presented_before=False):
    outline = Patch(facecolor=color, edgecolor=BAR_EDGE_COLOR, label=label)
    if not presented_before:
        return outline
    hatched = Patch(
        facecolor=color, edgecolor=PRESENTED_BEFORE_HATCH_COLOR,
        hatch=PRESENTED_BEFORE_HATCH, linewidth=0,
    )
    return (hatched, Patch(fill=False, edgecolor=BAR_EDGE_COLOR, label=label))


def presented_before_legend_entry():
    """Grey hatched swatch explaining the hatch."""
    return legend_patch("#9A9A9A", PRESENTED_BEFORE_LABEL, presented_before=True)
