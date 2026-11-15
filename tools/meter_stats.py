#!/usr/bin/env python3
"""Summarise fable2_meter.log into numbers for the job meter's dot.

The log comes from src/gui/job_meter_host.h. Turn it on with `f2 meter diag on`,
or with FABLE2_METER_DIAG=1 at launch. F8 in game switches the smooth dot on and
off, and every frame record carries its state (sm=), so one log can hold both
for an A/B comparison.

The per-frame records (F lines) say where the dot was drawn on each render
frame (shown), next to where it really was at that moment (ideal, the game's
linear ping-pong carried on from the last step). For each run of frames with
the same smooth-dot state:

  frames            render frames with the dot, and their interval
  motion ratio      the dot's movement on each frame divided by the movement
                    expected for that frame (speed x frame time). 1 = perfectly
                    even. Frames next to an end of the meter (where the dot
                    bounces) are left out. mean, sd, and cv = sd / mean, the
                    "stutter score" (lower is smoother)
  holds             frames where the dot didn't move although it was moving
  back-steps        frames where the dot moved backwards (not at an end)
  lead              shown - ideal, in the direction of travel: positive =
                    drawn ahead of where the dot really is, negative = behind
  prev != cur       frames where the dot's render object still held two
                    different transforms after this frame's updates. It draws
                    blended between them, so these frames can show an older
                    position (the "two dots" of run 9)
  mixed frames      frames the renderer drew as a mix of previous and current
                    (last_blend strictly between 0 and 1, read on the next
                    frame), i.e. not exactly one position

Each job press (J lines from the job judge) gets a strip of the frames from
100 ms before to 100 ms after it, until the game removes the dot (H lines). A
dot that moves after the judgement (moved_after_judge) is the "stuttery stop".
"""
import argparse
import json
import statistics
import sys
from dataclasses import dataclass, field

JOB_JUDGE = "824F1B28"
STRIP_BEFORE_US = 100_000
STRIP_AFTER_US = 100_000
END_MARGIN = 1.0  # units: frames this close to 0 or 100 (plus one frame's travel) are skipped
HOLD_EPS = 1e-4
BACK_EPS = 0.05


@dataclass
class Record:
    kind: str
    t: int
    fields: dict = field(default_factory=dict)
    text: str = ""


def parse_line(line):
    """One log line as a Record, or None for blank, comment and timeless lines."""
    parts = line.split()
    if not parts or parts[0].startswith("#"):
        return None
    fields, words = {}, []
    for part in parts[1:]:
        key, sep, value = part.partition("=")
        if sep and key and key not in fields:
            fields[key] = value
        else:
            words.append(part)
    try:
        t = int(fields.get("t", ""))
    except ValueError:
        return None
    return Record(parts[0], t, fields, " ".join(words))


def read_log(lines):
    records = []
    for line in lines:
        r = parse_line(line)
        if r is not None:
            records.append(r)
    return records


def num(record, key, default=0.0):
    try:
        return float(record.fields.get(key, default))
    except ValueError:
        return default


@dataclass
class Frame:
    t: int
    sm: int
    mode: str
    skip: str
    shown: float
    ideal: float
    speed: float
    new_steps: int
    handle: str
    prev_eq_cur: int = -1  # 1 same, 0 different, -1 unknown (older logs, no object)
    last_blend: float = -2.0  # the blend drawn on the previous frame; -2 unknown


def frames_of(records):
    out = []
    for r in records:
        if r.kind != "F":
            continue
        out.append(Frame(r.t, int(num(r, "sm")), r.fields.get("mode", "?"), r.fields.get("skip", "-"),
                         num(r, "shown"), num(r, "ideal", -1.0), num(r, "speed"),
                         int(num(r, "new_steps")), r.fields.get("handle", ""),
                         int(num(r, "prev_eq_cur", -1)), num(r, "last_blend", -2.0)))
    return out


def segments(frames):
    """Runs of frames with the same smooth-dot state."""
    runs = []
    for f in frames:
        if runs and runs[-1][0].sm == f.sm:
            runs[-1].append(f)
        else:
            runs.append([f])
    return runs


