#!/usr/bin/env python3
"""Measure War Zone USA Rev 1 under host and guest timing experiments."""
import argparse
import json
import os
from pathlib import Path
import re
import shutil
import struct
import subprocess
import time

from benchmark_renderers import wait_until
from smoke_boot import command


MATCH_PHASE = "800790E8"
COUNTDOWN_LIMIT = "800790D4"
MATCH_TICKS = "800791EC"
SCHEDULER_STEP = 0x8002DD00
WAIT_MODE = "8005E3F0"
DISPLAY_ENV = 0x80049DA4
DRAW_FRAME = 0x8002C7D8
CLOCK_CODE = "800C0AE0"
# The main driver toggles 0x80080C80 once per scheduler step. The last
# variant advances the legacy match clock by that bit (0, then 1), leaving
# the game's 30-tick countdown and match-clock consumers on their old scale.
STOCK_CLOCK_CODE = (0x8c429ab8, 0, 0x14400005, 0x3c038008, 0x8c6291ec,
                    0, 0x24420001, 0xac6291ec)
PARITY_CLOCK_CODE = (0x8c429ab8, 0x3c038008, 0x14400005, 0x8c680c80,
                     0x8c6291ec, 0, 0x01021021, 0xac6291ec)
CLOCK_HOLD = "800B9AB8"
PRESENT = re.compile(r"([\d.]+) present FPS \| ([\d.]+) flips/s \| ([\d.]+) VBl/s")


