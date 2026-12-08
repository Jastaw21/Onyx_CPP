#!/usr/bin/env python3
"""
Tune one UCI option by playing a branch against itself with different values.

Usage:
    ./tune.py <option> <value> <value> [<value> ...] [flags]

Example:
    ./tune.py nmr 1 2 3 4 --branch master --games 100

How it works (successive elimination):
    1. Build the branch once. Every candidate is the same binary with a different
       value of <option>.
    2. Round 1 plays each value against its neighbour in the list (1v2, 2v3, ...,
       last v first), so every value is measured once and adjacent values, which
       are the hardest to separate, are compared directly.
    3. After each round all results so far are fitted to Elo ratings
       (Bradley-Terry). The leader is the highest rated value. Any value whose
       Elo is clearly below the leader's (upper confidence bound below 0 Elo
       difference) is eliminated and plays no more.
    4. Later rounds are a gauntlet: every surviving value plays a match against
       the current leader. Matches against clearly worse values are never played,
       which is where the saving over a full round robin comes from.
    5. It stops when one value is left, when no survivor can be more than
       --tie-elo better than the leader (the leader is good enough), or when
       --max-games is used up. Then it writes a final ranking.

The log gets only: build/startup errors, one line per finished match, the
elimination decisions, and the final ranking. Raw fastchess output for each
match is kept in the run's work folder in case you need it.

Only the Python 3 standard library is used.
"""

import argparse
import datetime
import math
import os
import re
import shutil
import subprocess
import sys

REPO_URL = "https://github.com/Jastaw21/Onyx_CPP.git"
FASTCHESS = "/home/chess/fastchess/fastchess"
BOOK = "/home/chess/books/test.epd"

ELO_PER_NAT = 400.0 / math.log(10)  # converts the natural-log rating scale to Elo


# --------------------------------------------------------------------------- logging

class Log:
    """Writes to the log file and echoes to the terminal. `progress` goes to the terminal only."""

    def __init__(self, path):
        self.path = path
        self.f = open(path, "a", buffering=1)

    def __call__(self, msg=""):
        stamp = datetime.datetime.now().strftime("%H:%M:%S")
        line = f"[{stamp}] {msg}" if msg else ""
        self.f.write(line + "\n")
        print(line, flush=True)

    @staticmethod
    def progress(msg):
        print(msg, flush=True)


# --------------------------------------------------------------------------- build / startup

def build_engine(branch, work_dir, log):
    src = os.path.join(work_dir, "src")
    build_log = os.path.join(work_dir, "build.log")
    steps = [
        ["git", "clone", "--depth=1", "--branch", branch, REPO_URL, src],
        ["cmake", "-S", src, "-B", os.path.join(src, "build"), "-DCMAKE_BUILD_TYPE=Release"],
        ["cmake", "--build", os.path.join(src, "build"), "-j"],
    ]
    with open(build_log, "w") as out:
        for cmd in steps:
            Log.progress("$ " + " ".join(cmd))
            r = subprocess.run(cmd, stdout=out, stderr=subprocess.STDOUT)
            if r.returncode != 0:
                log(f"ERROR: build step failed ({' '.join(cmd[:2])}), exit {r.returncode}. See {build_log}")
                log("Last lines of build output:")
                for line in tail(build_log, 15):
                    log("    " + line)
                return None

    commit = subprocess.run(["git", "-C", src, "log", "-1", "--oneline"],
                            capture_output=True, text=True).stdout.strip()
    engine = os.path.join(src, "build", "OnyxCPP")
    if not os.path.isfile(engine):
        log(f"ERROR: build finished but {engine} does not exist")
        return None

    # wrapper hides the engine's diagnostic stderr, keeps stdout for UCI
    wrapper = os.path.join(work_dir, "engine_wrapper")
    with open(wrapper, "w") as f:
        f.write(f'#!/usr/bin/env bash\nexec "{engine}" 2>/dev/null\n')
    os.chmod(wrapper, 0o755)
    return wrapper, commit


