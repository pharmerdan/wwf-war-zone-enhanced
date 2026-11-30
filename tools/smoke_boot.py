#!/usr/bin/env python3
"""Exercise the launcher's disc check and follow the runtime to game entry."""
import argparse
import json
import os
from pathlib import Path
import re
import socket
import subprocess
import tempfile
import time

PROJECT = Path(__file__).resolve().parents[1]


def command(port, cmd, **params):
    request = {"id": 1, "cmd": cmd, **params}
    with socket.create_connection(("127.0.0.1", port), timeout=3) as connection:
        connection.sendall(json.dumps(request).encode() + b"\n")
        with connection.makefile("rb") as response:
            result = json.loads(response.readline())
    if not result.get("ok"):
        raise RuntimeError(f"{cmd}: {result}")
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("disc", type=Path)
    parser.add_argument("--build-dir", type=Path, default=PROJECT / "build-release")
    parser.add_argument("--log-dir", type=Path, default=PROJECT / "build-release" / "smoke")
    parser.add_argument("--port", type=int, default=14370)
    parser.add_argument("--timeout", type=float, default=120)
    args = parser.parse_args()
    disc = args.disc.resolve(strict=True)
    build_dir = args.build_dir.resolve()
    exe_name = (build_dir / "psxrecomp_exe_name-psx-runtime.txt").read_text().strip()
    exe = build_dir / (exe_name + ".exe")
    log_dir = args.log_dir.resolve()
    log_dir.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="cards-", dir=log_dir) as cards:
        launch = [str(exe), "--game", str(build_dir / "game.toml"), "--memcard-dir", cards]
        for label, image, expected in (
            ("accepted", disc, 0),
            ("missing", Path(cards) / "missing-disc.cue", 1),
        ):
            with (log_dir / f"disc-{label}.log").open("w", encoding="utf-8") as log:
                check = subprocess.run(
                    launch + ["--disc", str(image), "--launcher-disc-check"],
                    cwd=build_dir, stdout=log, stderr=subprocess.STDOUT, timeout=30,
                )
            print(f"Disc {label} check exited {check.returncode}", flush=True)
            if check.returncode != expected:
                raise RuntimeError(f"Disc {label} check failed. See {log.name}.")

        boot_log = log_dir / "boot.log"
        with boot_log.open("w", encoding="utf-8") as log:
            game = subprocess.Popen(
                launch + ["--disc", str(disc), "--headless", "--debug-port", str(args.port)],
                cwd=build_dir, stdout=log, stderr=subprocess.STDOUT,
                env={**os.environ, "PSX_DEBUG_SERVER": "1"},
            )
            connected = False
            try:
                deadline = time.monotonic() + args.timeout
                while time.monotonic() < deadline:
                    if game.poll() is not None:
                        raise RuntimeError(f"Runtime exited {game.returncode}. See {boot_log}.")
                    try:
                        status = command(args.port, "turbo_loads")
                        connected = True
                        if status["game_started"]:
                            frame = command(args.port, "frame")
                            print(f"Reached game entry. Status {status}", flush=True)
                            print(frame, flush=True)
                            break
                    except (OSError, ValueError):
                        # A local debug connection can close before its reply arrives.
                        pass
                    time.sleep(0.5)
                else:
                    raise RuntimeError(f"Timed out waiting for game entry. See {boot_log}.")
            finally:
                if game.poll() is None and connected:
                    try:
                        command(args.port, "quit")
                    except (OSError, ValueError, RuntimeError):
                        # The runtime can close the socket before flushing the quit reply.
                        pass
                    try:
                        game.wait(timeout=10)
                    except subprocess.TimeoutExpired:
                        pass
                if game.poll() is None:
                    game.terminate()
                    game.wait(timeout=10)

        text = boot_log.read_text(encoding="utf-8", errors="replace")
        if not re.search(r"bios_backend=.*image=OpenBIOS", text, re.IGNORECASE):
            raise RuntimeError(f"OpenBIOS boot was not recorded. See {boot_log}.")
        if game.returncode != 0:
            raise RuntimeError(f"Runtime shut down with exit code {game.returncode}. See {boot_log}.")
    print(f"Smoke test passed. Logs at {log_dir}")


if __name__ == "__main__":
    main()
