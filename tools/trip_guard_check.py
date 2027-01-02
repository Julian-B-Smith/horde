#!/usr/bin/env python3
"""trip_guard_check -- the output's trip guard mutes a runaway, says so, and touches nothing else (ADR-439).

WIRED: ./verify fast

Builds tools/engine-preview/trip_guard_test.cpp, host-free, and runs it. Then builds it against broken copies of
trip_guard.h, each of which must read red, so a green here means the test can see each of those faults. Its plug-in half
(the reset, the window's words, the log, save and reload) is tools/short_check.py's, which needs a built plug-in.
"""
import pathlib
import re
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor

HERE = pathlib.Path(__file__).resolve().parent / "engine-preview"
# (name, text in the header, what replaces it)
PLANTS = [
    ("it never trips", "if (++over_ > kFew || a > danger_) trip(", "if (++over_ > 1 << 30) trip("),
    ("one sample over trips it", "kFew = 4;", "kFew = 0;"),
    ("a lone huge spike passes", "|| a > danger_", ""),
    ("a train of short spikes passes", "over_ -= int(std::min(std::uint64_t(over_), (clock_ - last_over_) / forget_over_));", "if (clock_ - last_over_ > forget_over_) over_ = 0;"),
    ("it lets go by itself", "if (left_ > 0) --left_;", "if (left_ > 0) --left_; else clear();"),
    ("it cuts instead of fading", "left_ = fade_;\n", "left_ = 0;\n"),
    ("it limits what is legal", "if (!tripped_) continue;", "if (!tripped_) { l[i] = std::clamp(l[i], -1.0f, 1.0f); continue; }"),
    ("it forgets at every block", "    Result out;\n", "    Result out;\n    over_ = bad_ = 0;\n"),
    ("a runaway outruns the fade", "std::clamp(r[i], -level_, level_) * g", "r[i] * g"),
    ("every guard has the output's limit", "level_(level), danger_(danger)", "level_(kLevel), danger_(kDanger)"),
    ("NaNs never trip", "if (++bad_ > kFew) trip(", "if (++bad_ > 1 << 30) trip("),
    ("a NaN gets out", "if (!std::isfinite(r[i])) r[i] = 0, ++out.bad", "if (!std::isfinite(r[i])) ++out.bad"),
]


def run(header, work):
    work.mkdir()
    (work / "trip_guard.h").write_text(header, encoding="utf-8")
    (work / "test.cpp").write_bytes((HERE / "trip_guard_test.cpp").read_bytes())
    built = subprocess.run(["c++", "-std=c++20", "-O1", "-o", str(work / "test"), str(work / "test.cpp")], capture_output=True, text=True)
    if built.returncode:
        return None, built.stderr
    ran = subprocess.run([str(work / "test")], capture_output=True, text=True)
    return ran.returncode, ran.stdout


def main():
    header = (HERE / "trip_guard.h").read_text(encoding="utf-8")
    jobs = [("the guard", header)]
    for name, old, new in PLANTS:
        if header.count(old) != 1:
            print(f"trip_guard_check: FAIL: the plant '{name}' no longer matches trip_guard.h; update it")
            return 1
        jobs.append((name, header.replace(old, new)))
    with tempfile.TemporaryDirectory() as tmp, ThreadPoolExecutor(4) as pool:
        results = list(pool.map(lambda j: run(j[1][1], pathlib.Path(tmp) / str(j[0])), enumerate(jobs)))
    code, text = results[0]
    if code != 0:
        print(text)
        print("trip_guard_check: FAIL")
        return 1
    ok = True
    for (name, _), (code, text) in zip(jobs[1:], results[1:]):
        if code != 1:
            print(f"trip_guard_check: FAIL: planted '{name}' " + ("read green" if code == 0 else "didn't build or run: " + text[-400:]))
            ok = False
    print(f"trip_guard_check: {'ok' if ok else 'FAIL'}: {len(re.findall('^ok', results[0][1], re.M))} checks green, {len(PLANTS)} planted faults red")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