def check_engine(wrapper, option, values, log):
    """Start the engine, make sure it speaks UCI, has the option, and the values are in range."""
    try:
        r = subprocess.run([wrapper], input="uci\nisready\nquit\n", capture_output=True,
                           text=True, timeout=10)
    except subprocess.TimeoutExpired:
        log("ERROR: engine did not answer 'uci' / 'isready' within 10 s")
        return False
    except OSError as e:
        log(f"ERROR: could not start engine: {e}")
        return False

    out = r.stdout
    if "uciok" not in out or "readyok" not in out:
        log("ERROR: engine started but did not reply uciok/readyok. Output was:")
        for line in out.splitlines()[-15:]:
            log("    " + line)
        return False

    m = re.search(rf"^option name {re.escape(option)} type (\S+)(.*)$", out, re.MULTILINE)
    if not m:
        names = re.findall(r"^option name (\S+)", out, re.MULTILINE)
        log(f"ERROR: engine has no option '{option}'. It has: {', '.join(names) or 'none'}")
        return False

    if m.group(1) == "spin":
        lo = re.search(r"\bmin (-?\d+)", m.group(2))
        hi = re.search(r"\bmax (-?\d+)", m.group(2))
        bad = []
        for v in values:
            try:
                iv = int(v)
            except ValueError:
                bad.append(f"{v} (not an integer)")
                continue
            if (lo and iv < int(lo.group(1))) or (hi and iv > int(hi.group(1))):
                bad.append(v)
        if bad:
            log(f"ERROR: values out of range for '{option}'{m.group(2)}: {', '.join(bad)}")
            return False
    return True


# --------------------------------------------------------------------------- matches

class Results:
    """Accumulated score of every pair. Points are from the first index's point of view."""

    def __init__(self, n):
        self.n = n
        self.games = [[0] * n for _ in range(n)]
        self.points = [[0.0] * n for _ in range(n)]
        self.wld = [[[0, 0, 0] for _ in range(n)] for _ in range(n)]

    def add(self, i, j, w, l, d):
        g = w + l + d
        self.games[i][j] += g
        self.games[j][i] += g
        self.points[i][j] += w + 0.5 * d
        self.points[j][i] += l + 0.5 * d
        for a, b, x in ((i, j, (w, l, d)), (j, i, (l, w, d))):
            self.wld[a][b] = [p + q for p, q in zip(self.wld[a][b], x)]

    def total_games(self, i=None):
        if i is None:
            return sum(map(sum, self.games)) // 2
        return sum(self.games[i])


RESULT_RE = re.compile(r"Games:\s*(\d+),\s*Wins:\s*(\d+),\s*Losses:\s*(\d+),\s*Draws:\s*(\d+)")


