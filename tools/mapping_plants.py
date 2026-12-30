#!/usr/bin/env python3
"""mapping_plants -- every check in mapping_check can fail (tools/mapping/mapping.h, ADR-425 R1).

WIRED: ./verify full

Builds the mapping core again and again, each time with one line broken, and runs the group of mapping_check that should
see it. A plant that reads green fails here, and so does a check that no plant turns red. The group is run against the
good core first. `mapping_plants.py --list` names the checks each plant turned red.
"""
import pathlib
import re
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor

TOOLS = pathlib.Path(__file__).resolve().parent
CORE = TOOLS / "mapping" / "mapping.cpp"
FLAGS = ["-std=c++20", "-O1", "-I", str(TOOLS)]
# (group, the fault, text in mapping.cpp, what replaces it); two texts where either line alone would hide the other's loss
PLANTS = [
    ("table", "the morph position is let in", 'if (!std::strncmp(t.key, "morph.", 6)) return Refusal::MorphPosition;', ""),
    ("table", "only morph.x is refused", '"morph.", 6)', '"morph.x", 7)'),
    ("table", "a second route on a pair is taken", "if (!gained) return Refusal::Exists;", ""),
    ("table", "another corner is a new route", "r_[i].source == source && r_[i].target.kind == t.kind", "r_[i].source == source && !corners && r_[i].target.kind == t.kind"),
    ("table", "an LFO starts one-sided", "source_row(source).bipolar ? Polarity::Bipolar : Polarity::Unipolar", "Polarity::Unipolar"),
    ("table", "a stepped row is a target", "|| !row(int(t.id)).target)", ")"),
    ("table", "a depth wire onto a depth wire", "if (onto->target.kind == Kind::Depth) return Refusal::NestedDepth;", ""),
    ("table", "any source number", "if (source < 0 || source >= kSources) return Refusal::BadSource;", "source = std::clamp(source, 0, int(kSources) - 1);"),
    ("table", "two Controls", "return Refusal::SecondControl;", "return Refusal::None;"),
    ("table", "a NaN depth", "if (!std::isfinite(in.depth) || !std::isfinite(in.lo) || !std::isfinite(in.hi)) return Refusal::BadValue;", ""),
    ("table", "orphaned depth wires", "&& !(r_[i].target.kind == Kind::Depth && r_[i].target.id == uid)", ""),
    ("table", "63 routes", "if (n_ == kRoutes) return", "if (n_ == kRoutes - 1) return"),
    ("sources", "velocity squared", "{n.velocity, (std", "{n.velocity * n.velocity, (std"),
    ("sources", "key over ten octaves", "(n.key - 60) / 48.0, -1.0, 1.0)", "(n.key - 60) / 60.0, -1.0, 1.0)"),
    ("sources", "key unclamped", "std::clamp((n.key - 60) / 48.0, -1.0, 1.0)", "((n.key - 60) / 48.0)"),
    ("sources", "MPE goes to every note", "if (!n.live || (id >= 0 && n.id != id) ||", "if (!n.live ||"),
    ("sources", "slide and pressure swapped", "e == Expression::Pressure ? n.pressure : n.slide", "e == Expression::Pressure ? n.slide : n.pressure"),
    ("sources", "MPE bend over 24 semitones", "n.tuning / (2 * mpe_range_)", "n.tuning / mpe_range_"),
    ("sources", "channel pressure lost", "channel_pressure_[channel] = std::clamp(v, 0.0, 1.0)", "channel_pressure_[channel] = 0"),
    ("sources", "one pole, not two", "e2 = p * (e2 + h * e1);", "e2 = p * e2;"),
    ("sources", "the bend is one-sided", "(std::clamp(v, -1.0, 1.0) + 1) / 2", "std::clamp(v, 0.0, 1.0)"),
    ("sources", "macros off by one", "in_[2 + i].to(", "in_[2 + (i + 1) % kMacros].to("),
    ("sources", "half the wheel", "in_[0].to(std::clamp(v, 0.0, 1.0))", "in_[0].to(std::clamp(v, 0.0, 1.0) / 2)"),
    ("sources", "lift lost", "n.lift = std::isfinite(velocity) ? std::clamp(velocity, 0.0, 1.0) : 0;", ""),
    ("sources", "envelopes a tick old", "std::copy(v.env, v.env + 4, b->s + kEnv1);", "for (int e = 0; e < 4; ++e) std::swap(b->s[kEnv1 + e], const_cast<double&>(v.env[(e + 1) % 4]));"),
    ("sources", "the random ignores its seed", "fnv_word(random_seed_, fnv_word(std::uint32_t(b.n)", "fnv_word(1, fnv_word(std::uint32_t(b.n)"),
    ("laws", "inverse isn't", "return p == Polarity::Inverse ? -curved(c, s) : curved(c, s);", "return curved(c, s);"),
    ("laws", "bipolar curves the wrong half", "return y < 0 ? -curved(c, -y) : curved(c, y);", "return 2 * curved(c, s) - 1;"),
    ("laws", "Control adds to the knob", "add = sum, keep = 1 - std::min(1.0, control);", "add = sum, keep = 1;"),
    ("laws", "the last route wins", "else sum += t.a * shaped(", "else sum = t.a * shaped("),
    ("laws", "a depth wire multiplies", "depth += w.depth * shaped(", "depth *= w.depth * shaped("),
    ("laws", "a depth goes below 0", "std::clamp(depth, 0.0, 1.0) * shaped(", "depth * shaped("),
    ("lfo", "the shape's bend ignored", "l.c[j] = 4 * u, id[j] = p.id;", "l.c[j] = 0, id[j] = p.id;"),
    ("lfo", "every rate 0.1 % fast", "v.at[kMHz] / rate_;", "v.at[kMHz] * 1.001 / rate_;"),
    ("lfo", "start phase in radians", "l.rest.at[kMPhase] /= 360;", "l.rest.at[kMPhase] /= 6.2831853;"),
    ("lfo", "a free note starts at the start phase", "const double p = l.struck ? v.at[kMPhase]", "const double p = !on_song(l) ? v.at[kMPhase]"),
    ("lfo", "a shared LFO isn't struck", "r.p = r.p0 = phase, r.n0 = r.at = at;", "r.p0 = r.p, r.n0 = r.at = at;"),
    ("lfo", "the shape never holds its last point", "if (i + 1 == l.n || x <= l.t[i]) return l.y[i];", "if (x <= l.t[i]) return l.y[i];\n  if (i + 1 == l.n) return l.y[i] * (1 - x) / (1 - l.t[i]);"),
    ("lfo", "of two points at one time the first wins", "while (i + 1 < l.n && l.t[i + 1] <= x) ++i;", "while (i + 1 < l.n && l.t[i + 1] <= x && !(i + 2 == l.n - 1 && l.t[i + 1] == l.t[i])) ++i;"),
    ("lfo", "the draws start at the second", "const std::uint32_t a = h + (k + 1) * 0x6D2B79F5u;", "const std::uint32_t a = h + (k + 2) * 0x6D2B79F5u;"),
    ("lfo", "every note draws the same", "if (l.strike != 2) h = fnv_word(std::uint32_t(b.n), h);", ""),
    ("lfo", "Rewind doesn't", 'l.strike == 2 ? "/global"', 'l.strike == 3 ? "/global"'),
    ("lfo", "linear is a step", "if (l.smooth < 2) return w;", "if (l.smooth == 0) w.b = 0;\n  if (l.smooth < 2) return w;"),
    ("lfo", "cosine is linear", "(1 - std::cos(kTau / 2 * x)) / 2;", "x;"),
    ("lfo", "cubic forgets the draw before", "const double ym = y(std::uint32_t(-1)), y2 = y(2);", "const double ym = w.a, y2 = y(2);"),
    ("lfo", "travel starts at the tick", "r.tau = 0, cur = m;", "r.tau = 0, cur = to;"),
    ("lfo", "Rate at half speed", "most = 2 * v.at[kMRate] * dt", "most = v.at[kMRate] * dt"),
    ("lfo", "an undamped spring", " - drag * speed;", ";"),
    ("lfo", "the travels chase the cycle's start", "step(c.at(x + r.inc * i));", "step(c.at(x));"),
    ("lfo", "the cosine they chase stands still", "im = im * cs + re * sn, re = t;", "(void)t;"),
    ("lfo", "envelope mode loops", "if (l.env && k > r.last) k = r.last, x = 1;", ""),
    ("lfo", "envelope mode has no release", "b->run[n].released = true;", ""),
    ("lfo", "a note inside a tick is never let go", "held_ = std::max(held_, 1);", ""),
    ("lfo", "a drawn step isn't glided", "jumped = stepped(l, x, least) - stepped(l, x0, least);", ""),
    ("lfo", "sample and hold isn't glided", "if (l.kind == 1) jumped = y - r.y;", ""),
    ("lfo", "a strike isn't glided", "lead.jump(before - level(run_[n]));", ""),
    ("lfo", "a steep rise is taken for a step", "l.env ? 0 : r.inc * ci_", "8 * r.inc * ci_"),
    ("lfo", "every short segment is a step", "(time < 1e-9 ? 0 : 0.24)", "0"),
    ("lfo", "the wrap isn't glided", "if (k != k0) jumped += double(k - k0) * (l.turn + stepped(l, 1, least));", ""),
    ("lfo", "a rise inside a tick isn't glided", "l.env ? 0 : r.inc * ci_", "0.0"),
    ("lfo", "a wave left behind plays what it missed", "if (l.per_note) begin_note(n, b, at);", "if (l.per_note && changed) begin_note(n, b, at);"),
    ("lfo", "after silence it still glides", "if (sounding_ == 0) lead = {};", ""),
    ("lfo", "all LFOs share a stream", 'lfo_purpose(n, "/global")', 'lfo_purpose(0, "/global")'),
    ("tempo", "a locate isn't glided", "if (lfo_[n].used && on_song(lfo_[n])) relevel(n, at);", "void();"),
    ("tempo", "a jump is missed", "const bool moved = t.playing && std::abs(t.quarters - song(at)) > 1e-6;", "const bool moved = false;"),
    ("tempo", "a tempo change moves the past", "song_ = moved ? t.quarters : song(at);\n  song_at_ = at;", "if (moved) song_ = t.quarters, song_at_ = at;"),
    ("tempo", "the bar is always 4/4", "return bars ? len[i] * 4 * t.num / t.den : len[i];", "return bars ? len[i] * 4 : len[i];"),
    ("tempo", "every division a tenth long", "return bars ? len[i] * 4 * t.num / t.den : len[i];", "return 1.1 * (bars ? len[i] * 4 * t.num / t.den : len[i]);"),
    ("tempo", "a struck LFO follows the song", "if (!on_song(l) && (inc != r.inc || r.on_song)) r.p0 = r.p, r.n0 = r.at;", "if (l.sync && l.struck) r.p0 = r.p, r.n0 = r.at, r.p0 += 0.001;"),
    ("tempo", "a new tempo starts the struck cycle over", "if (!on_song(l) && (inc != r.inc || r.on_song)) r.p0 = r.p, r.n0 = r.at;", ""),
    ("tempo", "draws follow the notes, not the song", "(on_song(l) && !l.per_note ? 0 : r.base) + std::uint32_t(k)", "std::uint32_t(k * 7 + std::int64_t(r.at >> 13))"),
    ("tempo", "a free LFO follows the tempo", "l.sync ? quarters_ / l.length : v.at[kMHz] / rate_;", "l.sync ? quarters_ / l.length : v.at[kMHz] * quarters_ * 0.5;"),
    ("start", "a note waits for its tick", "start_values(b);\n  return out_;", "return out_;"),
    ("start", "a start phase is read before what moves it", "const int k = l.slot[kMPhase];\n  if (k < 0)", "const int k = -1;\n  if (k < 0)"),
    ("start", "an LFO that starts later can't set another's start", "pass < (moved ? kLfos : 1)", "pass < 1"),
    ("start", "MPE after the note-on is late for the start phase", "start_lfos(b, at, b.n == starts_, true);", "void();"),
    ("start", "a shared wave is struck at its own phase", "strike_shared(n, start_phase(l, b.s), at, again || pass > 0);", "strike_shared(n, l.rest.at[kMPhase], at, again || pass > 0);"),
    ("start", "legato steps", "else if (to[i] != b.in[i].target) b.in[i].to(to[i]);", "else b.in[i].set(to[i]);"),
    ("start", "an envelope's route follows a legato note's velocity", "b->s[kStruck] = v.velocity;", "b->s[kStruck] = b->s[kVelocity];"),
    ("start", "legato restarts the voice's LFO", "if (b->id != v.note_id) b->id = v.note_id, b->note = known();", "if (b->id != v.note_id) { b->id = v.note_id, b->note = known(); for (Run& q : b->run) strike(lfo_[0], q, 0, at, false); }"),
    ("blocks", "every report of the song moves it", "> 1e-6;", "> 0;"),
    ("morph", "the morph's draws are another stream's", "gumbel(fnv_word(m.seed, fnv(key, fnv(\"morph/key/\"))), g);", "gumbel(fnv_word(m.seed, fnv(key, fnv(\"morph/\"))), g);"),
    ("morph", "corner A's depth everywhere", "else term_[at].a += k * in.depth;", "else term_[at].a += k * r.corner[0].depth;"),
    ("morph", "Quantum blends", "} else if (structural || morph_.law == MorphLaw::Quantum) {", "} else if (structural) {"),
    ("morph", "off corners count", "unsigned in = m.group >= 0 ? on_[m.group] & 15 : 15;", "unsigned in = 15;"),
    ("morph", "osc 3 has no switch", '{"osc3.", "mix.osc3"}', '{"osc3?", "mix.osc3?"}'),
    ("morph", "effects start on the noise's switch", "host_id, key, kSlot1 + slot)", "host_id, key, kNoise + slot)"),
    ("morph", "the pad jumps", "const double a = morph_.glide > 0 ? -std::expm1(-double(ci_) / (rate_ * morph_.glide)) : 1;", "const double a = 1;"),
    ("morph", "morph off plays corner A", "m.t[c] = c == morph_.audible;", "m.t[c] = c == 0;"),
    ("morph", "an LFO's rows are corner A's", "l.base[i] += l.mix[p].k[c] * l.v[p][c];", "l.base[i] += l.mix[p].k[c] * l.v[p][0];"),
    ("settings", "a rate is moved in Hz", "out.at[i] = from_v(kLfoRow[kMovedParam[i]], std::clamp(keep * l.base[i] + add, 0.0, 1.0));", "out.at[i] = l.rest.at[i] * (1 + add);"),
    ("settings", "every voice's LFO takes the newest's setting", "slot_[k].per_voice ? (b ? b->add[k] : 0)", "slot_[k].per_voice ? (b ? bodies_[1].add[k] : 0)"),
    ("settings", "a loop runs away", "std::clamp(keep * l.base[i] + add, 0.0, 1.0));", "keep * l.base[i] + 40 * add); l.shape.n && (const_cast<Lfo&>(l).y[1] += std::abs(add));"),
    ("settings", "an LFO runs for nothing", "|| (t.kind == Kind::Lfo && !used[t.id / kLfoParams])) continue;\n      use(", ") continue;\n      use("),
    ("shared", "effects hear the oldest note", "if (b->held && (!newest || b->n > newest->n)) newest = b;", "if (b->held && (!newest || b->n < newest->n)) newest = b;"),
    ("shared", "a released note still leads", "if (b->held && (!newest || b->n > newest->n)) newest = b;", "if (!newest || b->n > newest->n) newest = b;"),
    ("shared", "with no note held it falls to 0", "  if (newest) {\n", "  if (!newest) for (int i = 0; i < kLfo1; ++i) s_[i] = 0;\n  if (newest) {\n"),
    ("shared", "an effect jumps to the next note's value", "else if (passed) lead_[i].jump(last_[i] - newest->s[i]);", ""),
    ("shared", "one event per voice", "if (s.per_voice && !s.per_note && !was_settling", "if (false && !was_settling"),
    ("quiet", "depth 0 still runs", "acts[i] |= in.on && (in.depth > 0 || in.polarity == Polarity::Control);", "acts[i] |= in.on;"),
    ("quiet", "depth 0 with a wire is dropped", "wired_[j] = acts[j] = true;", "wired_[j] = true;"),
    ("edits", "an edit jumps", "if (edited && !unheard && was.add != add) rest_add.jump(was.add - add);", ""),
    ("edits", "an edit holds every target where it is", "if (edited && !unheard && was.add != add) rest_add.jump(was.add - add);", "if (edited) rest_add = {}, rest_add.jump((body == kBodies ? s.add : bodies_[std::size_t(body)].add[k]) - add);"),
    ("edits", "a flipped setting jumps", "rest.jump(before - level(r));", ""),
    ("edits", "a wave made per note jumps", "b.glide[n].jump(was - own), own = was,", "own = own,"),
    ("edits", "a wave made global again jumps for a tick", "own = was, apart_ |= !l.per_note;", "own = was;"),
    ("edits", "a step the morph moves is missed", "flipped |= resolve_shape(l) && l.kind == 0;", "resolve_shape(l);"),
    ("edits", "a macro jumps", "in_[2 + i].to(", "in_[2 + i].set("),
    ("edits", "an edit is never let go", "if (was_settling) rest_add.step(pole_, span_), rest_keep", "if (was_settling) rest_keep"),
    ("edits", "a removed target is dropped where it was", "if (s.dying && !s.settling) clear_slot(k);", "if (s.dying) clear_slot(k);"),
    ("storm", "every report of the song moves it", "> 1e-6;", "> 0;"),
    ("storm", "a segment of no length divides", "if (i + 1 == l.n || x <= l.t[i]) return l.y[i];", "if (i + 1 == l.n) return l.y[i];\n  if (x == l.t[i]) return 0 / (l.t[i] - x);"),
    ("limits", "room for 4,000 offsets", "out_.reserve(kSlots * (kBodies + 2));", "out_.reserve(4000);"),
    ("limits", "a tick allocates", "  // 2. The sources.\n", "  out_.reserve(out_.capacity() + 1);\n"),
    ("limits", "a cut target is left where it was", "cut_[n_cut_++] = slot_[fading].t;", ""),
    ("limits", "bad settings pass uncounted", "corner >= kCorners || !std::isfinite(value)) return ++counts_.refused, false;", "corner >= kCorners || !std::isfinite(value)) return false;"),
    ("limits", "a setting past its row", "x = std::clamp(x, r.lo, r.hi);", ""),
    ("limits", "a default outside its row", '{"rate", "Rate", 0.02, 40, 1,', '{"rate", "Rate", 0.02, 40, 41,'),
]
if sys.platform == "darwin":   # the check counts instructions, which it can on a Mac
    PLANTS.append(("limits", "a cycle's draws are worked out at every sample", "step(c.at(x + r.inc * i));", "step(cycle(l, r, k).at(x + r.inc * i));"))


