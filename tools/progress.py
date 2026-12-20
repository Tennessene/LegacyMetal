#!/usr/bin/env python3
"""Progress calculations, README rendering, test recording and localhost UI."""
import argparse
import copy
import datetime
import fcntl
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

ROOT = Path(__file__).resolve().parents[1]
DATA = ROOT / "progress.json"
README = ROOT / "README.md"
BEGIN, END = "<!-- progress:start -->", "<!-- progress:end -->"
PROBES = ("control", "metal32", "metal64", "ddraw-i386", "ddraw-x86_64", "async")


def report(data):
    result = copy.deepcopy(data)
    stages = result["milestones"]
    if [m["id"] for m in stages] != list(range(8)) or sum(m["weight"] for m in stages) != 100:
        raise ValueError("Expected stages 0–7 with weights totaling 100")
    for name, check in result["tests"].items():
        if check["status"] not in ("pass", "fail", "untested"):
            raise ValueError(name)
    score = 0
    withheld = {}
    for m in stages:
        names = set()
        done = total = 0
        for task in m["tasks"]:
            name, state = task["name"], task["state"]
            if not name or name in names or state not in ("pending","done","partial","untested","optional"):
                raise ValueError(f"Invalid or duplicate task {name}")
            names.add(name)
            if state == "optional":
                continue
            total += 1
            if state != "done":
                continue
            path = ROOT / task["evidence"]
            if not path.is_file() or ROOT not in path.resolve().parents:
                raise ValueError(f"Missing evidence for {name}")
            if "check" in task:
                status = result["tests"][task["check"]]["status"]
                if status != "pass":
                    check = task["check"]
                    withheld[check] = withheld.get(check, 0) + 1
                    task["needs_check"] = True
                    task["state"] = "failed" if status == "fail" else "untested"
                    continue
            done += 1
        if not total or m["weight"] <= 0:
            raise ValueError(m["name"])
        m.update(done=done, total=total, percent=f"{100*done/total:.1f}")
        score += m["weight"] * done / total
    result.update(withheld=withheld, overall=f"{score:.2f}", done=sum(m["done"] for m in stages),
                  total=sum(m["total"] for m in stages))
    return result


def render(info, text):
    if text.count(BEGIN) != 1 or text.count(END) != 1 or text.index(BEGIN) > text.index(END):
        raise ValueError("README progress markers missing or ambiguous")
    lines = [BEGIN, "## Implementation progress", "",
             f'**{info["overall"]}% weighted** · {info["done"]} of {info["total"]} required subtasks complete', "",
             "| Milestone | Weight | Completed | Progress |", "| --- | ---: | ---: | ---: |"]
    for m in info["milestones"]:
        lines.append('| {id}. {name} | {weight}% | {done}/{total} | {percent}% |'.format(**m))
    lines.extend(["", "Each milestone counts completed required tasks equally. Overall progress uses estimated complexity weights. Partial work gets no credit. Optional experiments are listed separately.", "",
                  "**Last recorded tests**", ""])
    for status, label in (("pass","Passed"),("fail","Failed"),("untested","Untested")):
        checks = [key for key, value in info["tests"].items() if value["status"] == status]
        if checks:
            lines.append(f'- {label} · ' + ", ".join(checks))
    if info["withheld"]:
        count = sum(info["withheld"].values())
        tasks = "task is" if count == 1 else "tasks are"
        checks = ", ".join(f"{name} ({n})" for name, n in info["withheld"].items())
        lines.extend(["", f"{count} previously verified {tasks} excluded pending passing checks for {checks}."])
    lines.extend(["", info["session"], "", "Run `make dashboard` for the live [local dashboard](http://127.0.0.1:8765/). See [task data](progress.json) and [test evidence](docs/compatibility.md).", END])
    return text.split(BEGIN)[0] + "\n".join(lines) + text.split(END)[1]


def replace(path, text):
    if path.read_text() == text:
        return
    with tempfile.NamedTemporaryFile("w", dir=path.parent, delete=False) as tmp:
        tmp.write(text)
    os.chmod(tmp.name, 0o644)
    os.replace(tmp.name, path)


def update(changes=None, check=False):
    # Lock the directory, since atomic replacement changes the JSON inode.
    fd = os.open(ROOT, os.O_RDONLY)
    try:
        fcntl.flock(fd, fcntl.LOCK_EX)
        data = json.loads(DATA.read_text())
        if changes:
            data["tests"].update(changes)
        info = report(data)
        old = README.read_text()
        new = render(info, old)
        if check and old != new:
            raise SystemExit("README out of date. Run make progress")
        if changes:
            replace(DATA, json.dumps(data, indent=2, ensure_ascii=False)+"\n")
        if not check:
            replace(README, new)
        return info
    finally:
        os.close(fd)


def record(name, command):
    # Record actual process exit codes. Passing tests cannot promote pending tasks.
    # Recursive Make recipes are invoked even in dry-run, query and touch modes.
    flags = os.environ.get("MAKEFLAGS", "").partition(" ")[0]
    if not flags.startswith("--") and "=" not in flags and any(c in flags for c in "nqt"):
        return subprocess.run(command, cwd=ROOT, close_fds=False).returncode
    with tempfile.NamedTemporaryFile() as results:
        env = dict(os.environ, LM_RESULTS=results.name)
        code = subprocess.run(command, cwd=ROOT, env=env, close_fds=False).returncode
        stamp = datetime.datetime.now(datetime.timezone.utc).isoformat(timespec="seconds")
        changes = {}
        if name == "crossover":
            states = dict.fromkeys(PROBES, "untested")
            for line in results.read().decode().splitlines():
                probe, state = line.split()
                if probe in states and state in ("pass", "fail"):
                    states[probe] = state
            if not all(state == "pass" for state in states.values()):
                code = code or 1
            changes.update({key: dict(status=value, recorded=stamp) for key,value in states.items()})
        changes[name] = dict(status="fail" if code else "pass", recorded=stamp)
    update(changes)
    return code


class Dashboard(BaseHTTPRequestHandler):
    def do_GET(self):
        if self.path == "/":
            body = (ROOT/"tools/dashboard.html").read_bytes()
            mime = "text/html"
        elif self.path == "/progress.json":
            try:
                body = json.dumps(report(json.loads(DATA.read_text()))).encode()
            except (ValueError, KeyError, TypeError, OSError):
                return self.send_error(503, "Invalid progress data")
            mime = "application/json"
        else:
            return self.send_error(404)
        self.send_response(200)
        self.send_header("Content-Type", mime+"; charset=utf-8")
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Cache-Control", "no-store")
        self.end_headers()
        self.wfile.write(body)

    def log_message(self, *args):
        pass


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("action", nargs="?", choices=["sync","check","serve","record"], default="sync")
    parser.add_argument("args", nargs=argparse.REMAINDER)
    options = parser.parse_args()
    if options.action == "serve":
        server = ThreadingHTTPServer(("127.0.0.1",8765),Dashboard)
        print("LegacyMetal · http://127.0.0.1:8765/", flush=True)
        try:
            server.serve_forever()
        except KeyboardInterrupt:
            server.server_close()
    elif options.action == "record":
        sys.exit(record(options.args[0], options.args[1:]))
    else:
        update(check=options.action=="check")
