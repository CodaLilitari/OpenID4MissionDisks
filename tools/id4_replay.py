#!/usr/bin/env python3
"""Record or compare observations from the native player. Python 3.10+, standard library."""
from __future__ import annotations

import argparse
from dataclasses import dataclass
from collections import defaultdict
import hashlib
import json
import os
from pathlib import Path
import queue
import subprocess
import sys
import tempfile
import threading

from id4_verify import ROOT, load_known_files, verify_disks

DEFAULT_RUNNER = Path(os.environ.get("ID4_HEADLESS", ROOT / "build" /
                                    ("id4_headless.exe" if os.name == "nt" else "id4_headless")))
SEED = 0x1D401996
MAX_STEPS = 10000
ACTIONS = ("move", "down", "up", "click", "double")
# Keep execution mode and translation coverage separate from observable behavior.
FIELDS = ("tick", "frame", "tempo", "paused", "quit", "rng", "handlers", "distinct_handlers",
          "loop_limits", "unknown_opcodes", "unresolved_calls", "mouse_x", "mouse_y",
          "mouse_down", "click_on", "sound1", "sound2", "different_pixels", "frame_crc32")
FORMAT = "id4-headless-v1"


def check(condition, message):
    if not condition:
        raise ValueError(message)


def integer(value, lower, upper):
    return type(value) is int and lower <= value <= upper


def validate_input(action, x, y, state):
    check(action in ACTIONS and integer(x, 0, state["width"] - 1)
          and integer(y, 0, state["height"] - 1), "Invalid action or stage coordinates")


@dataclass(frozen=True)
class Player:
    path: Path
    options: tuple = ()


def player_arguments(parser):
    parser.add_argument("--runner", type=Path, default=DEFAULT_RUNNER)
    for flag in ("--hd", "--hd-audio", "--hd-textures"):
        parser.add_argument(flag, action="store_const", const=flag)
    parser.add_argument("--hd-pack", type=Path)


def player_from(args):
    flags = tuple(f for f in (args.hd, args.hd_audio, args.hd_textures) if f)
    if args.hd_pack:
        flags += ("--hd-pack", args.hd_pack.resolve())
    return Player(args.runner, flags)


class Session:
    """One native process owns the movie, input state, mixer and simulation clock."""

    def __init__(self, runner, disk: Path, seed=SEED):
        check(integer(seed, 1, 0xffffffff), "Seed must be a positive uint32")
        self.disk = disk.resolve(strict=True)
        check(self.disk.is_file(), "Choose one projector file")
        self.seed = seed
        self.temp = tempfile.TemporaryDirectory(prefix="id4-stage-")
        self.lines = queue.Queue()
        try:
            player = runner if isinstance(runner, Player) else Player(runner)
            command = [player.path.resolve(), *player.options, "--stdio", self.disk,
                       "--seed", str(seed), "--out-dir", self.temp.name]
            self.proc = subprocess.Popen(command, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                         text=True, encoding="ascii")
        except OSError:
            self.temp.cleanup()
            raise
        self.reader = threading.Thread(target=self._read, daemon=True)
        self.reader.start()
        try:
            self.request()
        except BaseException:
            self.close()
            raise

    def _read(self):
        try:
            for line in self.proc.stdout:
                self.lines.put(line)
        finally:
            self.lines.put(None)

    def request(self, command=None):
        if command is not None:
            self.proc.stdin.write(command + "\n")
            self.proc.stdin.flush()
        try:
            line = self.lines.get(timeout=30)
        except queue.Empty:
            self.proc.kill()
            raise ValueError("Timed out waiting for the native headless player") from None
        check(line is not None, "Native player stopped. Check projector and runner.")
        row = json.loads(line)
        if "error" in row:
            raise ValueError(row["error"])
        self.state = row
        return row

    def send_input(self, action, x, y):
        validate_input(action, x, y, self.state)
        return self.request(f"{action} {x} {y}")

    def step(self, count=1):
        check(integer(count, 1, MAX_STEPS), f"Step count must be 1 through {MAX_STEPS}")
        return self.request(f"step {count}")

    def capture(self, out_png):
        dest = Path(out_png).resolve()
        check(dest.suffix.lower() == ".png" and not dest.is_relative_to(self.disk.parent),
              "Choose a new .png outside the projector folder")
        state = self.request("capture")
        digest = hashlib.sha256()
        with (Path(self.temp.name) / "stage.png").open("rb") as image, dest.open("xb") as output:
            for data in iter(lambda: image.read(32768), b""):
                digest.update(data)
                output.write(data)
        return dict(tick=state["tick"], width=state.get("display_width", state["width"]),
                    height=state.get("display_height", state["height"]),
                    frame_crc32=state["frame_crc32"], sha256=digest.hexdigest())

    def close(self):
        if not self.proc.stdin.closed:
            try:
                self.proc.stdin.close()
            except BrokenPipeError:
                pass
            try:
                self.proc.wait(timeout=2)
            except subprocess.TimeoutExpired:
                self.proc.kill()
                self.proc.wait()
            self.reader.join()
            self.proc.stdout.close()
            self.temp.cleanup()

    def __enter__(self):
        return self

    def __exit__(self, *args):
        self.close()