def build(work, core):
    work.mkdir()
    (work / "mapping.cpp").write_text(core, encoding="utf-8")
    made = subprocess.run(["c++", *FLAGS, "-o", str(work / "check"), str(work / "mapping.cpp"), str(work.parent / "check.o")], capture_output=True, text=True)
    return made.stderr[-600:] if made.returncode else ""


def reds(work, group):
    try:
        ran = subprocess.run([str(work / "check"), *([group] if group else [])], capture_output=True, text=True, timeout=120)
    except subprocess.TimeoutExpired:
        return None, "it ran past 120 s"
    if ran.returncode not in (0, 1):
        return None, f"it ended with {ran.returncode}"
    return {re.sub(r"  \[.*", "", line[6:]) for line in ran.stdout.splitlines() if line.startswith("FAIL")}, ran.stdout


def main():
    core = CORE.read_text(encoding="utf-8")
    broken = []
    for _, name, old, new in PLANTS:
        text = core
        for a, b in zip(*((old, new) if isinstance(old, tuple) else ((old,), (new,)))):
            if core.count(a) != 1:
                print(f"mapping_plants: FAIL: the plant '{name}' matches mapping.cpp {core.count(a)} times; update it")
                return 1
            text = text.replace(a, b)
        broken.append(text)
    with tempfile.TemporaryDirectory() as tmp:
        tmp = pathlib.Path(tmp)
        subprocess.run(["c++", *FLAGS, "-c", "-o", str(tmp / "check.o"), str(TOOLS / "mapping_check.cpp")], check=True)
        wrong = build(tmp / "good", core)
        red, text = reds(tmp / "good", "") if not wrong else (None, wrong)
        if red is None or red:
            print(f"mapping_plants: FAIL: the core itself isn't green: {red or text}")
            return 1
        every = {re.sub(r"  \[.*", "", line[6:]) for line in text.splitlines() if line.startswith("ok")}

        def one(job):
            i, (group, *_) = job
            work = tmp / str(i)
            fault = build(work, broken[i])
            return (None, "it didn't build: " + fault) if fault else reds(work, group)

        with ThreadPoolExecutor(int(sys.argv[sys.argv.index("-j") + 1]) if "-j" in sys.argv else 4) as pool:
            results = list(pool.map(one, enumerate(PLANTS)))
    ok, seen = True, set()
    for (group, name, _, _), (red, text) in zip(PLANTS, results):
        if not red:
            print(f"mapping_plants: FAIL: {group}: planted '{name}': {'read green' if red is not None else text}")
            ok = False
            continue
        seen |= red
        if "--list" in sys.argv:
            print(f"  {group}: {name}\n" + "".join(f"      {r}\n" for r in sorted(red)), end="")
    for blind in sorted(every - seen):
        print(f"mapping_plants: FAIL: no plant turns this red: {blind}")
        ok = False
    print(f"mapping_plants: {'ok' if ok else 'FAIL'}: {len(PLANTS)} planted faults, {len(seen)} of {len(every)} checks seen red")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