def play_match(name_a, name_b, opts_a, opts_b, wrapper, args, raw_path):
    """Run one fastchess match. Returns (wins, losses, draws) for A, or an error string."""
    cmd = [
        args.fastchess,
        "-engine", f"cmd={wrapper}", f"name={name_a}", *opts_a,
        "-engine", f"cmd={wrapper}", f"name={name_b}", *opts_b,
        "-openings", f"file={args.book}", "format=epd", "order=random",
        "-each", f"tc={args.tc}",
        "-rounds", str(max(1, args.games // 2)), "-games", "2", "-repeat",
        "-concurrency", str(args.concurrency),
        "-recover",
        # fastchess prints a results block every N games; we turn those into progress lines
        "-ratinginterval", str(args.progress),
    ]
    with open(raw_path, "w") as out:
        try:
            # fastchess writes config.json into its cwd; keep it in the work folder
            proc = subprocess.Popen(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True,
                                    errors="replace", cwd=os.path.dirname(raw_path))
        except OSError as e:
            return f"could not start fastchess: {e}"
        for line in proc.stdout:
            out.write(line)
            m = RESULT_RE.search(line)
            if m:
                g, w, l, d = map(int, m.groups())
                if 0 < g < args.games:  # the final block is reported by the caller as the match result
                    stamp = datetime.datetime.now().strftime("%H:%M:%S")
                    score = (w + 0.5 * d) / g
                    Log.progress(f"[{stamp}]     {g}/{args.games} games: +{w} -{l} ={d}  "
                                 f"score {score * 100:.1f}%  ({elo_from_score(score):+.1f} Elo)")
        r = proc
        r.wait()

    with open(raw_path, errors="replace") as f:
        text = f.read()
    found = RESULT_RE.findall(text)  # fastchess prints interim results too; the last one is final
    if not found:
        return f"fastchess exit {r.returncode}, no result found"
    games, w, l, d = map(int, found[-1])
    if games == 0:
        return f"fastchess exit {r.returncode}, 0 games played"
    return w, l, d


def engine_problems(raw_path):
    """Count lines that suggest an engine crashed or misbehaved during the match."""
    pat = re.compile(r"disconnect|crash|illegal move|not responsive|terminat", re.IGNORECASE)
    with open(raw_path, errors="replace") as f:
        return sum(1 for line in f if pat.search(line))


# --------------------------------------------------------------------------- rating model

def fit_ratings(res):
    """
    Bradley-Terry fit (draws count as half a point) over all results.
    Returns ratings in Elo, mean 0, or None if the results don't connect everyone.
    A tiny prior (one virtual draw between each pair that has played) keeps a 100% or 0%
    score from running off to infinity.
    """
    n = res.n
    idx = list(range(n))
    games = [[res.games[i][j] + (1 if res.games[i][j] else 0) for j in range(n)] for i in range(n)]
    pts = [[res.points[i][j] + (0.5 if res.games[i][j] else 0) for j in range(n)] for i in range(n)]

    if not connected(games, idx):
        return None

    # MM algorithm (Hunter 2004) on strengths gamma = exp(r)
    gamma = {i: 1.0 for i in idx}
    for _ in range(10000):
        new = {}
        for i in idx:
            score = sum(pts[i][j] for j in idx if j != i)
            denom = sum(games[i][j] / (gamma[i] + gamma[j]) for j in idx if j != i and games[i][j])
            new[i] = score / denom if denom else gamma[i]
        # normalise so the geometric mean is 1
        g = math.exp(sum(math.log(v) for v in new.values()) / len(new))
        new = {i: v / g for i, v in new.items()}
        diff = max(abs(math.log(new[i]) - math.log(gamma[i])) for i in idx)
        gamma = new
        if diff < 1e-10:
            break
    return {i: math.log(gamma[i]) * ELO_PER_NAT for i in idx}, games


def connected(games, idx):
    seen, stack = {idx[0]}, [idx[0]]
    while stack:
        i = stack.pop()
        for j in idx:
            if j not in seen and games[i][j]:
                seen.add(j)
                stack.append(j)
    return len(seen) == len(idx)


def diff_errors(ratings, games, ref):
    """
    Standard error (Elo) of (rating[i] - rating[ref]) for every i, from the inverse of the
    Fisher information with `ref` held fixed. This uses all games, including indirect paths
    (A beat C, C drew B tells us something about A vs B).
    Treating each game as an independent W/D/L sample is a bit conservative: paired openings
    and draws both make the real variance smaller, so eliminations are on the safe side.
    """
    others = [i for i in ratings if i != ref]
    if not others:
        return {}
    pos = {i: k for k, i in enumerate(others)}
    m = len(others)
    info = [[0.0] * m for _ in range(m)]
    r = {i: ratings[i] / ELO_PER_NAT for i in ratings}
    keys = list(ratings)
    for a in keys:
        for b in keys:
            if a >= b or not games[a][b]:
                continue
            p = 1.0 / (1.0 + math.exp(r[b] - r[a]))
            w = games[a][b] * p * (1 - p)
            for x, y in ((a, b), (b, a)):
                if x in pos:
                    info[pos[x]][pos[x]] += w
                    if y in pos:
                        info[pos[x]][pos[y]] -= w
    inv = invert(info)
    return {i: math.sqrt(max(inv[pos[i]][pos[i]], 0.0)) * ELO_PER_NAT for i in others}


def invert(a):
    n = len(a)
    m = [row[:] + [1.0 if i == j else 0.0 for j in range(n)] for i, row in enumerate(a)]
    for c in range(n):
        p = max(range(c, n), key=lambda r: abs(m[r][c]))
        if abs(m[p][c]) < 1e-12:
            raise ValueError("singular information matrix")
        m[c], m[p] = m[p], m[c]
        piv = m[c][c]
        m[c] = [v / piv for v in m[c]]
        for r in range(n):
            if r != c and m[r][c]:
                f = m[r][c]
                m[r] = [v - f * w for v, w in zip(m[r], m[c])]
    return [row[n:] for row in m]


# --------------------------------------------------------------------------- main loop

def main():
    ap = argparse.ArgumentParser(description="Tune one UCI option by successive elimination.",
                                 formatter_class=argparse.ArgumentDefaultsHelpFormatter)
    ap.add_argument("option", help="UCI option name, e.g. nmr")
    ap.add_argument("values", nargs="+", help="values to try, e.g. 1 2 3 4")
    ap.add_argument("--branch", default="master", help="git branch to build")
    ap.add_argument("--games", type=int, default=100, help="games per match (even number)")
    ap.add_argument("--max-games", type=int, default=20000, help="stop after this many games in total")
    ap.add_argument("--min-games", type=int, default=200,
                    help="a value is never eliminated before it has played this many games")
    ap.add_argument("--z", type=float, default=2.5,
                    help="confidence, in standard errors (2.5 ~ 99.4%% one-sided; checked every round, so keep it high)")
    ap.add_argument("--tie-elo", type=float, default=5.0,
                    help="stop when no survivor can be more than this many Elo better than the leader")
    ap.add_argument("--tc", default="10+0.1", help="time control")
    ap.add_argument("--concurrency", type=int, default=4, help="games at once")
    ap.add_argument("--progress", type=int, default=40,
                    help="print a progress line every this many games within a match (40 is ~5 min at 10+0.1, concurrency 4)")
    ap.add_argument("--extra", default="",
                    help='other options for every engine, e.g. "deepLMR=8 kspen=10"')
    ap.add_argument("--fastchess", default=FASTCHESS)
    ap.add_argument("--book", default=BOOK)
    ap.add_argument("--keep", action="store_true", help="keep the work folder (build and raw output) after a clean finish")
    args = ap.parse_args()

    values = list(dict.fromkeys(args.values))  # drop duplicates, keep order
    if len(values) < 2:
        ap.error("give at least two different values")
    if args.games < 2 or args.games % 2:
        ap.error("--games must be an even number >= 2")
    if args.progress < 1:
        ap.error("--progress must be >= 1")

    base = os.path.dirname(os.path.abspath(__file__))
    stamp = datetime.datetime.now().strftime("%Y%m%d_%H%M%S")
    safe_branch = args.branch.replace("/", "_")
    os.makedirs(os.path.join(base, "logs"), exist_ok=True)
    work = os.path.join(base, "builds", f"tune_{safe_branch}_{args.option}_{stamp}")
    os.makedirs(work, exist_ok=True)
    log = Log(os.path.join(base, "logs", f"tune_{safe_branch}_{args.option}_{stamp}.log"))

    log(f"=== TUNE {args.option} on {args.branch}: values {', '.join(values)} ===")
    log(f"{args.games} games per match, tc {args.tc}, max {args.max_games} games, "
        f"z {args.z}, min {args.min_games} games before elimination, tie {args.tie_elo} Elo")

    extra = []
    for kv in args.extra.split():
        if "=" not in kv:
            log(f"ERROR: bad --extra entry '{kv}', expected name=value")
            return 2
        extra.append(f"option.{kv}")

    if not shutil.which(args.fastchess) and not os.path.isfile(args.fastchess):
        log(f"ERROR: fastchess not found at {args.fastchess}")
        return 1
    if not os.path.isfile(args.book):
        log(f"ERROR: opening book not found at {args.book}")
        return 1

    built = build_engine(args.branch, work, log)
    if not built:
        return 1
    wrapper, commit = built
    log(f"Built {args.branch} at {commit}")
    if not check_engine(wrapper, args.option, values, log):
        return 1

    names = [f"{args.option}={v}" for v in values]
    opts = [extra + [f"option.{args.option}={v}"] for v in values]
    n = len(values)
    res = Results(n)
    alive = list(range(n))
    match_no = 0

    def run(i, j):
        nonlocal match_no
        match_no += 1
        raw = os.path.join(work, f"match{match_no:03d}_{values[i]}_vs_{values[j]}.txt")
        Log.progress(f"  match {match_no}: {names[i]} vs {names[j]} ({args.games} games)...")
        out = play_match(names[i], names[j], opts[i], opts[j], wrapper, args, raw)
        if isinstance(out, str):
            log(f"ERROR: match {match_no} {names[i]} vs {names[j]} failed: {out}. Raw output: {raw}")
            for line in tail(raw, 10):
                log("    " + line)
            return False
        w, l, d = out
        res.add(i, j, w, l, d)
        g = w + l + d
        score = (w + 0.5 * d) / g
        note = ""
        problems = engine_problems(raw)
        if problems:
            note = f"  ({problems} crash/disconnect/illegal lines, see {raw})"
        log(f"Match {match_no}: {names[i]} vs {names[j]}: +{w} -{l} ={d}  "
            f"score {score * 100:.1f}%  ({elo_from_score(score):+.1f} Elo){note}")
        return True

    round_no = 1
    # round 1: a cycle through the list, so everything is connected and neighbours meet first
    pairs = [(k, k + 1) for k in range(n - 1)]
    if n > 2:
        pairs.append((n - 1, 0))
    reason = "budget used up"
    failures = 0

    while True:
        Log.progress(f"Round {round_no}: {len(pairs)} matches")
        for i, j in pairs:
            if res.total_games() >= args.max_games:
                break
            if not run(i, j):
                failures += 1
                if failures >= 3:
                    log("ERROR: 3 matches failed, giving up")
                    reason = "too many failed matches"
                    break

        if failures >= 3:
            break

        fit = fit_ratings(res)  # all games, so eliminated values still inform the survivors' ratings
        if fit is None:
            log("ERROR: results don't connect all values; can't rate them")
            reason = "rating failed"
            break
        ratings, games = fit
        leader = max(alive, key=lambda i: ratings[i])
        se = diff_errors(ratings, games, leader)

        # eliminate values clearly worse than the leader
        out = []
        for i in alive:
            if i == leader or res.total_games(i) < args.min_games:
                continue
            d = ratings[i] - ratings[leader]
            if d + args.z * se[i] < 0:
                out.append(i)
                log(f"Eliminated {names[i]}: {d:+.1f} +/- {args.z * se[i]:.1f} Elo vs leader {names[leader]}")
        alive = [i for i in alive if i not in out]

        if len(alive) == 1:
            reason = f"only {names[alive[0]]} left"
            break
        if all(res.total_games(i) >= args.min_games for i in alive) and all(
                ratings[i] - ratings[leader] + args.z * se[i] <= args.tie_elo
                for i in alive if i != leader):
            reason = f"no survivor can be more than {args.tie_elo} Elo better than {names[leader]}"
            break
        if res.total_games() >= args.max_games:
            break

        round_no += 1
        # gauntlet: every survivor plays the leader
        pairs = [(i, leader) for i in alive if i != leader]

    write_ranking(log, res, names, alive, args, reason)

    if not args.keep and failures == 0:
        shutil.rmtree(work, ignore_errors=True)
    else:
        log(f"Work folder kept: {work}")
    return 0 if failures < 3 else 1


def write_ranking(log, res, names, alive, args, reason):
    log("")
    log(f"=== FINAL RANKING ({reason}; {res.total_games()} games) ===")
    fit = fit_ratings(res)
    if fit is None:
        log("Not every value has been connected by games, so no overall ranking is possible.")
        return
    ratings, games = fit
    order = sorted(ratings, key=lambda i: -ratings[i])
    best = order[0]
    se = diff_errors(ratings, games, best)
    width = max(len(nm) for nm in names)
    log(f"{'#':>2}  {'value':<{width}}  {'Elo vs best':>16}  {'games':>6}  {'score':>6}  status")
    for rank, i in enumerate(order, 1):
        gi = res.total_games(i)
        score = sum(res.points[i]) / gi if gi else 0
        if i == best:
            diff = "0.0"
        else:
            diff = f"{ratings[i] - ratings[best]:+.1f} +/- {args.z * se[i]:.1f}"
        status = "survivor" if i in alive else "eliminated"
        log(f"{rank:>2}  {names[i]:<{width}}  {diff:>16}  {gi:>6}  {score * 100:5.1f}%  {status}")
    if len(alive) > 1:
        log(f"Not separated (pick the leader unless you have a reason not to): {', '.join(names[i] for i in alive)}. "
            f"More games on just these would separate them.")
    else:
        log(f"Best: {names[alive[0]]}")


def elo_from_score(s):
    s = min(max(s, 1e-6), 1 - 1e-6)
    return -400 * math.log10(1 / s - 1)


def tail(path, n):
    try:
        with open(path, errors="replace") as f:
            return [line.rstrip("\n") for line in f.readlines()[-n:]]
    except OSError:
        return []


if __name__ == "__main__":
    sys.exit(main())
