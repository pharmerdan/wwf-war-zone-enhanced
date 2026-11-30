#!/usr/bin/env python3
"""Run the same offline War Zone replay checkpoint with each Windows renderer."""
import argparse
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import time

from smoke_boot import command


def wait_until(check, process, seconds, stage):
    deadline = time.monotonic() + seconds
    while time.monotonic() < deadline:
        if process.poll() is not None:
            raise RuntimeError(f"Runtime exited with {process.returncode} during {stage}")
        try:
            result = check()
            if result:
                return result
        except (OSError, ValueError):
            pass
        time.sleep(0.25)
    raise RuntimeError(f"Timed out during {stage}")


def exercise_hotkeys(ask, process, out):
    lost_replies = []

    def key(name):
        try:
            ask("host_key", name=name)
        except (OSError, ValueError):
            # Verify the resulting state instead of sending a second toggle.
            lost_replies.append(name)

    before = ask("frame")["frame"]
    key("F1")
    menu = wait_until(lambda: (status if (status := ask("menu_host"))["open"] else None),
                      process, 5, "F1 menu")
    frame = ask("frame")["frame"]
    time.sleep(0.3)
    if frame != ask("frame")["frame"] or not menu["paused"] or not menu["ui_capture"]:
        raise RuntimeError("F1 did not pause the guest and capture input")
    key("F1")
    wait_until(lambda: not ask("menu_host")["open"] and ask("frame")["frame"] > before + 5,
               process, 5, "F1 resume")
    key("F2")
    time.sleep(0.25)
    key("F2")
    key("F3")
    time.sleep(0.25)
    key("F3")
    screenshots = out / "screenshots"
    prior = set(screenshots.glob("*.png"))
    key("F12")
    def screenshot():
        for file in set(screenshots.glob("*.png")) - prior:
            with file.open("rb") as stream:
                if stream.read(8) == b"\x89PNG\r\n\x1a\n":
                    return file.name
        return None
    return {"pause": menu, "screenshot": wait_until(screenshot, process, 8, "F12 PNG"),
            "lost_key_replies": lost_replies}


