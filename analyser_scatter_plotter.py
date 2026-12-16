import argparse
import csv
import re
from pathlib import Path

import matplotlib

matplotlib.use("Agg")

import matplotlib.pyplot as plt
from matplotlib.lines import Line2D

from plot_colors import (
	APPROACH_COLORS,
	add_color_argument,
	color_for,
	legend_patch,
	parse_color_overrides,
)

# Size tiers in increasing order, as they appear in the statistic aliases
# (e.g. BLOOM_TINY); each tier gets its own marker so the sizes of one family
# stay distinguishable while sharing the family's colour.
ALIAS_SIZE_TIERS = ["TINY", "SMALL", "MEDIUM", "LARGE"]
SIZE_PATTERN = re.compile(r"(.+)_(" + "|".join(ALIAS_SIZE_TIERS) + r")")

# MIN_MAX is the tiny cluster statistic (there is no CLUSTER_TINY alias).
STATISTIC_FAMILY_SIZE = {"MIN_MAX": ("CLUSTER", "TINY")}

SIZE_TIERS = ALIAS_SIZE_TIERS
SIZE_MARKERS = {"TINY": "v", "SMALL": "o", "MEDIUM": "s", "LARGE": "D"}
SIZELESS_MARKERS = {"NONE": "x", "DICTIONARY": "*"}
DEFAULT_MARKER = "o"
SIZE_LEGEND_COLOR = "#555555"

# The bar plots key colours by budget scale (BLOOM_1, BLOOM_10, ...) and give
# every scale of a family the same colour, so any scale works for the lookup.
COLOR_LOOKUP_SCALE = "10"


def split_statistic(statistic):
	"""BLOOM_SMALL -> (BLOOM, SMALL); MIN_MAX -> (CLUSTER, TINY);
	DICTIONARY -> (DICTIONARY, None)"""
	if statistic in STATISTIC_FAMILY_SIZE:
		return STATISTIC_FAMILY_SIZE[statistic]
	match = SIZE_PATTERN.fullmatch(statistic)
	if match:
		return match.group(1), match.group(2)
	return statistic, None


def statistic_color(statistic, overrides):
	family, size = split_statistic(statistic)
	if statistic in overrides:
		return overrides[statistic]
	name = f"{family}_{COLOR_LOOKUP_SCALE}" if size is not None else family
	return color_for(name, overrides, APPROACH_COLORS)


def statistic_marker(statistic):
	family, size = split_statistic(statistic)
	if size is not None:
		return SIZE_MARKERS[size]
	return SIZELESS_MARKERS.get(family, DEFAULT_MARKER)


def sort_key(statistic):
	family, size = split_statistic(statistic)
	size_index = SIZE_TIERS.index(size) if size is not None else -1
	return family, size_index


def parse_size_groups(group_specs, statistics, parser):
	"""NAME=MEMBER,MEMBER -> [(name, [statistic, ...])]; a member is a size tier
	(TINY, SMALL, MEDIUM, LARGE), selecting every statistic of that size, or a
	statistic alias (e.g. MIN_MAX or BLOOM_LARGE)"""
	if not group_specs:
		return [(None, sorted(statistics, key=sort_key))]

	groups = []
	seen_names = set()
	for specification in group_specs:
		if "=" not in specification:
			parser.error(f"invalid size group {specification!r}; expected NAME=MEMBER,MEMBER")
		name, member_list = specification.split("=", 1)
		name = name.strip()
		members = [member.strip() for member in member_list.split(",")]
		if not name or any(not member for member in members):
			parser.error(f"invalid size group {specification!r}; expected NAME=MEMBER,MEMBER")
		if name in seen_names:
			parser.error(f"size group {name!r} was specified more than once")
		seen_names.add(name)

		selected = set()
		for member in members:
			if member in SIZE_TIERS:
				selected.update(
					statistic for statistic in statistics if split_statistic(statistic)[1] == member
				)
			elif member in statistics:
				selected.add(member)
			else:
				parser.error(
					f"size group {name!r}: {member!r} is neither a size tier "
					f"({', '.join(SIZE_TIERS)}) nor a statistic in the CSV"
				)
		if not selected:
			parser.error(f"size group {name!r} does not match any statistic in the CSV")
		groups.append((name, sorted(selected, key=sort_key)))
	return groups


