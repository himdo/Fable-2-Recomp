#!/usr/bin/env python3
"""   Sweep the live REGPU_* switches in the running game and take a screenshot
with each one turned on and off.

Drives the game through the ReGPU debug server, using the bundled tools
(thirdparty/ReGPU/tools/regpuctl.py) as the front end:

  1. ping                    -- the game must be running (REGPU_DEBUG=1)
  2. capture                 -- what F12 does: traces the next frame into out/capture
  3. switches                -- every live switch and its current state
  4. for each switch:
       switch <NAME> 1       -- turn it on, wait 10 s, shot <NAME>.on.png
       wait 3 s
       switch <NAME> 0       -- turn it off, wait 10 s, shot <NAME>.off.png
       wait 3 s
       -- then the next switch
  5. restores every switch to its original state at the end

The 10 s settle and 3 s gap before/after each shot keep the on/off frames
from bleeding into each other; the shots are named for their switch, so the
screenshots line up with the switches in the game.

Usage:
  python tools/regpu_switch_sweep.py [--exe PATH] [--shots OUT_DIR]
                                      [--settle-wait SEC] [--gap-wait SEC]

Requires the game to be running with REGPU_DEBUG=1 (regpuctl.py start sets it).
This script does not start or stop the game; it leaves it running.
"""
import argparse
import json
import subprocess
import sys
import time
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parent.parent
REGPUCTL = REPO_ROOT / "thirdparty" / "ReGPU" / "tools" / "regpuctl.py"
DEFAULT_EXE = REPO_ROOT / "out" / "build" / "win-amd64-release" / "fable_2.exe"


def log(msg):
    print(f"[sweep] {msg}", flush=True)


def call(args, game_dir, timeout=30):
    """Run one regpuctl.py command; return the parsed reply (or None on failure)."""
    try:
        proc = subprocess.run(
            [sys.executable, str(REGPUCTL)] + args,
            cwd=game_dir, capture_output=True, text=True, timeout=timeout,
        )
    except subprocess.TimeoutExpired:
        log(f"timeout running: {' '.join(args)}")
        return None
    out = proc.stdout.strip()
    reply = None
    try:
        reply = json.loads(out)
    except json.JSONDecodeError:
        pass
    if reply is None:
        # regpuctl prints the reply on one line; show whatever it printed.
        log(f"no JSON reply for {' '.join(args)}: {out or proc.stderr.strip()[:300]}")
        return {"ok": False, "note": "unparseable reply"}
    if not reply.get("ok"):
        log(f"command failed: {' '.join(args)} -> {json.dumps(reply)[:300]}")
    return reply


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--exe", default=str(DEFAULT_EXE),
                    help="path to the fable_2 executable (its directory is the CWD for regpuctl)")
    ap.add_argument("--shots", default="out/switches",
                    help="directory (relative to the exe, or absolute) for the per-switch PNGs")
    ap.add_argument("--settle-wait", default=10.0, type=float,
                    help="seconds to wait after each switch flip before the shot (default 10)")
    ap.add_argument("--gap-wait", default=3.0, type=float,
                    help="seconds to wait after each shot (and before the loop moves on) (default 3)")
    ap.add_argument("--keep-going", action="store_true",
                    help="keep the game running with the sweep's switches left as-is (default: restore originals)")
    ap.add_argument("--only", metavar="NAMES",
                    help="comma-separated list of switches to sweep (default: every live switch)")
    args = ap.parse_args()

    game_exe = Path(args.exe)
    if not game_exe.exists():
        log(f"game executable not found: {game_exe}")
        return 1
    game_dir = game_exe.parent

    if not REGPUCTL.exists():
        log(f"regpuctl.py not found: {REGPUCTL}")
        return 1

    # 1. Ping: the game must be running with the debug server.
    log("pinging the debug server")
    reply = call(["ping"], game_dir)
    if not reply or not reply.get("ok"):
        log("the game is not running with REGPU_DEBUG=1 (start it with regpuctl.py start)")
        log("nothing was done; leaving the game alone")
        return 1
    log("game is running")

    # 2. Capture: what F12 does - traces the next frame into out/capture.
    log("running capture")
    reply = call(["capture"], game_dir)
    if reply and reply.get("ok"):
        log("capture requested (traced into out/capture)")
    else:
        log("capture failed or did not respond; continuing")

    # 3. Switches: every live switch and its current state.
    log("fetching the live switch list")
    reply = call(["switches"], game_dir)
    if not reply or not reply.get("ok"):
        log("could not fetch the switch list; nothing was done")
        return 1
    switches = reply.get("switches") or {}
    if not switches:
        log("the switch list is empty; nothing was done")
        return 1
    if args.only:
        wanted = {w.strip().upper() for w in args.only.split(",") if w.strip()}
        switches = {n: v for n, v in switches.items() if n.upper() in wanted}
        log(f"filtering to {len(switches)} switches: {', '.join(sorted(switches))}")
    original = dict(switches)
    log(f"{len(switches)} switches live")

    # 4. Sweep: on -> settle -> shot -> gap -> off -> settle -> shot -> gap -> next.
    shot_dir = args.shots

    shots_taken = 0
    shots_failed = 0

    def flip(name, state):
        """Turn a switch on or off; return True if the flip went through."""
        value = "1" if state == "on" else "0"
        log(f"  switch {name} {state}")
        reply = call(["switch", name, value], game_dir)
        if reply and reply.get("ok") and reply.get("reached"):
            return True
        if reply and reply.get("ok"):
            log(f"  note: switch {name} not reached yet by the renderer; state will apply when it is")
            return True
        log(f"  failed to flip {name} to {state}")
        return False

    def snap(name, state):
        shot_path = f"{shot_dir}/{name}.{state}.png"
        reply = call(["shot", shot_path], game_dir, timeout=90)
        if reply and reply.get("ok"):
            log(f"  shot: {reply.get('path', shot_path)} (frame {reply.get('frame')})")
            return True
        log(f"  shot failed for {name} ({state})")
        return False

    try:
        for name in sorted(switches):
            original_on = original.get(name)
            log(f"--- {name} (was {'on' if original_on else 'off'})")

            if flip(name, "on"):
                time.sleep(args.settle_wait)
                if snap(name, "on"):
                    shots_taken += 1
                else:
                    shots_failed += 1

            time.sleep(args.gap_wait)

            if flip(name, "off"):
                time.sleep(args.settle_wait)
                if snap(name, "off"):
                    shots_taken += 1
                else:
                    shots_failed += 1

            time.sleep(args.gap_wait)
    finally:
        # 5. Restore the original switch states (unless the caller asked to keep).
        if not args.keep_going:
            log("restoring the original switch states")
            for name, on in original.items():
                value = "1" if on else "0"
                call(["switch", name, value], game_dir)

    log(f"done: {shots_taken} shots, {shots_failed} failed, {len(switches)} switches")
    return 0 if shots_taken else 1


if __name__ == "__main__":
    sys.exit(main())