def mean_sd(values):
    if not values:
        return None, None
    m = statistics.fmean(values)
    sd = statistics.pstdev(values) if len(values) > 1 else 0.0
    return m, sd


def near_end(f, travel):
    if f.ideal < 0:
        return True
    margin = travel + END_MARGIN
    return f.ideal < margin or f.ideal > 100.0 - margin


def motion(frames):
    """Per-frame motion figures for one segment."""
    ratios, leads, intervals = [], [], []
    holds = back = counted = 0
    for a, b in zip(frames, frames[1:]):
        dt_ms = (b.t - a.t) / 1000.0
        if dt_ms <= 0:
            continue
        intervals.append(dt_ms)
        # Same round, same direction, both moving.
        if a.handle != b.handle or b.speed == 0 or a.speed == 0 or (a.speed > 0) != (b.speed > 0):
            continue
        travel = abs(b.speed) * dt_ms
        if near_end(a, travel) or near_end(b, travel):
            continue
        direction = 1.0 if b.speed > 0 else -1.0
        move = (b.shown - a.shown) * direction
        counted += 1
        ratios.append(move / travel)
        if abs(move) < HOLD_EPS:
            holds += 1
        elif move < -BACK_EPS:
            back += 1
        leads.append((b.shown - b.ideal) * direction)
    rm, rsd = mean_sd(ratios)
    lm, lsd = mean_sd(leads)
    im, isd = mean_sd(intervals)
    return {
        "frames": len(frames),
        "frame_ms_mean": im,
        "frame_ms_sd": isd,
        "frame_ms_max": max(intervals) if intervals else None,
        "moving_frames": counted,
        "ratio_mean": rm,
        "ratio_sd": rsd,
        "cv": (rsd / rm) if rm else None,
        "holds": holds,
        "back_steps": back,
        "lead_mean": lm,
        "lead_sd": lsd,
        "prev_ne_cur": sum(1 for f in frames if f.prev_eq_cur == 0),
        "prev_known": sum(1 for f in frames if f.prev_eq_cur >= 0),
        "mixed": sum(1 for f in frames if 0.001 < f.last_blend < 0.999),
        "blend_known": sum(1 for f in frames if 0.0 <= f.last_blend <= 1.0),
    }


def hit_strips(records, frames):
    """One strip of frames around each job press."""
    removals = sorted(r.t for r in records if r.kind == "H" and r.fields.get("dot_handle", "").endswith("->FFFFFFFF"))
    strips = []
    for j in records:
        if j.kind != "J" or not j.fields.get("caller", "").startswith(JOB_JUDGE):
            continue
        removed = next((t for t in removals if t > j.t), None)
        end = j.t + STRIP_AFTER_US if removed is None else min(j.t + STRIP_AFTER_US, removed)
        strip = [f for f in frames if j.t - STRIP_BEFORE_US <= f.t <= end]
        before = [f for f in strip if f.t <= j.t]
        after = [f for f in strip if f.t > j.t]
        at_judge = before[-1].shown if before else num(j, "last_shown")
        moved = max((abs(f.shown - at_judge) for f in after), default=0.0)
        strips.append({
            "t": j.t,
            "hit": j.fields.get("hit") == "1",
            "judged": num(j, "judged"),
            "stored": num(j, "stored"),
            "shown_at_judge": at_judge,
            "sm": before[-1].sm if before else None,
            "moved_after_judge": moved,
            "removed_after_ms": None if removed is None else (removed - j.t) / 1000.0,
            "frames": [{"dt_ms": (f.t - j.t) / 1000.0, "mode": f.mode, "skip": f.skip, "shown": f.shown,
                        "ideal": f.ideal, "new_steps": f.new_steps} for f in strip],
        })
    return strips


def analyse(records):
    frames = frames_of(records)
    result = {
        "steps": sum(1 for r in records if r.kind == "S"),
        "job_presses": sum(1 for r in records if r.kind == "J" and r.fields.get("caller", "").startswith(JOB_JUDGE)),
        "frames": len(frames),
        "segments": [],
        "hits": [],
    }
    if not frames:
        return result
    for seg in segments(frames):
        d = motion(seg)
        d["smooth"] = bool(seg[0].sm)
        d["start_t"] = seg[0].t
        d["modes"] = {m: sum(1 for f in seg if f.mode == m) for m in sorted({f.mode for f in seg})}
        result["segments"].append(d)
    result["hits"] = hit_strips(records, frames)
    return result


