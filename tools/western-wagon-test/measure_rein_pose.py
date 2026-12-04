import argparse
import json
import math
import re
from pathlib import Path
from statistics import median


SAMPLE = re.compile(
    r"\[WesternWagonClientReins\] t=(\S+) steer=(-?\d+) ready=(true|false)(.*)"
)
POINT = r"<([^>]+)>"
REFERENCE = r"(knuckle|wrist_transform|wrist_only)"
WRIST_CONTACT_LIMIT = 0.065
POSE = re.compile(
    rf" palms={POINT}/{POINT} reins={POINT}/{POINT} feet={POINT}/{POINT}"
    rf" pelvis={POINT} gaps=(\S+)/(\S+) crossed=(\S+)"
    rf"(?: refs={REFERENCE}/{REFERENCE} wrists={POINT}/{POINT}(?: leftBones=.*)?)?"
)
MOTION = re.compile(
    rf"\[WesternWagonMovingReins\] t=(\S+) episode=(\w+) stage=(\w+) steer=(-?\d+) trot=(true|false)"
    rf" wagon={POINT} wagonFacing={POINT} horse={POINT} horseFacing={POINT}"
)
EPISODES = ("walk_left", "walk_right", "trot_left", "trot_right")


def vector(text):
    return tuple(float(value) for value in text.split(","))


def parse_pose(detail):
    pose = POSE.fullmatch(detail.strip("\r"))
    if not pose:
        raise ValueError(f"Could not read a ready pose from {detail!r}")
    values = pose.groups()
    points = [vector(point) for point in values[:7]]
    gaps = [float(gap) for gap in values[7:10]]
    references = values[10:12] if values[10] else ("knuckle", "knuckle")
    wrists = [vector(point) for point in values[12:14]] if values[12] else None
    return points, gaps, references, wrists


def read_samples(path, settle):
    samples = {direction: [] for direction in (-1, 0, 1)}
    totals = dict.fromkeys(samples, 0)
    last_steer = None
    held_since = 0.0
    lines = path.read_text(errors="replace").splitlines()
    first = next((index for index, line in enumerate(lines) if "[WesternWagonReinExercise] started" in line), None)
    if first is not None:
        lines = lines[first + 1:]
    for line in lines:
        if first is not None and "[WesternWagonReinExercise] finished" in line:
            break
        sample = SAMPLE.search(line)
        if not sample:
            continue
        time, steer, ready, detail = sample.groups()
        time, steer = float(time), int(steer)
        if steer != last_steer or time < held_since:
            held_since = time
            last_steer = steer
        if time - held_since < settle or steer not in samples:
            continue
        totals[steer] += 1
        if ready == "false":
            continue
        samples[steer].append(parse_pose(detail))
    return samples, totals


def percentile_95(values):
    ordered = sorted(values)
    return ordered[math.ceil(len(ordered) * 0.95) - 1]


def pose_summary(entries, total, neutral_feet):
    points = [tuple(median(coords) for coords in zip(*(row[0][i] for row in entries))) for i in range(7)]
    left, right = points[0:2]
    own_gaps = [percentile_95(row[1][side] for row in entries) for side in (0, 1)]
    crossed_gap = min(row[1][2] for row in entries)
    reference_gaps = {}
    for side, name in enumerate(("left", "right")):
        grouped_gaps = {}
        for _, gaps, references, _ in entries:
            grouped_gaps.setdefault(references[side], []).append(gaps[side])
        reference_gaps[name] = {
            reference: {"samples": len(gaps), "rein_gap_p95_m": percentile_95(gaps)}
            for reference, gaps in grouped_gaps.items()
        }

    feet_drift = [
        percentile_95(math.dist(row[0][4 + side], neutral_feet[side]) for row in entries)
        for side in (0, 1)
    ]
    return {
        "samples": len(entries),
        "valid_fraction": len(entries) / total,
        "grip_points": {"left": left, "right": right},
        "rein_heads": {"left": points[2], "right": points[3]},
        "feet": {"left": points[4], "right": points[5]},
        "pelvis": points[6],
        "rein_gap_p95_m": own_gaps,
        "contact_by_reference": reference_gaps,
        "crossed_rein_gap_min_m": crossed_gap,
        "foot_drift_p95_m": feet_drift,
    }