def sample(args, backend, probe, guest_wait=None):
    suffix = guest_wait or probe or "stock"
    out = args.output / f"{backend}-{suffix}"
    out.mkdir(parents=True)
    exe = "WWF_War_Zone_Enhanced.exe"
    for filename in (exe, "game.toml", "game_options.toml"):
        shutil.copy2(args.build / filename, out)
    for directory in ("bios", "mods/bundled"):
        shutil.copytree(args.build / directory, out / directory)
    cards = out / "cards"
    shutil.copytree(args.cards, cards)
    shutil.copy2(Path(__file__).resolve().parents[1] / "mods/baseline-state.toml",
                 out / "mods/state.toml")
    env = {**os.environ, "PSX_DEBUG_SERVER": "1", "PSX_FPS_TELEMETRY": "1",
           "WWF_PERF_LOG": "1", "WWF_VBLANK_PROBE_HZ": str(probe or "")}
    def ask(name, /, **kwargs):
        return command(args.port, name, **kwargs)

    def query(name, **kwargs):
        for attempt in range(4):
            try:
                return ask(name, **kwargs)
            except (OSError, ValueError):
                if attempt == 3:
                    raise
                time.sleep(0.1)

    def read(address, size=4):
        data = query("read_ram", addr=address, len=size)["hex"]
        return int.from_bytes(bytes.fromhex(data), "little")

    def calls(target, frame0, frame1):
        entries = query("fntrace_dump", count=1000,
                      target_lo=f"{target:08x}", target_hi=f"{target + 4:08x}")["entries"]
        return [e for e in entries if frame0 <= e["frame"] < frame1]

    log_path = out / "runtime.log"
    with log_path.open("w", encoding="utf-8") as log:
        with subprocess.Popen([
            str(out / exe), "--disc", str(args.disc), "--renderer", backend,
            "--hidden-window", "--debug-port", str(args.port), "--memcard-dir", str(cards)
        ], cwd=out, env=env, stdout=log, stderr=subprocess.STDOUT) as game:
            try:
                wait_until(lambda: ask("turbo_loads")["game_started"], game, 90, "game entry")
                try:
                    ask("savestate", op="load", slot=args.slot)
                except (OSError, ValueError):
                    pass
                def loaded():
                    state = ask("savestate_status")
                    return state["last_op"] == "load" and state["last_slot"] == args.slot and state["last_ok"]
                wait_until(loaded, game, 20, "snapshot load")
                if read(MATCH_PHASE) != 5 or read("800C0AFC") != 0xac6291ec:
                    raise RuntimeError("Expected a USA Rev 1 in-ring checkpoint")
                if guest_wait:
                    if read("80015ae8") != 0x9442e3f0 or read("80015af8") != 0x24040002:
                        raise RuntimeError("Expected the USA Rev 1 display pacing branch")
                    if "GameShark disc compatibility USA Rev 1 executable verified" not in log_path.read_text(
                            encoding="utf-8", errors="replace"):
                        raise RuntimeError("The runtime did not verify the USA Rev 1 executable")
                    if read(WAIT_MODE, 2) != 1:
                        raise RuntimeError("Expected the stock two-VBlank wait in this checkpoint")
                    if guest_wait == "guest-one-vblank-retimed":
                        # Keep live instruction edits on a paused private guest.
                        clock = struct.pack("<8I", *STOCK_CLOCK_CODE)
                        if query("read_ram", addr=CLOCK_CODE, len=len(clock))["hex"] != clock.hex():
                            raise RuntimeError("The full match-clock instruction signature did not match")
                        ask("host_key", name="F1")
                        wait_until(lambda: query("menu_host")["paused"],
                                   game, 8, "host pause for private clock probe")
                        paused_frame = query("frame")["frame"]
                        time.sleep(0.2)
                        if query("frame")["frame"] != paused_frame:
                            raise RuntimeError("Guest advanced with the pause menu open")
                        patched = struct.pack("<8I", *PARITY_CLOCK_CODE).hex()
                        query("write_bulk", addr=CLOCK_CODE, hex=patched)
                        if query("read_ram", addr=CLOCK_CODE, len=len(clock))["hex"] != patched:
                            raise RuntimeError("Could not verify clock probe bytes")
                    if guest_wait != "stock":
                        query("write_bulk", addr=WAIT_MODE, hex="0000")
                    if guest_wait == "guest-one-vblank-retimed":
                        ask("host_key", name="F1")
                        wait_until(lambda: not query("menu_host")["paused"],
                                   game, 8, "host resume after clock probe")
                    for target in (SCHEDULER_STEP, DISPLAY_ENV, DRAW_FRAME):
                        query("fntrace_arm", target=f"{target:08x}")
                # The retained checkpoint stops at the countdown hold. Resume
                # that timer in this private runtime, using the same start for
                # every backend and pacing probe.
                if read(CLOCK_HOLD):
                    query("write_bulk", addr=CLOCK_HOLD, hex="00000000")
                time.sleep(0.5)
                t0 = time.monotonic()
                ticks0 = read(MATCH_TICKS)
                frame0 = query("frame")["frame"]
                limit0 = read(COUNTDOWN_LIMIT)
                time.sleep(args.seconds)
                ticks1 = read(MATCH_TICKS)
                elapsed = time.monotonic() - t0
                frame1 = query("frame")["frame"]
                frames = frame1 - frame0
                if read(MATCH_PHASE) != 5 or read(COUNTDOWN_LIMIT) != limit0 or ticks1 <= ticks0:
                    raise RuntimeError("The match did not remain in its active clock phase")
                result = {
                    "requested_backend": backend, "host_vblank_probe": probe,
                    "seconds": elapsed, "game_updates_per_second": (ticks1 - ticks0) / elapsed,
                    "game_seconds_elapsed": (ticks1 - ticks0) / 30,
                    "guest_vblanks_per_second": frames / elapsed,
                    "presentation": query("perf", window_ms=1000 * args.seconds),
                }
                if guest_wait:
                    expected = 1 if guest_wait == "stock" else 0
                    if read(WAIT_MODE, 2) != expected:
                        raise RuntimeError("The game rewrote the wait mode during the sample")
                    # Match the caller in the main frame driver.
                    scheduler = [e for e in calls(SCHEDULER_STEP, frame0, frame1)
                                 if int(e["ra"], 16) == 0x80015a90]
                    display = [e for e in calls(DISPLAY_ENV, frame0, frame1)
                               if int(e["ra"], 16) == 0x80015b28]
                    draws = [e for e in calls(DRAW_FRAME, frame0, frame1)
                             if int(e["ra"], 16) == 0x80015b74]
                    if not scheduler or not display or not draws:
                        raise RuntimeError("The pacing sample lacked scheduler, display or draw calls")
                    result["guest_wait"] = guest_wait
                    result["match_clock_ticks_per_second"] = result.pop("game_updates_per_second")
                    result["scheduler_steps_per_second"] = len(scheduler) / elapsed
                    result["display_env_calls_per_second"] = len(display) / elapsed
                    result["draw_submissions_per_second"] = len(draws) / elapsed
                    result["frame_range"] = [frame0, frame1]
                    (out / "in-ring-calls.json").write_text(json.dumps({
                        "scheduler": scheduler, "display_env": display, "draw_submission": draws,
                    }, indent=2) + "\n", encoding="utf-8")
            finally:
                if game.poll() is None:
                    try:
                        ask("quit")
                        game.wait(8)
                    except (OSError, ValueError, RuntimeError, subprocess.TimeoutExpired):
                        game.terminate()
                        game.wait(8)

    log_text = log_path.read_text(encoding="utf-8", errors="replace")
    actual_backend = re.search(r"War Zone: active renderer (\w+)", log_text)
    if not actual_backend or actual_backend[1].lower() != backend:
        raise RuntimeError("The requested renderer was unavailable")
    if probe and f"native guest VBlank pacing at {probe} FPS" not in log_text:
        raise RuntimeError("The VBlank pacing probe was unavailable")
    telemetry = [PRESENT.search(line) for line in log_text.splitlines() if line.startswith("WWF_PERF")]
    result["flip_rate_samples"] = [float(row[2]) for row in telemetry if row]
    (out / "metrics.json").write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8")
    print(f"{out.name}: {(ticks1 - ticks0) / elapsed:.2f} match clock ticks/s, "
          f"{result['guest_vblanks_per_second']:.2f} VBlanks/s", flush=True)
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build", type=Path, required=True)
    parser.add_argument("--disc", type=Path, required=True)
    parser.add_argument("--cards", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--slot", type=int, default=0)
    parser.add_argument("--port", type=int, default=14409)
    parser.add_argument("--seconds", type=int, choices=(4, 5, 6, 7, 8), default=5)
    parser.add_argument("--backend", choices=("opengl", "vulkan"), action="append")
    parser.add_argument("--probe", choices=(0, 60, 120), type=int, action="append")
    parser.add_argument("--guest-wait", action="store_true",
                        help="Compare the guest wait and match clock probes at stock hardware cadence")
    args = parser.parse_args()
    if args.guest_wait and args.probe and args.probe != [0]:
        parser.error("--guest-wait runs at stock hardware cadence")
    args.build = args.build.resolve(strict=True)
    args.disc = args.disc.resolve(strict=True)
    args.cards = args.cards.resolve(strict=True)
    args.output = args.output.resolve()
    backends = args.backend or ("opengl", "vulkan")
    if args.guest_wait:
        modes = ("stock", "guest-one-vblank", "guest-one-vblank-retimed")
        results = [sample(args, backend, 0, mode) for backend in backends for mode in modes]
    else:
        results = [sample(args, backend, probe)
                   for backend in backends for probe in (args.probe or (0, 60, 120))]
    (args.output / "comparison.json").write_text(json.dumps(results, indent=2) + "\n", encoding="utf-8")


if __name__ == "__main__":
    main()
