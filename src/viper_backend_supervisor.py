#!/usr/bin/env python3
"""Record real exit causes for the marked ViPER PipeWire client.

The shell launcher owns flock fd 9; the supervisor and the child both keep it.
No audio callback, automatic restart or system PipeWire daemon is involved.
"""
from __future__ import annotations

from datetime import datetime
import os
import signal
import subprocess
import sys
import threading

from viper_log_retention import append_line, maybe_prune


def record(pid: int, message: str) -> None:
    stamp = datetime.now().astimezone().isoformat(timespec="seconds")
    line = f"[{stamp}] [backend pid={pid}] {message}"
    try:
        append_line("backend", line)
        maybe_prune()
    except OSError as error:
        # Log failures must not close the client's stdout pipe.
        print(f"ViPER: backend log write failed: {error}", file=sys.stderr)
    if sys.stdout.isatty():
        print(line, flush=True)


def drain_output(child: subprocess.Popen[bytes]) -> None:
    assert child.stdout is not None
    for raw in child.stdout:
        record(child.pid, raw.decode("utf-8", errors="replace").rstrip("\r\n"))
    record(child.pid, "output stream closed")


def describe_exit(returncode: int) -> str:
    if returncode < 0:
        number = -returncode
        try:
            name = signal.Signals(number).name
        except ValueError:
            name = "UNKNOWN"
        return f"backend exited: signal {name} ({number})"
    return f"backend exited: status {returncode}"


def main() -> int:
    args = sys.argv[1:]
    source_banner = False
    if args and args[0] == "--source-banner":
        source_banner = True
        args.pop(0)
    if len(args) < 2 or args[0] != "--fingerprint" or not args[1]:
        print("ViPER supervisor: missing backend fingerprint", file=sys.stderr)
        return 2
    fingerprint = args[1]
    del args[:2]
    if args and args[0] == "--":
        args.pop(0)
    if not args:
        print("ViPER supervisor: missing backend command", file=sys.stderr)
        return 2
    # Only the real child gets the marker. A supervisor's inherited marker
    # would allow a false positive if process matching is ever relaxed.
    child_env = os.environ.copy()
    child_env["VIPER_CLEAN_INSTANCE"] = "viperlinux-unified-v1"
    child_env["VIPER_BACKEND_FINGERPRINT"] = fingerprint
    try:
        # Pass the existing instance lock to the real client as well, so a
        # supervisor crash cannot allow a duplicate backend to launch.
        os.fstat(9)
        child = subprocess.Popen(args, stdout=subprocess.PIPE,
                                 stderr=subprocess.STDOUT, pass_fds=(9,),\n                                 env=child_env)
    except OSError as error:
        print(f"ViPER supervisor: backend startup failed: {error}", file=sys.stderr)
        return 1

    if source_banner:
        for message in (
            "Running ViPER for Linux smart filter (one foreground client, current default physical output).",
            "Saved preferences are read from ~/.config/ViPERforLinux/ViPERClean.conf.",
            "Settings can be changed in the Qt6 GUI without restarting the filter.",
            "Stop this foreground backend with your terminal interrupt shortcut.",
        ):
            record(child.pid, message)
    record(child.pid, f"backend supervision started; supervisor pid={os.getpid()}")

    def forward(signum: int, _frame: object) -> None:
        if child.poll() is None:
            try:
                child.send_signal(signum)
            except ProcessLookupError:
                pass

    for signum in (signal.SIGTERM, signal.SIGINT, signal.SIGHUP):
        signal.signal(signum, forward)
    reader = threading.Thread(target=drain_output, args=(child,), daemon=True)
    reader.start()
    status = child.wait()
    # Do not block shutdown indefinitely if a descendant holds stdout open.
    reader.join(timeout=2.0)
    if reader.is_alive():
        record(child.pid, "backend output stream still open after process exit")
    record(child.pid, describe_exit(status))
    return status if status >= 0 else 128 - status


if __name__ == "__main__":
    sys.exit(main())