def fore_aft_change(neutral, steered, side):
    for reference in ("knuckle", "wrist_transform"):
        origins = [row[0][side][2] for row in neutral if row[2][side] == reference]
        targets = [row[0][side][2] for row in steered if row[2][side] == reference]
        if min(len(origins), len(targets)) >= 3:
            return median(targets) - median(origins), reference

    origins = [row[3][side][2] for row in neutral if row[3] is not None]
    targets = [row[3][side][2] for row in steered if row[3] is not None]
    if min(len(origins), len(targets)) >= 3:
        return median(targets) - median(origins), "wrist_only"
    return None, None


def neutral_foot_positions(entries):
    return [tuple(median(coords) for coords in zip(*(row[0][i] for row in entries))) for i in (4, 5)]


def inspect_contact(entries, total, neutral_feet, args, label, failures, strict=False):
    pose = pose_summary(entries, total, neutral_feet)
    if pose["valid_fraction"] < (1.0 if strict else 0.90):
        failures.append(f"{label}: too many unavailable render samples")
    if any(max(row[1][:2]) >= row[1][2] for row in entries):
        failures.append(f"{label}: a leather endpoint was closer to the opposite grip")
    pose["rein_gap_max_m"] = [max(row[1][side] for row in entries) for side in (0, 1)]
    for side, name in enumerate(("left", "right")):
        relative_gaps = [
            gaps[side] / (WRIST_CONTACT_LIMIT if references[side] == "wrist_only" else args.rein_gap)
            for _, gaps, references, _ in entries
        ]
        contact_limit = max(relative_gaps) if strict else percentile_95(relative_gaps)
        if contact_limit > 1:
            failures.append(f"{label}: {name} rein exceeded its reference's contact limit")
    if max(pose["foot_drift_p95_m"]) > args.foot_drift:
        failures.append(f"{label}: feet moved off their neutral supports")
    return pose


def inspect_draw(pose, neutral, steered, steer, args, label, failures):
    draw_side, give_side = (0, 1) if steer < 0 else (1, 0)
    draw_delta, draw_reference = fore_aft_change(neutral, steered, draw_side)
    give, give_reference = fore_aft_change(neutral, steered, give_side)
    pose["draw_reference"] = draw_reference
    pose["give_reference"] = give_reference
    if draw_delta is None or give is None:
        failures.append(f"{label}: draw/give needs a comparable hand reference")
        return
    pose["draw_m"] = -draw_delta
    pose["give_m"] = give
    if min(-draw_delta, give) < args.palm_travel:
        failures.append(f"{label}: draw/give did not meet the minimum fore/aft travel")


def planar_distance(start, end):
    return math.hypot(end[0] - start[0], end[2] - start[2])


def yaw_difference(start, end):
    return math.degrees(math.atan2(start[2] * end[0] - start[0] * end[2], start[0] * end[0] + start[2] * end[2]))