def benchmark(args, backend):
    out = args.output / backend
    out.mkdir(parents=True)
    exe = "WWF_War_Zone_Enhanced.exe"
    for filename in (exe, "game.toml", "game_options.toml"):
        shutil.copy2(args.build / filename, out)
    for directory in ("bios", "mods/bundled"):
        shutil.copytree(args.build / directory, out / directory, dirs_exist_ok=True)
    cards = out / "cards"
    shutil.copytree(args.cards, cards, dirs_exist_ok=True)
    profile = (Path(__file__).resolve().parents[1] / "mods/baseline-state.toml").read_text(
        encoding="utf-8").replace('resolution = "1x"', f'resolution = "{args.scale}x"')
    if args.aspect != "4:3":
        profile += f'''
[[feature]]
package_id = "wwfwarzone.presentation.widescreen"
id = "widescreen"
enabled = true

[feature.values]
aspect = "{args.aspect}"
'''
    if args.filtered:
        profile += '''
[[feature]]
package_id = "psx.enhancement.image-filtering"
id = "image-filtering"
enabled = true

[feature.values]
texture_filtering = "bilinear"
'''
    if args.pgxp:
        profile += '''
[[feature]]
package_id = "psx.enhancement.pgxp"
id = "pgxp"
enabled = true
'''
    (out / "mods/state.toml").write_text(profile, encoding="utf-8")
    if args.test_cheats:
        (out / "war-zone-cheats.txt").write_text(
            'WWF-WAR-ZONE-CHEATS-1 SLUS-00495-REV1\n0 1\n"Integration fixture" 1\n'
            '1 "Isolated RAM probe" "Automated" "" "801E7F00 1234\nD01E7F00 1234\n'
            '50000301 0001\n301E7F02 00FE"\n', encoding="utf-8", newline="\n")
    log_path = out / "runtime.log"
    cmd = [str(out / exe), "--disc", str(args.disc), "--renderer", backend,
           "--hidden-window", "--debug-port", str(args.port), "--memcard-dir", str(cards)]
    env = {**os.environ, "PSX_DEBUG_SERVER": "1", "PSX_FPS_TELEMETRY": "1",
           "WWF_PERF_LOG": "1", "PSX_RUNTIME_PERF_DIAG": "1"}
    result = {"requested": backend, "requested_scale": args.scale,
              "requested_aspect": args.aspect, "requested_filtering": args.filtered,
              "requested_pgxp": args.pgxp}
    def ask(verb, **fields):
        # Loading a state can close a connection during the runtime resume.
        # Re-read queries without resending an input or save/load request.
        readings = {"turbo_loads", "savestate_status", "gpu_state", "frame",
                    "perf", "video_info", "menu_host", "read_ram"}
        for attempt in range(5):
            try:
                return command(args.port, verb, **fields)
            except (OSError, ValueError):
                if verb not in readings or attempt == 4:
                    raise
                time.sleep(0.1)
    with log_path.open("w", encoding="utf-8") as log:
        with subprocess.Popen(cmd, cwd=out, env=env, stdout=log,
                              stderr=subprocess.STDOUT) as process:
            try:
                wait_until(lambda: ask("turbo_loads")["game_started"], process, 90, "game entry")
                try:
                    ask("savestate", op="load", slot=args.slot)
                except (OSError, ValueError) as error:
                    # A state load can complete even when its TCP reply was lost.
                    # Poll the operation result before treating the load as failed.
                    result["checkpoint_reply_lost"] = str(error)
                def loaded():
                    state = ask("savestate_status")
                    return state.get("last_op") == "load" and state.get("last_ok")
                wait_until(loaded, process, 20, "checkpoint load")
                wait_until(lambda: ask("gpu_state")["width"] == 640,
                           process, 20, "640-pixel ring frame")
                time.sleep(2)
                ask("perf", reset=1)
                start = ask("frame")["frame"]
                wall = time.monotonic()
                time.sleep(args.seconds)
                result["cadence"] = ask("perf", window_ms=args.seconds * 1000)
                result["guest_vblanks_per_second"] = (ask("frame")["frame"] - start) / (
                    time.monotonic() - wall)
                result["video"] = ask("video_info")
                if args.test_cheats:
                    result["cheat_bytes"] = wait_until(
                        lambda: (value if (value := ask("read_ram", addr="801E7F00", len=5)["hex"])
                                 == "3412feff00" else None),
                        process, 5, "GameShark RAM probe")
                if args.test_hotkeys:
                    result["hotkeys"] = exercise_hotkeys(ask, process, out)
            except (RuntimeError, ValueError, OSError) as error:
                result["error"] = str(error)
            finally:
                if process.poll() is None:
                    try:
                        ask("quit")
                    except (RuntimeError, ValueError, OSError):
                        pass
                    try:
                        process.wait(timeout=8)
                    except subprocess.TimeoutExpired:
                        process.terminate()
                        process.wait(timeout=8)
                result["exit_code"] = process.returncode
    lines = log_path.read_text(encoding="utf-8", errors="replace").splitlines()
    for line in lines:
        match = re.search(r"War Zone: active renderer (\w+), internal scale (\d+)x", line)
        if match:
            result["active"] = match[1].lower()
            result["scale"] = int(match[2])
    result["warnings"] = [line for line in lines if re.search(
        r"vulkan.*(failed|fallback|unavailable)|VK_ERROR|\[VK\]", line, re.IGNORECASE)]
    expected = "opengl" if args.expect_vulkan_fallback and backend == "vulkan" else backend
    if result.get("active") != expected:
        result.setdefault("error", f"Expected active renderer {expected}")
    if args.test_hotkeys and "hotkeys" in result:
        if not any("War Zone: graphics comparison original" in line for line in lines) or not any(
                "War Zone: graphics comparison enhanced" in line for line in lines):
            result.setdefault("error", "F2 did not report both graphics presets")
    (out / "metrics.json").write_text(json.dumps(result, indent=2), encoding="utf-8")
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build", type=Path, required=True)
    parser.add_argument("--disc", type=Path, required=True)
    parser.add_argument("--cards", type=Path, required=True, help="Directory containing an in-ring OpenBIOS state")
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--slot", type=int, default=0)
    parser.add_argument("--seconds", type=int, choices=range(2, 6), default=4)
    parser.add_argument("--port", type=int, default=14386)
    parser.add_argument("--backend", choices=("opengl", "vulkan", "software"), action="append")
    parser.add_argument("--scale", choices=(1, 2, 4, 6, 8), type=int, default=1)
    parser.add_argument("--aspect", choices=("4:3", "16:9", "21:9", "32:9"), default="4:3")
    parser.add_argument("--filtered", action="store_true")
    parser.add_argument("--pgxp", action="store_true")
    parser.add_argument("--test-hotkeys", action="store_true")
    parser.add_argument("--test-cheats", action="store_true")
    parser.add_argument("--expect-vulkan-fallback", action="store_true")
    args = parser.parse_args()
    args.output = args.output.resolve()
    args.disc = args.disc.resolve(strict=True)
    metrics = []
    for backend in args.backend or ("opengl", "vulkan", "software"):
        result = benchmark(args, backend)
        metrics.append(result)
        print(backend, result.get("error") or result["cadence"], flush=True)
    (args.output / "comparison.json").write_text(json.dumps(metrics, indent=2), encoding="utf-8")
    return int(any("error" in result for result in metrics))


if __name__ == "__main__":
    raise SystemExit(main())
