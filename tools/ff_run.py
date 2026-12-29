#!/usr/bin/env python3
"""
Transparent wrapper for `./ff` that automatically routes jobs to the local
non-sandboxed Metal GPU worker (`tools/ff_gpu_worker.py`) when online, and
gracefully falls back to local `./ff` execution when offline.

Usage (identical to ./ff):
    ./tools/ff_run.py build blueprints/hd_showcase/verdant_stag_god.ff.json --out dist_out --pixel-size 120 --style hd2d
"""

import json
import os
import subprocess
import sys
import time
import uuid
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parent.parent
FF_BIN = REPO_ROOT / ("ff.exe" if os.name == "nt" else "ff")
QUEUE_DIR = REPO_ROOT / ".gpu_queue"
PENDING_DIR = QUEUE_DIR / "pending"
DONE_DIR = QUEUE_DIR / "done"
HEARTBEAT_FILE = QUEUE_DIR / "heartbeat.json"

HEARTBEAT_STALE_SEC = 8.0
JOB_TIMEOUT_SEC = 600.0


def worker_is_online() -> bool:
    if not HEARTBEAT_FILE.exists():
        return False
    try:
        with open(HEARTBEAT_FILE, "r", encoding="utf-8") as f:
            hb = json.load(f)
        ts = float(hb.get("ts", 0.0))
        return (time.time() - ts) <= HEARTBEAT_STALE_SEC
    except Exception:
        return False


def submit_to_gpu_worker(args: list[str]) -> int:
    PENDING_DIR.mkdir(parents=True, exist_ok=True)
    DONE_DIR.mkdir(parents=True, exist_ok=True)

    job_id = f"job_{int(time.time() * 1000)}_{uuid.uuid4().hex[:6]}"
    ff_env = {k: v for k, v in os.environ.items() if k.startswith("FF_")}
    payload = {"job_id": job_id, "args": args, "env": ff_env}

    tmp_path = PENDING_DIR / f"{job_id}.tmp"
    job_path = PENDING_DIR / f"{job_id}.json"
    done_path = DONE_DIR / f"{job_id}.json"

    with open(tmp_path, "w", encoding="utf-8") as f:
        json.dump(payload, f, ensure_ascii=False)
    os.replace(tmp_path, job_path)

    t0 = time.time()
    while time.time() - t0 < JOB_TIMEOUT_SEC:
        if done_path.exists():
            try:
                with open(done_path, "r", encoding="utf-8") as f:
                    res = json.load(f)
            except json.JSONDecodeError:
                time.sleep(0.05)
                continue
            try:
                done_path.unlink(missing_ok=True)
            except OSError:
                pass
            if res.get("stdout"):
                sys.stdout.write(res["stdout"])
                sys.stdout.flush()
            if res.get("stderr"):
                sys.stderr.write(res["stderr"])
                sys.stderr.flush()
            return int(res.get("returncode", 1))
        time.sleep(0.15)

    sys.stderr.write(f"[ff_run] Timed out waiting for GPU worker job {job_id}\n")
    try:
        job_path.unlink(missing_ok=True)
    except OSError:
        pass
    return 124


def main() -> int:
    args = sys.argv[1:]
    if not args:
        sys.stderr.write("Usage: ./tools/ff_run.py <ff subcommand and args>\n")
        return 2

    if os.environ.get("FF_FORCE_LOCAL") != "1" and worker_is_online():
        return submit_to_gpu_worker(args)

    sys.stderr.write("[ff_run] GPU worker offline -> falling back to local ./ff\n")
    proc = subprocess.run([str(FF_BIN), *args], cwd=str(REPO_ROOT))
    return proc.returncode


if __name__ == "__main__":
    sys.exit(main())