def fmt(v, digits=3):
    return "-" if v is None else f"{v:.{digits}f}"


def format_result(d, strips_to_show=5):
    lines = [f"steps {d['steps']}, job presses {d['job_presses']}, frame records {d['frames']}"]
    if not d["frames"]:
        lines.append("no per-frame data (F lines): this log is from a build before the frame records, "
                     "or diag was off")
        return "\n".join(lines)
    for s in d["segments"]:
        lines.append("")
        lines.append(f"segment at t={s['start_t']}: smooth {'on' if s['smooth'] else 'off'}, "
                     f"{s['frames']} frames {s['modes']}")
        lines.append(f"  frame ms     mean {fmt(s['frame_ms_mean'], 2)} sd {fmt(s['frame_ms_sd'], 2)} "
                     f"max {fmt(s['frame_ms_max'], 2)}")
        lines.append(f"  motion ratio mean {fmt(s['ratio_mean'])} sd {fmt(s['ratio_sd'])} cv {fmt(s['cv'])} "
                     f"over {s['moving_frames']} moving frames")
        lines.append(f"  holds {s['holds']}, back-steps {s['back_steps']}")
        lines.append(f"  lead         mean {fmt(s['lead_mean'])} sd {fmt(s['lead_sd'])} (units, + = ahead)")
        if s["prev_known"]:
            lines.append(f"  prev != cur  {s['prev_ne_cur']} of {s['prev_known']} frames (render object could blend to an older position)")
        if s["blend_known"]:
            lines.append(f"  mixed frames {s['mixed']} of {s['blend_known']} (drawn between two positions)")
    hits = d["hits"]
    if hits:
        lines.append("")
        for sm in (1, 0):
            group = [h for h in hits if h["sm"] == sm]
            if not group:
                continue
            moved = [h for h in group if h["moved_after_judge"] > 0.05]
            lines.append(f"presses with smooth {'on' if sm else 'off'}: {len(group)}, "
                         f"dot moved after the judgement in {len(moved)} "
                         f"(max {fmt(max((h['moved_after_judge'] for h in group), default=None), 2)} units)")
        for h in hits[:strips_to_show]:
            lines.append("")
            lines.append(f"press at t={h['t']} ({'hit' if h['hit'] else 'miss'}, smooth "
                         f"{'on' if h['sm'] else 'off' if h['sm'] is not None else '?'}): judged {h['judged']:.3f}, "
                         f"shown at judge {h['shown_at_judge']:.3f}, moved after {h['moved_after_judge']:.3f}, "
                         f"dot removed after {fmt(h['removed_after_ms'], 1)} ms")
            for f in h["frames"]:
                lines.append(f"  {f['dt_ms']:+8.1f} ms  {f['mode']}{f['skip']}  shown {f['shown']:7.3f}  "
                             f"ideal {f['ideal']:7.3f}  new_steps {f['new_steps']}")
    return "\n".join(lines)


def main(argv=None):
    parser = argparse.ArgumentParser(description="Summarise fable2_meter.log.")
    parser.add_argument("log", help="path to fable2_meter.log")
    parser.add_argument("--json", action="store_true", help="print JSON instead of text")
    parser.add_argument("--strips", type=int, default=5, help="press strips to print (default 5)")
    args = parser.parse_args(argv)
    try:
        with open(args.log, encoding="utf-8", errors="replace") as f:
            records = read_log(f)
    except OSError as e:
        print(f"cannot read {args.log}: {e}", file=sys.stderr)
        return 1
    if not records:
        print("no records in the log", file=sys.stderr)
        return 1
    records.sort(key=lambda r: r.t)
    result = analyse(records)
    if args.json:
        print(json.dumps(result, indent=2))
    else:
        print(format_result(result, args.strips))
    return 0


if __name__ == "__main__":
    sys.exit(main())