def moving_report(args):
    motion = {}
    poses = {}
    started = False
    completed = False
    graph_active = False
    for line in args.script_log.read_text(errors="replace").splitlines():
        if "[WesternWagonClientReinsGraph] active=true" in line:
            graph_active = True
        if "[WesternWagonMovingReinExercise] started" in line:
            started = True
        if not started:
            continue
        if "[WesternWagonMovingReinExercise] finished" in line:
            completed = "reason=complete" in line
            break
        frame = MOTION.search(line)
        if frame:
            time, episode, stage, steer, trot, *points = frame.groups()
            motion.setdefault(episode, []).append((float(time), stage, int(steer), trot, *map(vector, points)))
        sample = SAMPLE.search(line)
        if sample and sample[3] == "true":
            poses[float(sample[1])] = (int(sample[2]), parse_pose(sample[4]))

    failures = []
    if not completed:
        failures.append("native moving exercise did not complete")
    if not graph_active:
        failures.append("the mounted client never confirmed the custom rein graph")
    episodes = {}
    for name in EPISODES:
        frames = motion.get(name, [])
        approach = [frame for frame in frames if frame[1] == "approach"]
        turn = [frame for frame in frames if frame[1] == "turn"]
        follow = [frame for frame in frames if frame[1] == "follow"]
        if not approach or not turn or not follow:
            failures.append(f"{name}: missing approach, turn or follow-through")
            continue

        steer = -1 if name.endswith("_left") else 1
        stable = [frame for frame in turn if frame[0] >= turn[0][0] + args.settle_seconds]
        neutral = [poses[frame[0]][1] for frame in approach if frame[0] >= approach[-1][0] - 1.1 and frame[0] in poses and poses[frame[0]][0] == 0]
        held = [poses[frame[0]][1] for frame in stable if frame[0] in poses and poses[frame[0]][0] == steer]
        if min(len(neutral), len(held), len(stable)) < 3:
            failures.append(f"{name}: missing settled straight or held-steering pose samples")
            continue
        start, end = stable[0], stable[-1]
        seconds = end[0] - start[0]
        wagon_distance = planar_distance(start[4], end[4])
        horse_distance = planar_distance(start[6], end[6])
        horse_yaw = steer * yaw_difference(turn[0][7], turn[-1][7])
        wagon_yaw = steer * yaw_difference(turn[0][5], follow[-1][5])
        pose = inspect_contact(held, len(stable), neutral_foot_positions(neutral), args, name, failures, strict=True)
        inspect_draw(pose, neutral, held, steer, args, name, failures)
        episodes[name] = {
            "turn_started": turn[0][0],
            "turn_ended": turn[-1][0],
            "wagon_travel_m": wagon_distance,
            "horse_travel_m": horse_distance,
            "wagon_speed_mps": wagon_distance / seconds,
            "horse_speed_mps": horse_distance / seconds,
            "horse_yaw_in_turn_deg": horse_yaw,
            "wagon_yaw_through_follow_deg": wagon_yaw,
            "grip": pose,
        }
        expected_trot = "true" if name.startswith("trot") else "false"
        if any(frame[2] != steer or frame[3] != expected_trot for frame in turn):
            failures.append(f"{name}: unexpected native control schedule")
        if min(wagon_distance, horse_distance) < 0.15 or horse_yaw < 7 or wagon_yaw < 2:
            failures.append(f"{name}: insufficient actual travel or signed horse and trailer yaw")

    for side in ("left", "right"):
        walk, trot = episodes.get(f"walk_{side}"), episodes.get(f"trot_{side}")
        if walk and trot and trot["wagon_speed_mps"] < 1.15 * walk["wagon_speed_mps"]:
            failures.append(f"{side}: measured wagon trot was less than 15% faster than walk")
    return {"passed": not failures, "graph_active": graph_active, "episodes": episodes, "failures": failures}


def main():
    parser = argparse.ArgumentParser(description="Measure settled rein poses from a rendered DayZ client log.")
    parser.add_argument("script_log", type=Path)
    parser.add_argument("--moving", action="store_true", help="Verify four moving walk and trot turns.")
    parser.add_argument("--settle-seconds", type=float, default=0.45)
    parser.add_argument("--palm-travel", type=float, default=0.02, help="Minimum fore/aft draw and give in metres.")
    parser.add_argument("--rein-gap", type=float, default=0.03, help="Maximum hand to leather endpoint gap in metres.")
    parser.add_argument("--foot-drift", type=float, default=0.05, help="Maximum ankle drift from neutral in metres.")
    args = parser.parse_args()

    if args.moving:
        result = moving_report(args)
        print(json.dumps(result, indent=2))
        return int(not result["passed"])

    samples, totals = read_samples(args.script_log, args.settle_seconds)
    if any(len(entries) < 3 for entries in samples.values()):
        raise SystemExit("Need at least three settled rendered samples each for neutral, A and D.")
    neutral_feet = neutral_foot_positions(samples[0])
    poses = {}
    failures = []
    for steer in (0, -1, 1):
        label = f"steer {steer}"
        pose = inspect_contact(samples[steer], totals[steer], neutral_feet, args, label, failures)
        poses[steer] = pose
        if steer:
            inspect_draw(pose, samples[0], samples[steer], steer, args, label, failures)
    print(json.dumps({"passed": not failures, "poses": poses, "failures": failures}, indent=2))
    return int(bool(failures))


if __name__ == "__main__":
    raise SystemExit(main())