def inputs_by_tick(events, frames, initial):
    check(isinstance(events, list), "Events must be an array")
    grouped = defaultdict(list)
    for event in events:
        check(isinstance(event, dict) and set(event) == {"tick", "action", "x", "y"}
              and integer(event["tick"], 1, frames), "Expected tick, action, x, y within replay")
        validate_input(event["action"], event["x"], event["y"], initial)
        grouped[event["tick"]].append(event)
    return grouped


def observations(session, frames, events, *, wait_clicks=None):
    check(integer(frames, 1, MAX_STEPS), f"Frames must be 1 through {MAX_STEPS}")
    grouped = inputs_by_tick(events, frames, session.state)
    if wait_clicks is not None:
        check(not events, "Choose either explicit input or automatic wait clicks")
        check("waiting_for_input" in session.state, "Runner does not expose input waits")
    yield session.state  # after startMovie, before the first step
    for tick in range(1, frames + 1):
        if session.state["quit"]:
            return
        if wait_clicks is not None and session.state["waiting_for_input"]:
            click = dict(tick=tick, action="click", x=session.state["width"] // 2,
                         y=session.state["height"] // 2)
            grouped[tick].append(click)
            wait_clicks.append(click)
        for event in grouped[tick]:
            session.send_input(event["action"], event["x"], event["y"])
            check(not session.state["quit"], f"Input ended the movie before step {tick}")
        yield session.step()


def record(runner, disk, frames, events, seed=SEED, *, advance_waits=False):
    with Session(runner, disk, seed) as session:
        initial = session.state
        clicks = [] if advance_waits else None
        stream = observations(session, frames, events, wait_clicks=clicks)
        rows = [{k: row[k] for k in FIELDS} for row in stream]
        check(len(rows) == frames + 1, "Movie ended before requested recording length")
        return dict(format=FORMAT, sha1=initial["sha1"], seed=seed, mode=initial["mode"],
                    frames=frames, events=clicks if advance_waits else [dict(event) for event in events],
                    states=rows)


def valid_fields(row):
    return all(key in FIELDS and type(value) is (bool if key in ("paused", "quit", "mouse_down") else int)
               for key, value in row.items())


def validate_trace(trace):
    check(isinstance(trace, dict) and trace.get("format") == FORMAT
          and trace.get("mode") in ("dynamic", "static") and isinstance(trace.get("events"), list)
          and isinstance(trace.get("sha1"), str) and len(trace["sha1"]) == 40
          and integer(trace.get("seed"), 1, 0xffffffff)
          and integer(trace.get("frames"), 1, MAX_STEPS), "Invalid trace header")
    rows = trace.get("states")
    check(isinstance(rows, list) and len(rows) == trace["frames"] + 1, "Incomplete trace")
    for tick, row in enumerate(rows):
        check(isinstance(row, dict) and set(row) == set(FIELDS) and row["tick"] == tick and
              valid_fields(row), f"Invalid observation at tick {tick}")


def compare(runner, disk, trace):
    validate_trace(trace)
    with Session(runner, disk, trace["seed"]) as session:
        initial = session.state
        check(initial["sha1"] == trace["sha1"], "Trace belongs to a different projector")
        report = dict(matched=False, source_mode=trace["mode"], mode=initial["mode"],
                      static_fns=initial["static_fns"], frames=trace["frames"], matched_steps=0)
        stream = observations(session, trace["frames"], trace["events"])
        for tick, expected in enumerate(trace["states"]):
            actual = next(stream, None)
            if actual is None:
                return dict(report, first_difference={"tick": tick, "field": "end_of_movie"})
            for key in FIELDS:
                if expected[key] != actual[key]:
                    return dict(report, first_difference=dict(tick=tick, field=key,
                                expected=expected[key], actual=actual[key]))
            report["matched_steps"] = tick
        return dict(report, matched=True, handlers=actual["handlers"], static_calls=actual["static_calls"],
                    distinct_handlers=actual["distinct_handlers"], first_difference=None)


def save_trace(dest, trace, game_dir):
    check(dest.suffix == ".id4trace" and not dest.resolve().is_relative_to(game_dir.resolve()),
          "Use a new .id4trace path outside the game directory")
    # Matching runs should also produce byte-identical recordings on Windows and Linux.
    with dest.open("x", encoding="utf-8", newline="\n") as output:
        json.dump(trace, output, separators=(",", ":"))
        output.write("\n")


def _routes(*, missions):
    kind = "mission" if missions else "interaction"
    folder = ROOT / "tests" / "inputs"
    routes = read_json(folder / f"{kind}-routes.json")
    slugs = {d["slug"] for d in load_known_files()["disks"]}
    check(isinstance(routes, dict), f"Invalid {kind} routes")
    if missions:
        completed = [name.partition("-")[0] for name in routes if name.endswith(("-win", "-tour"))]
        check(sorted(completed) == sorted(slugs), "Expected a win or tour for every disk")
        folder /= "missions"
    else:
        check(set(routes) == slugs, "Expected one interaction route per disk")
    for name, route in routes.items():
        error = f"Invalid {kind} route for {name}"
        check(isinstance(route, dict) and set(route) == {"frames", "input", "checkpoints"}
              and integer(route["frames"], 1, MAX_STEPS) and isinstance(route["input"], str)
              and Path(route["input"]).name == route["input"] and route["input"].endswith(".json"), error)
        slug, _, outcome = name.partition("-")
        if missions:
            check(slug in slugs and outcome in ("win", "tour", "retry", "loss", "move", "hits")
                  and route["input"] == name + ".json", error)
        events = read_json(folder / route["input"])
        inputs_by_tick(events, route["frames"], {"width": 640, "height": 480})
        stops = route["checkpoints"]
        check(isinstance(stops, list) and stops, error)
        by_tick = {}
        previous = 0
        for stop in stops:
            check(isinstance(stop, dict) and {"tick", "frame"} <= set(stop) and valid_fields(stop)
                  and integer(stop["tick"], previous + 1, route["frames"]), error)
            previous = stop["tick"]
            by_tick[previous] = stop
        if missions:
            # Press-free pointer paths are controls for the same route with firing enabled.
            complete = outcome not in ("move", "hits")
            check(events and previous == route["frames"] and stops[-1].get("quit") is complete
                  and any("frame_crc32" in s for s in stops[:-1]), error)
            check(all(a["tick"] <= b["tick"] for a, b in zip(events, events[1:])), error)
        # A separate press stays down until the matching release, even when
        # the script polls the button inside a loop. Atomic clicks are separate.
        held = None
        for event in events:
            tick, action = event["tick"], event["action"]
            expected = by_tick.get(tick, {})
            if action == "down":
                check(held is None and integer(expected.get("click_on"), 1, 48)
                      and expected.get("mouse_down") is True, error)
                held = tick
            elif action == "up":
                check(held is not None and tick > held and expected.get("mouse_down") is False, error)
                held = None
            elif action != "move":
                check(held is None, error)
        check(held is None and (any(e["action"] == "down" for e in events)
                                or (missions and outcome == "move")), error)
        route["events"] = events
    return routes


def interaction_routes():
    """Read the fixed-seed routes. Each press must have an expected target."""
    return _routes(missions=False)


def mission_routes():
    """Read the extended playthroughs, gallery tours and paired controls."""
    return _routes(missions=True)


def checkpoint_difference(trace, checkpoints):
    """Catch a missed control even when the two runners agree on the miss."""
    for stop in checkpoints:
        actual = trace["states"][stop["tick"]]
        for field, expected in stop.items():
            if actual[field] != expected:
                return dict(tick=stop["tick"], field=field, expected=expected, actual=actual[field])
    return None


def sweep(runner, folder, static, frames, seed, trace_dir=None, *, advance_waits=False,
          interactions=False, missions=False):
    """Fail closed on missing disks, wrong build, fallback calls or incomplete coverage."""
    check(folder.is_dir(), "Sweep requires a directory")
    check(not (interactions and missions), "Choose one fixed route set")
    fixed = interactions or missions
    check(not fixed or (not advance_waits and frames is None and seed == SEED),
          "Interaction and mission routes have fixed inputs, lengths and seed")
    if not fixed and frames is None:
        frames = 120
    catalog = {rec["slug"]: rec for rec in load_known_files()["disks"]}
    if missions:
        routes = mission_routes()
    elif interactions:
        routes = interaction_routes()
    else:
        routes = dict.fromkeys(catalog)
    verified = verify_disks(folder, require_all=True)
    check(verified["ok"], "Run id4_verify.py verify --require-all on the supplied folder first")
    paths = {f["disk"]: folder / f["path"] for f in verified["files"] if f["status"] == "verified"}
    results = []
    for name, route in routes.items():
        rec = catalog[name.partition("-")[0] if missions else name]
        disk = paths[rec["disk"]]
        trace = record(runner, disk, route["frames"] if route else frames,
                       route["events"] if route else [], seed, advance_waits=advance_waits)
        check(trace["sha1"] == rec["sha1"] and trace["mode"] == "dynamic",
              "Expected the dynamic runner and verified projector")
        if trace_dir:
            save_trace(trace_dir / (name + ".id4trace"), trace, folder)
        row = compare(static, disk, trace)
        if advance_waits:
            row["wait_clicks"] = [event["tick"] for event in trace["events"]]
        if route:
            row.update(input=route["input"], events=len(route["events"]), checkpoints=len(route["checkpoints"]),
                       checkpoint_difference=checkpoint_difference(trace, route["checkpoints"]))
        end = trace["states"][-1]
        row.update(disk=rec["disk"], nonuniform_steps=sum(s["different_pixels"] > 0 for s in trace["states"][1:]),
                   **{k: end[k] for k in ("loop_limits", "unresolved_calls", "unknown_opcodes")})
        row["ok"] = (row["matched"] and not row.get("checkpoint_difference") and row["mode"] == "static"
                     and row["static_fns"] == rec["handlers"] and row["static_calls"] == row["handlers"]
                     and row["handlers"] > 0 and row["nonuniform_steps"] > 0 and not any(row[k] for k in
                         ("loop_limits", "unresolved_calls", "unknown_opcodes")))
        results.append(row)
    result = dict(ok=all(row["ok"] for row in results), disks=results, seed=seed, frames=frames)
    if fixed:
        # These routes have different lengths. Keep frames as the per-disk
        # option and report the actual totals separately.
        result.update(total_steps=sum(row["frames"] for row in results),
                      events=sum(row["events"] for row in results),
                      checkpoints=sum(row["checkpoints"] for row in results))
    return result


def read_json(path):
    return json.loads(Path(path).read_text(encoding="utf-8"))


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    player_arguments(ap)
    sub = ap.add_subparsers(dest="cmd", required=True)
    for command in ("record", "compare", "sweep"):
        p = sub.add_parser(command)
        p.add_argument("path", type=Path, help="One projector, or POWERDS for sweep")
        if command != "sweep":
            p.add_argument("trace", type=Path)
        else:
            p.add_argument("--static", type=Path, required=True)
            p.add_argument("--trace-dir", type=Path, help="Existing directory for new traces")
            mode = p.add_mutually_exclusive_group()
            mode.add_argument("--advance-waits", action="store_true",
                              help="Record a center click at each input wait and replay those exact clicks")
            mode.add_argument("--interactions", action="store_true",
                              help="Exercise each disk's controls with fixed routes and verify checkpoints")
            mode.add_argument("--missions", action="store_true",
                              help="Replay full missions, tours, retries and paired controls")
        if command != "compare":
            p.add_argument("--frames", type=int, default=120 if command == "record" else None)
            p.add_argument("--seed", type=int, default=SEED)
        if command == "record":
            p.add_argument("--events", type=Path, help="JSON array of mouse events")
    args = ap.parse_args()
    try:
        player = player_from(args)
        if args.cmd == "record":
            events = read_json(args.events) if args.events else []
            trace = record(player, args.path, args.frames, events, args.seed)
            save_trace(args.trace, trace, args.path.resolve().parent)
            result = {k: trace[k] for k in ("format", "sha1", "mode", "frames", "seed")}
        elif args.cmd == "compare":
            result = compare(player, args.path, read_json(args.trace))
        else:
            static = Player(args.static, player.options)
            result = sweep(player, args.path, static, args.frames, args.seed, args.trace_dir,
                           advance_waits=args.advance_waits, interactions=args.interactions, missions=args.missions)
        print(json.dumps(result))
        return 0 if result.get("ok", result.get("matched", True)) else 2
    except (OSError, ValueError) as error:
        print(error, file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