def read_points(path, parser):
	try:
		with open(path, newline="", encoding="utf-8") as csv_file:
			reader = csv.DictReader(csv_file)
			required_columns = {"size", "pruning_power", "statistic_alias"}
			if reader.fieldnames is None or not required_columns.issubset(reader.fieldnames):
				parser.error("CSV must contain 'size', 'pruning_power', and 'statistic_alias' columns")

			points_by_statistic = {}
			for row_number, row in enumerate(reader, start=2):
				try:
					size = float(row["size"])
					pruning_power = float(row["pruning_power"])
				except (TypeError, ValueError):
					parser.error(f"invalid numeric value in CSV row {row_number}")
				sizes, pruning_powers = points_by_statistic.setdefault(row["statistic_alias"], ([], []))
				sizes.append(size)
				pruning_powers.append(pruning_power)
	except OSError as error:
		parser.error(str(error))
	return points_by_statistic


def plot_group(group_name, statistics, points_by_statistic, color_overrides, output_path, log_x=False):
	figure, axis = plt.subplots(figsize=(10, 7))
	family_handles = {}
	sizes_present = set()
	for statistic in statistics:
		sizes, pruning_powers = points_by_statistic[statistic]
		color = statistic_color(statistic, color_overrides)
		marker = statistic_marker(statistic)
		axis.scatter(sizes, pruning_powers, color=color, marker=marker, s=40, alpha=0.8)

		family, size = split_statistic(statistic)
		if size is not None:
			sizes_present.add(size)
			# One colour swatch per family; the size legend explains the markers.
			family_handles.setdefault(family, legend_patch(color, family))
		else:
			# Sizeless statistics (NONE, DICTIONARY) keep their own marker.
			family_handles.setdefault(
				family,
				Line2D(
					[0], [0], color=color, marker=marker, linestyle="None",
					markersize=9, label=family,
				),
			)

	statistic_legend = axis.legend(
		handles=list(family_handles.values()),
		title="Statistic",
		loc="upper left",
		bbox_to_anchor=(1.02, 1),
		fontsize=12,
		title_fontsize=12,
	)
	if sizes_present:
		axis.add_artist(statistic_legend)
		size_handles = [
			Line2D(
				[0], [0], color=SIZE_LEGEND_COLOR, marker=SIZE_MARKERS[size],
				linestyle="None", markersize=8, label=size.capitalize(),
			)
			for size in SIZE_TIERS
			if size in sizes_present
		]
		axis.legend(
			handles=size_handles,
			title="Size",
			loc="lower left",
			bbox_to_anchor=(1.02, 0),
			fontsize=12,
			title_fontsize=12,
		)

	if log_x:
		axis.set_xscale("log")
	axis.set_xlabel("Size")
	axis.set_ylabel("Pruning power")
	title = "Pruning power vs. size"
	if group_name is not None:
		title += f" ({group_name})"
	axis.set_title(title)
	axis.tick_params(axis="both", labelsize=13)
	axis.xaxis.label.set_size(15)
	axis.yaxis.label.set_size(15)
	axis.title.set_size(17)
	axis.grid(True, alpha=0.25)
	axis.set_axisbelow(True)
	figure.tight_layout()
	figure.savefig(
		output_path, dpi=160, bbox_inches="tight", bbox_extra_artists=[statistic_legend]
	)
	plt.close(figure)


def main():
	parser = argparse.ArgumentParser(
		description=(
			"Plot pruning power against statistic size from a CSV file. Statistics "
			"use the colours from plot_colors.py (every size of a family shares "
			"one colour) and a marker per size tier."
		)
	)
	parser.add_argument("csv_file", help="CSV file containing size and pruning_power columns")
	parser.add_argument(
		"output",
		type=Path,
		help=(
			"image file the plot should be written to; with --size-group, one file "
			"per group is written, named <stem>_<group><suffix>"
		),
	)
	parser.add_argument(
		"--size-group",
		action="append",
		metavar="NAME=MEMBER,MEMBER",
		help=(
			"plot these statistics together in one figure (repeatable); a member is "
			"a size tier (TINY, SMALL, MEDIUM, LARGE) or a statistic alias, e.g. "
			"--size-group small=TINY,SMALL; without this option, all "
			"statistics are plotted in one figure"
		),
	)
	parser.add_argument("--log-x", action="store_true", help="use a logarithmic x-axis (size)")
	add_color_argument(parser)
	args = parser.parse_args()

	points_by_statistic = read_points(args.csv_file, parser)
	statistics = list(points_by_statistic)
	color_overrides = parse_color_overrides(args.color, statistics, parser)
	groups = parse_size_groups(args.size_group, statistics, parser)

	for group_name, group_statistics in groups:
		if group_name is None:
			output_path = args.output
		else:
			safe_name = re.sub(r"[^A-Za-z0-9_.-]+", "_", group_name)
			output_path = args.output.with_name(f"{args.output.stem}_{safe_name}{args.output.suffix}")
		plot_group(
			group_name, group_statistics, points_by_statistic, color_overrides, output_path,
			args.log_x,
		)
		print(f"Saved {output_path}")


if __name__ == "__main__":
	main()
