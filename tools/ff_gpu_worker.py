#!/usr/bin/env python3
"""
Local Metal GPU queue worker for field-forge.

Run this once in your normal macOS Terminal (outside sandbox) so sandboxed AI
agents can offload `./ff build` / `./ff inspect` jobs to your Apple Silicon GPU
via `.gpu_queue/` with ~0% idle CPU usage and strict allowlisted execution.

Usage:
    ./tools/ff_gpu_worker.py
"""

import json
import os
import signal
import subprocess
import sys
import time
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parent.parent
FF_BIN = REPO_ROOT / "ff"
QUEUE_DIR = REPO_ROOT / ".gpu_queue"
PENDING_DIR = QUEUE_DIR / "pending"
RUNNING_DIR = QUEUE_DIR / "running"
DONE_DIR = QUEUE_DIR / "done"
HEARTBEAT_FILE = QUEUE_DIR / "heartbeat.json"

ALLOWED_SUBCOMMANDS = {
    "build",
    "inspect",
    "preview",
    "pack",
    "validate",
    "info",
    "bench",
    "render",
    "scene",
}

_running = True


def _handle_stop(signum, _frame):
    global _running
    _running = False


def atomic_write_json(path: Path, data: dict) -> None:
    tmp = path.with_suffix(path.suffix + f".tmp.{os.getpid()}")
    with open(tmp, "w", encoding="utf-8") as f:
        json.dump(data, f, ensure_ascii=False, indent=2)
    os.replace(tmp, path)


def write_heartbeat(status: str = "idle", current_job: str = "") -> None:
    atomic_write_json(
        HEARTBEAT_FILE,
        {
            "pid": os.getpid(),
            "ts": time.time(),
            "status": status,
            "current_job": current_job,
            "repo_root": str(REPO_ROOT),
        },
    )


def process_job(job_path: Path) -> None:
    job_id = job_path.stem
    running_path = RUNNING_DIR / job_path.name
    try:
        os.replace(job_path, running_path)
    except FileNotFoundError:
        return

    t0 = time.time()
    result = {
        "job_id": job_id,
        "returncode": 1,
        "stdout": "",
        "stderr": "",
        "elapsed_sec": 0.0,
    }

    try:
        with open(running_path, "r", encoding="utf-8") as f:
            spec = json.load(f)

        args = spec.get("args", [])
        if not isinstance(args, list) or not args or not all(isinstance(a, str) for a in args):
            raise ValueError("Invalid job spec: 'args' must be a non-empty list of strings.")

        subcmd = args[0]
        if subcmd not in ALLOWED_SUBCOMMANDS:
            raise ValueError(f"Subcommand '{subcmd}' is not in allowlist: {sorted(ALLOWED_SUBCOMMANDS)}")

        if not FF_BIN.exists():
            raise FileNotFoundError(f"ff binary not found at {FF_BIN}")

        env = os.environ.copy()
        extra_env = spec.get("env", {})
        if isinstance(extra_env, dict):
            for k, v in extra_env.items():
                if isinstance(k, str) and isinstance(v, str) and k.startswith("FF_"):
                    env[k] = v

        cmd = [str(FF_BIN), *args]
        print(f"[GPU Worker] >>> {job_id}: ./ff {' '.join(args)}", flush=True)
        write_heartbeat(status="busy", current_job=job_id)

        proc = subprocess.run(
            cmd,
            cwd=str(REPO_ROOT),
            env=env,
            capture_output=True,
            text=True,
        )
        elapsed = time.time() - t0
        result.update(
            {
                "returncode": proc.returncode,
                "stdout": proc.stdout,
                "stderr": proc.stderr,
                "elapsed_sec": round(elapsed, 3),
            }
        )
        print(
            f"[GPU Worker] <<< {job_id}: rc={proc.returncode} in {elapsed:.2f}s",
            flush=True,
        )
    except Exception as exc:
        elapsed = time.time() - t0
        result["stderr"] = f"[ff_gpu_worker] {exc}\n"
        result["elapsed_sec"] = round(elapsed, 3)
        print(f"[GPU Worker] !!! {job_id}: {exc}", file=sys.stderr, flush=True)
    finally:
        atomic_write_json(DONE_DIR / f"{job_id}.json", result)
        try:
            running_path.unlink(missing_ok=True)
        except OSError:
            pass
        write_heartbeat(status="idle")


def main() -> int:
    signal.signal(signal.SIGINT, _handle_stop)
    signal.signal(signal.SIGTERM, _handle_stop)

    for d in (PENDING_DIR, RUNNING_DIR, DONE_DIR):
        d.mkdir(parents=True, exist_ok=True)

    print(f"[GPU Worker] Listening on {QUEUE_DIR} (pid={os.getpid()})", flush=True)
    print(f"[GPU Worker] Binary: {FF_BIN}", flush=True)
    print("[GPU Worker] Press Ctrl+C to stop.", flush=True)

    last_hb = 0.0
    try:
        while _running:
            now = time.time()
            if now - last_hb >= 1.5:
                write_heartbeat(status="idle")
                last_hb = now

            pending = sorted(
                p for p in PENDING_DIR.iterdir()
                if p.is_file() and p.suffix == ".json"
            )
            if pending:
                for job_path in pending:
                    if not _running:
                        break
                    process_job(job_path)
                    last_hb = time.time()
            else:
                time.sleep(0.25)
    finally:
        try:
            HEARTBEAT_FILE.unlink(missing_ok=True)
        except OSError:
            pass
        print("\n[GPU Worker] Stopped cleanly.", flush=True)
    return 0


if __name__ == "__main__":
    sys.exit(main())
