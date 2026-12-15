# Repo audit — 2026-12-15

**Commit audited** `952c3f7b` (`origin/main`, 2026-12-14), in a read-only worktree on branch
`audit-2026-12-15`.
**Cause** The human asked for an audit of the codebase for messiness, followed by a cleanup of
whatever fails. The cadence was also overdue. The last repo-wide audit is
`docs/audits/2026-10-29-repo-audit.md`, 47 days old against a 7-day cadence (CLAUDE.md §Domain
"Auditor cadence", B159, ADR-179 §3). The last audit of any kind is the independent
`docs/audits/2026-11-10-fable-audit.md`, 35 days old. ADR-398 item 7 paused the weekly cadence
while B683 to B690 are open, and they are all still open (DOC-1).
**Charter** `.claude/agents/auditor.md`: its eight sweep items, its rules of evidence and its nine
shapes.
**Visual summary** `docs/audits/2026-12-15-repo-audit.html` (one page: the top ten, the reduction
budget, and the LEAD/HUMAN split).

Every finding is a **proposal for the lead**. Nothing outside this file and its HTML summary was
edited. Nothing here proposes weakening a gate. A delta on a protected path (CLAUDE.md §Domain,
`./verify`, the reference HTMLs and specs) is labelled as a sanction the human would have to give.

## Method

Six class sweeps ran independently, each against the same commit:

| class | charter items | what it swept |
|---|---|---|
| gates | 1, 6 | is each green gate green for the right reason: invoked, controlled, able to fail, enumerated from a declaration |
| copies | 2, 5 | second copies of a rule, table, constant or decoder; consolidation |
| dead | 3 | unreferenced files and functions, stale comments, parked code with a delete ruling |
| cost | 4 | per-sample and per-block work computed and discarded; harness cost |
| storage | 7 | save/load according to spec and comprehensively (writers, load words, positional data, branching) |
| docs | 8 | README, CLAUDE.md §Domain, the landing page, ROADMAP status cells, mailbox front matter |

Each finding was then re-checked by an **independent skeptic**: a separate pass that re-ran the
count, re-read the cited lines and either confirmed, corrected or refuted it. Where the skeptic
corrected a number, a line or the decider, the corrected value is the one used below, and the
correction is noted. Five findings were refuted or could not be verified; they are listed at the
end with the reason.

**Rules of evidence.** MEASURED means a command ran in this audit and printed the number.
BY READING means the claim follows from the cited lines and was not executed. ESTIMATED means a
number derived by stated arithmetic, with no probe. HYPOTHESIS marks a claim nobody verified.

**What ran.** All runs used `nice -n 10` and at most 2 threads, on a shared machine (load average
5 to 37 during the runs). Run: `test_table_check`, `weakening_check`, `armor_coverage_check`,
`mailbox_delivery_check`, `roadmap_check`, `state_contract_check` (fast leg), `build_flags_check`
(plain and under cProfile), `filter_fidelity_check`, a scratch node bench of the wavetable lab's
worklet, a scratch C++ bench of the preview's glide streams, the plan map's `checkDoc` in node, and
read-only `git`/`gh` queries (including `gh run view` of nightly run 49141235171 and `git ls-remote`
of the two clean-room repos). **Not run**: `./verify fast` or `full`, any build of the plugin or the
engine preview, the sanitize script, the nightly, the browser lab checks. One attempt to batch-run
fast()'s 57 Python gates was refused by the permission classifier and was not routed around.
Scratch files lived in the session scratchpad only.

**Deciders.** LEAD = a behaviour-preserving cleanup the lead can do without asking. HUMAN = it
deletes files, touches a protected path, a public interface, `./verify`'s gates, a ledger the human
co-owns through `.github/CODEOWNERS`, or a ruling.

## Counts

- **96 open findings** (103 confirmed, minus 5 merged duplicates, minus 2 confirmed FIXED). Plus
  5 refuted.
- By severity: **0 CRITICAL, 3 HIGH, 32 MEDIUM, 61 LOW.**
- By status: **61 NEW, 35 STILL OPEN** from earlier audits.
- By decider: **64 LEAD, 32 HUMAN.** Several LEAD findings carry an optional HUMAN sub-question;
  those are in the decision list.
- Merged duplicates: G10 into D2 (CMake comments), CP-15 into DOC-13 (LIBRARY), CP-16 into DOC-18
  (TESTING.md), CP-17 into DOC-2 (README counts), DOC-20 into CP-11 (roadmap_check's GUI rows).

## CRITICAL

**None.** No finding shows wrong audio shipped, a broken invariant in a shipped product, or a loss
that has happened. S1 is the nearest: a loss that has not happened, with one disk as its only guard.

## The ranked list

Severity, then order of action within a severity. `·` separates the nine shapes where a finding
has two.

| # | id | sev | class | one line | who | status |
|---|---|---|---|---|---|---|
| 1 | S1 | HIGH | storage: one copy | Both clean-room repos' local mains are 2 commits ahead of GitHub; the Dec 7 and Dec 10 spec deliveries exist on one disk | HUMAN | STILL OPEN (10-29 H1, B568) |
| 2 | DOC-3 | HIGH | doc drift · protected path | CLAUDE.md §Domain, loaded by every session, holds at least 11 false statements; its replacement proposal has waited 30 days and is itself stale | HUMAN | STILL OPEN (10-10, 10-21, 10-29 M8, 11-10 #13) |
| 3 | DOC-2 | HIGH | doc drift · prose asserting a relationship | README's horde 2 section predates ADR-387/424; "Last verified 2026-10-17"; 5 to 6 statements false | LEAD | STILL OPEN (10-29 M2) |
| 4 | G1 | MEDIUM | green for the wrong reason · a gate whose purpose moved | The 1.0 engine (horde-wavetable) is outside every horde gate and the armor catalogue; enrolment, nightly and armor are green over engines that do not ship | HUMAN | NEW |
| 5 | C1 | MEDIUM | cost (output-changing) | The wavetable lab and the job demo render a silent oscillator in full, then multiply it by zero: about 46 % of the worklet | HUMAN | NEW |
| 6 | G2 | MEDIUM | a control that cannot fire | portability_gate's M_PI filter drops any line with `*` before M_PI, so `2 * M_PI` passes | HUMAN | NEW |
| 7 | G4 | MEDIUM | green for the wrong reason (never ran) | mailbox_delivery_check skips in 23 of 24 checkouts and records nothing | LEAD | NEW |
| 8 | G3 | MEDIUM | a hand list beside a glob | The lab-load sweep is an exact-directory list; 8 tracked HTML files (the wavetable lab, two protected references) are never loaded | LEAD | NEW |
| 9 | C2 | MEDIUM | cost: harness · a number nobody measured | build_flags_check spends 98 % of 119 s re-tokenising the same Python files; every `verify fast` pays ~60 CPU-s | LEAD | STILL OPEN (10-10 M2) |
| 10 | G6 | MEDIUM | green for the wrong reason | A preset-only PR runs the Linux jobs, but all four preset oracles are on the not-built pin; 19 oracles unbuilt for 34 days | LEAD | STILL OPEN (11-10 #7, #9) |
| 11 | G7 | MEDIUM | a control that cannot fire | The weakening counter cannot see "NOT RUN" or "\|\| echo": five post-baseline skips and softenings uncounted | HUMAN | STILL OPEN (11-10 #15) |
| 12 | G8 | MEDIUM | green for the wrong reason (skip reads as pass) | The verify receipt records 18 of 169 checks; four skip paths still leave it saying 0 skipped | HUMAN | STILL OPEN (11-10 #8, partly fixed) |
| 13 | G13 | MEDIUM | prose asserting a relationship · a hand list beside a glob | Protected references are still guarded by prose only; the two newest are read by no gate and loaded by no sweep | HUMAN | STILL OPEN (10-29 H2, 11-10 #12) |
| 14 | C3 | MEDIUM | a number nobody measured | The CPU budget still has no gate; armor R12 still says "run by hand" | HUMAN | STILL OPEN (11-10 #10) |
| 15 | S8 | MEDIUM | green for the wrong reason | A default-change approval's "migration" passes if it names any existing file | HUMAN | NEW |
| 16 | S7 | MEDIUM | insertion into positional data | The preset index is positional, with no name ledger; an out-of-range index is clamped silently | HUMAN | NEW |
| 17 | S6 | MEDIUM | a number nobody locked · reachable but unrecorded | kPolyphonyCap is part of every save's diff base but is held by no lock | HUMAN | NEW |
| 18 | S9 | MEDIUM | green for the wrong reason | Smoke infers an alias's form from its range disagreeing, then skips the range check for that form | LEAD | NEW |
| 19 | S4 | MEDIUM | prose asserting a relationship | Declared load behaviour disagrees with code in 3 places; 13 of 20 load words are undefined | LEAD (gate part HUMAN) | NEW |
| 20 | S11 | MEDIUM | one rule with two implementations | Oversize and stream-error loads are refused silently; parse refusals are loud | LEAD | NEW (tracked as B719 stage B, H5) |
| 21 | S2 | MEDIUM | reachable but unrecorded · an exclusion with no expiry | Three of CONTRACT §3.2's four wavetable storage places, and WT-19's member, are declared nowhere | LEAD | NEW |
| 22 | S12 | MEDIUM | reachable but unrecorded | Hosted-module state still has no undo or branch rule; Arp's append-only lists unenforced (B577) | HUMAN | STILL OPEN (10-29 M6) |
| 23 | CP-2 | MEDIUM | copies: a ruled table in two places, drifted | TEST-PLAN restates CONTRACT §5.4's CPU-share table and already says K = 2 where the ruling says K = 3 | LEAD | NEW |
| 24 | D1 | MEDIUM | dead | ADR-427 L4's 12 unreferenced tool files are all still present, and the list is wrong three ways | LEAD | STILL OPEN (10-10 L5, 11-10 #18) |
| 25 | DOC-1 | MEDIUM | stale record (meta) | The human ruled the doc-drift fixes 30 days ago (ADR-398) and none has started; the audit cadence is paused until they close | LEAD | STILL OPEN |
| 26 | DOC-4 | MEDIUM | stale record · truth contract | About 25 ROADMAP rows read "dispatched" / "in this PR" though every PR merged; 0 PRs open | LEAD | STILL OPEN (10-29 M1) |
| 27 | DOC-5 | MEDIUM | stale record · mailbox protocol | 29 inbound mailbox files read "filed, ball HYPERSAW" though horde answered them; 14 more are past respond-by | LEAD | NEW |
| 28 | DOC-8 | MEDIUM | doc drift · an exclusion with no expiry | The module cutoff (2026-12-11) passed with no ruling on how the FX pause meets it | HUMAN | NEW |
| 29 | DOC-6 | MEDIUM | doc drift · a hand list beside a directory | The landing page `index.html` lacks 4 ingested references and is dated 2026-09-16 | LEAD | NEW |
| 30 | DOC-7 | MEDIUM | doc drift | docs/H2-PLAN.md, the plan of record, has none of ADR-422 to ADR-430 | LEAD | NEW |
| 31 | DOC-9 | MEDIUM | stale record · duplicate-id risk | SESSION.md gives the next ids as B544/ADR-271 (real: B749/ADR-431) | LEAD | STILL OPEN (10-29 M9) |
| 32 | DOC-10 | MEDIUM | prose asserting a relationship | CHANGELOG says one line per merged change; [Unreleased] empty since 2026-10-17 | LEAD | STILL OPEN |
| 33 | DOC-11 | MEDIUM | doc drift | engine2/README.md and h2/README.md predate ADR-387; no mention of wavetables, ADR-421 or ADR-424 | LEAD | STILL OPEN (11-10 #13) |
| 34 | DOC-12 | MEDIUM | stale record · consolidation | ROADMAP.md is 2.26 MB, +133 KB since the archive split was ruled; July status blocks still at its head | LEAD | STILL OPEN (11-10 #6) |
| 35 | DOC-13 | MEDIUM | consolidation: knowledge loop | LIBRARY.md has 76 lessons against its limit of ~30, with a literal duplicate (L0004 = L0044) | LEAD | STILL OPEN (11-10 #14) |
| 36 | G5 | LOW | uncovered behaviour · prose asserting a relationship | The wavetable lab's sync self-checks (ADR-389) run only on a button click | LEAD | NEW |
| 37 | G9 | LOW | a hand list beside a glob | The WIRED/UNWIRED census misses 8 check files; 3 carry no declaration | LEAD | STILL OPEN (10-29 L6, 11-10 #15) |
| 38 | D2 | LOW | prose asserting a relationship | CMakeLists.txt calls 12 checks "NOT in ./verify" / "UNWIRED" that verify runs | LEAD | STILL OPEN (10-10 M4, 10-29 L6) |
| 39 | G11 | LOW | green for the wrong reason | test_table_check's own WIRED declaration is the example in its docstring | LEAD | NEW |
| 40 | G12 | LOW | a number nobody measured | intent_check's fixture floor is 24 against 32 fixtures; parity_floor_check does not cover it | LEAD | NEW |
| 41 | G14 | LOW | an exclusion with no expiry | The armor dashboard: 0 of 23 rows green, 21 "partial" with no expiry | HUMAN | STILL OPEN (11-10 #10) |
| 42 | G15 | LOW | green for the wrong reason (latent) | admission_check can print "every control fired" over a control that did not | LEAD | STILL OPEN (10-29 M5) |
| 43 | G16 | LOW | a check that cannot distinguish | parity_check has no "golden is not silent" floor | LEAD | STILL OPEN (11-10 #19) |
| 44 | G17 | LOW | a control that cannot fire | filter_fidelity_check counts a plant that throws as caught | LEAD | STILL OPEN (10-29 L5) |
| 45 | G18 | LOW | a comment describing a previous shape | legacy_gate.py's premise is stale; the three gates already print KIT-GATE skipped | LEAD | NEW |
| 46 | G20 | LOW | a hand list beside a list | glide_check's scenario table copies the generator's by hand | LEAD | NEW |
| 47 | CP-1 | LOW | one rule, four implementations | Four parsers of "what ./verify runs" disagree by ~21 tool names; one claims they agree | HUMAN | NEW |
| 48 | CP-3 | LOW | copies: one key, two laws | Scape's 7 reverb keys are log in the rack overlay and lin in GUI 3's rows | HUMAN | NEW |
| 49 | CP-4 | LOW | a literal mirroring a generated value | The preview's D.2 morph rows and their test are two hand copies of shell-data.js | LEAD | NEW |
| 50 | CP-5 | LOW | a shared rig with unmigrated copies | Three CLAP probes carry a verbatim 80-line copy of notefuzz_scaffold.inc | LEAD | NEW |
| 51 | CP-6 | LOW | one rule, three implementations · comments restating code | ./verify runs gates three ways; 1,161 of 1,888 lines are comments | HUMAN | STILL OPEN (10-29 L1) |
| 52 | CP-7 | LOW | one law, many implementations | mulberry32 written 31 times outside the labs; 5 JS modules export their own | LEAD | NEW |
| 53 | CP-8 | LOW | one rule, different behaviour | Four strip_comments copies behave differently; compiler() ×3, git() ×11 | LEAD | NEW |
| 54 | CP-9 | LOW | copies, disagreeing | 11 FFTs, 3 WAV decoders, 4 WAV encoders; encoders disagree on 24-bit full scale | LEAD | NEW |
| 55 | CP-10 | LOW | one law, many implementations | The parameter v-law is inverted in six places with different coverage | LEAD | NEW |
| 56 | CP-11 | LOW | a hand list beside a declaration | roadmap_check's GUI-owned row set is a hand copy and misses handed-over rows | LEAD (+HUMAN sub-question) | NEW |
| 57 | CP-12 | LOW | a checked copy whose check ./verify never runs | H2-PLAN's parts table and the plan map's DATA are held only by an in-browser check | LEAD | NEW |
| 58 | CP-13 | LOW | a GUI decoder of a layout the shell owns | gui2 hard-codes shell id layouts; one bound already disagrees (178 vs 177) | LEAD (rides with the legacy-src sanction) | NEW |
| 59 | CP-14 | LOW | two unheld twins | js:: helpers, Mulberry32 and EventLog written twice in h2 | LEAD | NEW |
| 60 | CP-18 | LOW | a duplicate file | Two tracked byte-identical copies of the design system's support.js | HUMAN | STILL OPEN (09-19 L1) |
| 61 | CP-19 | LOW | a checked copy kept for weight | The design master's 1.5 MB bundle is tracked twice | HUMAN | STILL OPEN (10-29 L4, 11-10 #18) |
| 62 | CP-20 | LOW | an unheld copy | engine2's bank is a byte-identical copy of the SCALPEL reference bank; no check holds it | LEAD | NEW |
| 63 | CP-21 | LOW | two literal tables from one output | The filter lab's cost figures are still two hand-typed tables | LEAD (via GUI session) | STILL OPEN (10-29 M3) |
| 64 | D3 | LOW | dead: parked engine with a delete ruling | h2/ (9,492 lines) and 12,220 lines of tools await a retirement trigger no row owns; auhost missing from the list | LEAD (+HUMAN sub-question) | NEW |
| 65 | D4 | LOW | dead: built, never run | 15 legacy scratch probes, 2,836 lines, compiled by every build and run by nothing | HUMAN | STILL OPEN (10-10 L4) |
| 66 | D5 | LOW | an exclusion with no expiry | SWARM-FX's delete trigger cannot fire; three bundles every build | HUMAN | STILL OPEN (10-10 L4) |
| 67 | D7 | LOW | dead: library whose only caller is its own oracle | osc_preset.h and svf_core.h: cores for superseded rows, still gated | HUMAN | NEW |
| 68 | D8 | LOW | a comment describing a previous shape | Four src core headers say "not wired" about seams that landed months ago | HUMAN | NEW |
| 69 | D9 | LOW | dead: uncalled functions | Twelve functions in src/ have no caller | HUMAN | STILL OPEN for 5 (10-10 L1), NEW for 7 |
| 70 | D10 | LOW | a comment describing a previous shape | Two harness headers say the selftest is not in ./verify; it has run since 2026-10-11 | LEAD | NEW |
| 71 | D11 | LOW | stale generated text | The lab index labels gui.html "shipped default" and gui2 "in development" | LEAD | NEW |
| 72 | D12 | LOW | dead: uncalled functions | Five uncalled helpers in tools/, one in the 1.0 shell donor | LEAD | NEW |
| 73 | D13 | LOW | a comment describing a previous shape | ./verify still describes five past shapes of itself | HUMAN | STILL OPEN (10-10 M8) |
| 74 | D14 | LOW | an unwired tool cited as evidence | A published measurement's source tool has no build target | LEAD | STILL OPEN (10-10 L5) |
| 75 | D15 | LOW | a stray tracked file | A second root `audits/` directory holds one 650-line file from August | LEAD | STILL OPEN (09-19 L6, 10-10 M10) |
| 76 | C4 | LOW | cost (bit-identity to prove) | The preview re-sends all four corners to the resolver on every morph Setting edit | LEAD | NEW |
| 77 | C5 | LOW | cost (bit-identical for FM sources 0 and 1) | Wavetable lab: at FM mix exactly 0 the modulated read is computed and discarded | LEAD | NEW |
| 78 | C6 | LOW | cost: main-thread I/O | The preview rewrites its whole session log file on every main-thread callback | LEAD | NEW |
| 79 | C8 | LOW | cost: overwritten unread | Heard setting sets are published every block; the page reads 30 a second | LEAD | NEW |
| 80 | C10 | LOW | cost (bit-identical) | The rack computes pow(10, dB/20) per sub-block per side when the gain has not moved | LEAD | NEW |
| 81 | C11 | LOW | cost (no action) | The scope tap writes every sample whether or not a page reads the scope | LEAD | NEW |
| 82 | S3 | LOW | green for the wrong reason (latent) | The clean-room IF-4 report reads one file through one quoting shape | HUMAN | NEW |
| 83 | S5 | LOW | absent means keep · positional data | `fx` and `prefs` section versions are written but never read | LEAD | NEW |
| 84 | S13 | LOW | second copy (prose vs code) | The defaults lock says `pre-release` is accepted; the check refuses it | HUMAN | NEW |
| 85 | S14 | LOW | round trip loses data (latent) | The fx writer and reader have mismatched fixed buffers | LEAD | NEW |
| 86 | S15 | LOW | one rule with two implementations | One saved chunk uses two number forms; shortest-round-trip is written 3 times | LEAD | NEW |
| 87 | S16 | LOW | insertion into positional data | Rack slot numbers follow modules.json order, with no append-only guard | HUMAN | NEW |
| 88 | S17 | LOW | doc drift | MODULARITY §5 says "ENFORCED (B745)" while B745 is IN PROGRESS | LEAD | NEW |
| 89 | S18 | LOW | a hand list beside a glob | The page-storage census reads 2 files of 25 that call setItem | HUMAN | NEW |
| 90 | DOC-14 | LOW | reachable but unrecorded | docs/PARKED.md has no SCALPEL entry after ADR-424 | LEAD | NEW |
| 91 | DOC-15 | LOW | prose asserting a relationship | "Last verified" stamps older than the file's own later edits | LEAD | NEW |
| 92 | DOC-16 | LOW | doc drift | The manual scaffold describes blades: 7 of 21 files, 0 mention wavetables | LEAD | NEW |
| 93 | DOC-17 | LOW | doc drift · ratified record | The project manifest still names the project HYPERSAW and contradicts ADR-336 | HUMAN | NEW |
| 94 | DOC-18 | LOW | two lists for one job | TESTING.md, a ratified protocol dead since 2026-08-03 | HUMAN | STILL OPEN (10-10) |
| 95 | DOC-19 | LOW | provenance | 7 of 64 merges since 2026-11-15 carry no trace | LEAD | NEW |
| 96 | DOC-21 | LOW | dead and stale | INTEGRATION-STANDBY.md says "kept current"; untouched since 2026-08-10 | LEAD | NEW |

---

## HIGH

### S1 — Clean-room repos: the latest spec deliveries exist on one disk only
**Class** storage: one copy (B568, recurring). **Who** HUMAN. **Status** STILL OPEN (10-29 H1:
was 12 and 15 commits ahead; now 2 and 2).
**Evidence** MEASURED with `git ls-remote origin refs/heads/main` and `git -C <repo> log`:
cleanroom-engine origin `39f8951` (2026-12-06), local `9189fe2` (2026-12-07) and `104dd92`
(2026-12-10) ahead; cleanroom-tests origin `d176328`, local `a1beeb6` and `bb46eba` ahead. The 2
commits are spec and ANSWERS only (ANSWERS.md +71, specs/SPEC-ENGINE.md 99 lines; `engine2/`
unchanged). Every origin/main reader sees the 12-06 spec, including state_contract_check's REPORT
line (tools/state_contract_check.py:138-139, :1121). ROADMAP.md:7579 (B568) still reads "Today:
cleanroom-engine 12 ahead, cleanroom-tests 15 ahead".
**Minimal delta** The human pushes both clean-room mains (B568's acceptance makes this the human's
act). The lead then updates B568's "Today" line to the new state. Lines: 1 / 1.

### DOC-3 — CLAUDE.md §Domain carries at least 11 false statements; its replacement is waiting and stale
**Class** doc drift · protected path. **Who** HUMAN. **Status** STILL OPEN (10-10, 10-21, 10-29 M8,
11-10 item 13).
**Evidence** BY READING: (1) CLAUDE.md:85 CANTO "not yet in the shell" (parked on the 1.0 roster);
(2) :88 "MAW is FX-C now" (MAW is the sibling Shriek); (3) :102 "the human's open ruling on B127"
(B127 is DONE); (4) :107 "ADR-169 PROPOSED ... role-keyed macros" (ratified by A1, DECISIONS.md:5584;
roles retired by A4, DECISIONS.md:6983); (5) :111 SCALPEL an "eighth CANDIDATE" with an open shape
(closed by ADR-387 and ADR-424); (6) :194 a SCALPEL seed edit "PROPOSED, not yet sanctioned";
(7) :123 "seven single-file HTML prototypes plus one CANDIDATE" (reference/ has 20 entries);
(8) :131-133 lists 6 ported cores (src/ has 17 `*_core.h`); (9) :177 "now seven"; (10) :197 "golden
render fixtures once they exist" (tools/golden* exists); (11) :199 verify fast is "leak gate +
structure/manifest sanity now" (test_table_check reports 158 wired checks). engine2/, h2/, Weir,
Scape and Shriek are mentioned 0 times. The replacement, docs/proposals/2026-11-14-domain-trim.md
(267 lines, `7cfc8f54`), predates ADR-421 to ADR-430.
**Minimal delta** The lead refreshes the proposal against ADR-421/424 and ADR-169 A4; the human
approves the exact words and they replace §Domain. That is a sanction the human would have to give.
The same proposal carries the auditor-cadence wording. Lines: about 131 out, 95 in.

### DOC-2 — README's horde 2 section predates ADR-387 and ADR-424
**Class** doc drift · prose asserting a relationship. **Who** LEAD (ADR-398 item 4 already rules it,
B687). **Status** STILL OPEN (10-29 M2). CP-17 is merged here.
**Evidence** README.md:587 "Last verified: 2026-10-17, against main 5613885" (58 days). False today:
(1) :379-386 the engine is the swarm with SCALPEL's blades; ADR-387 (DECISIONS.md:13509) replaced
blades with wavetables and gave 1.0 three oscillators; ADR-424 (DECISIONS.md:14776) removes the blade
code; README mentions "wavetable" 0 times. (2) :390 states the 2026-12-11 module cutoff in the future
tense (DOC-8). (3) :405 describes the blades-stage table dated 2026-10-29. (4) :579 "36 labs":
design-ledger.json has 78 labs and docs/design/index.html 61 lab cards (MEASURED; the skeptic
prefers these over the raw 81-page count, which includes review pages). (5) :600-602 "the playable
preview is not on main", but tools/engine-preview/preview_plugin.cpp is on main (B624/B632). The
half "no plugin shell on main" is still true (tools/engine-preview/README.md:3). (6) :28 cites B103,
which is SUPERSEDED (ADR-395). Also :387-389 names four FX siblings; integrations/ also holds echo,
kiln and mangle. **Skeptic correction:** the finder's item "suite: 0 items" (:485, :510) is true of
this tree (engine2/ is empty stubs here; the 295 items are the builder repo's), so it is refuted.
README.md:473's "204 tests" equals test_table_check today but is a hand copy of a printed count
(CP-17).
**Minimal delta** Rewrite README.md:366-412 from docs/H2-PLAN.md after DOC-7's refresh; fix :28,
:390, :579, :600-602; replace :473 and :579's numbers with pointers to the tools that print them;
re-stamp :587 with today's commit. Lines: about 52 out, 37 in.

---

## MEDIUM

### G1 — The 1.0 engine is outside every horde gate and the armor catalogue
**Class** green for the wrong reason · a gate whose purpose moved. **Who** HUMAN. **Status** NEW.
**Evidence** ADR-387 (DECISIONS.md:13509) makes the wavetable member the 1.0 engine; ADR-385
(DECISIONS.md:13457, ruling 1 at :13462) builds it in `~/Documents/Claude/horde-wavetable`, local and
never pushed, with its own `verify` and per-stage CPU tests (tests/s1..s4/cpu_*.cpp; read-only
`git ls-files`, head `58a6d71`, 2026-12-12). In horde, MEASURED: "horde-wavetable" in tools/, verify
and .github/ = 0 files; "wavetable" in docs/armor/catalogue.json, engines.json, docs/armor/README.md
and docs/strategy/blind-spot-armor.md = 0. docs/armor/engines.json:11 enrols one engine, `composed`
(h2/engine); tools/engine_enrolment_check.py:36 bounds discovery to h2/ and engine2/core. Nightly
2026-12-13 (run 49141235171) prints "h2_fuzz_check: GREEN (20000 cases judged over 1 enrolled
engine(s): composed", about 3.5 h of Linux time a night on the legacy and h2 engines. R12 still says
"the CPU measurement is run by hand", though horde-wavetable has staged CPU tests nothing cites.
CLAUDE.md §Domain Blind-Spot Armor: every risk is "a named gate in ./verify or a visible hole on the
dashboard". For the 1.0 engine it is neither. Skeptic: lowered from HIGH, because ADR-385 puts the
build in a separate repo deliberately; this is missing dashboard visibility, not an ungated engine.
**Minimal delta** One catalogue row (or a field on R4/R5/R6/R9/R10/R12/S5) that names
horde-wavetable's verify and CPU tests as the 1.0 engine's gates, out of tree by ADR-385. Whether
horde's `./verify full` or the nightly should build horde-wavetable when present (the rack_check
part C pattern, with a `KIT-GATE skipped` line when absent) is the human's ruling. Lines: 0 / 15.

### C1 — A silent oscillator is rendered in full and multiplied by zero
**Class** cost: per-sample work discarded (output-changing to fix). **Who** HUMAN. **Status** NEW.
**Evidence** docs/wavetable/lab/wavetable-lab.html:823 skips an oscillator only when `on < 1e-4`;
:840 sets `lg = P[b+LVL]*on/Math.sqrt(U)`; :855 scales every member by `lg`. LVL reaches exactly 0:
the dB law sends v < 0.01 to 0 (:695; SLOT_LAW at :629). The lab has no osc1.on row (only osc2.on,
:1273). The demo turns an off, muted or un-soloed source into level -Infinity
(docs/design/demo/demo-host.js:230-235) and sends it as mix.osc1 when it changes (:236-243), so an
"off" osc 1 keeps ON = 1. MEASURED, scratch node bench loading the worklet as
tools/labharness/wavetable_lab_check.mjs:73-95 does (8 voices, U = 7): finder at load 5, 4 s audio:
LVL1 = 1 13.7 %, LVL1 = 0 13.7 %, ON1 = 0 7.4 %, planted skip 7.3 % of a core; skeptic re-run at load
about 9, 10 s audio: 28.8 / 27.6 / 14.3 / 17.2 %. A silent osc 1 costs about as much as a sounding
one, about 46 % of the worklet. SPEC-ENGINE.md:239 and SPEC-WAVETABLE.md:221 (PF-6, WT-39): a source
that is off costs nothing.
**Minimal delta** In renderOsc, after `lg`: `if (lg === 0 && o === 0) return false;`. Osc 2 could
take the same skip when no PM route reads it (ESTIMATED, not measured). Output changes: a silent
oscillator's phases freeze (as ON = 0 already does), so the sound on its return differs, and the stats
view of a silent oscillator stops updating. Lines: 0 / 1.

### G2 — portability_gate cannot fire on `2 * M_PI`
**Class** a control that cannot fire. **Who** HUMAN (edits `./verify`, even though it tightens).
**Status** NEW.
**Evidence** verify:33-35: `git grep ... 'M_PI' | grep -vE '(//|/\*|\*).*M_PI'`; the `\*`
alternative matches a multiplication sign. MEASURED in scratch: of `double w = 2.0 * M_PI * f;`,
`x*M_PI/2`, `M_PI;` and `(float)M_PI`, only the last two survive the filter. Live hits passing
today: tools/blep_alias_incommensurate_probe.cpp:68 and :112, tools/engine-preview/morph_probe.cpp:
161-162. verify:22-28 says this trap "has now bitten three times". No planted control; the glob skips
`*.mm`, `*.c` and `*.inc` (tools/notefuzz_scaffold.inc). Skeptic: lowered from HIGH, because neither
file breaks Windows today (morph_probe.cpp:30 includes POSIX-only `<dlfcn.h>`; nothing builds the blep
probe).
**Minimal delta** Move the M_PI rule into tools/include_check.py (already called first by
portability_gate), blank comments with banned_api_check.strip_noncode before matching, add a
must-fail control planting `2.0 * M_PI`, widen the glob to .mm/.c/.inc, and fix the two live files
with a local kPi. Lines: 4 / 25.

### G4 — mailbox_delivery_check skips in 23 of 24 checkouts
**Class** green for the wrong reason (never ran). **Who** LEAD for the tool; wrapping verify:196 in
`tgate` rides with G8 (HUMAN). **Status** NEW.
**Evidence** tools/mailbox_delivery_check.py:39 `REPO = Path(__file__).resolve().parent.parent`;
:54-56 globs `REPO.parent.glob('*/integrations/hypersaw')` and, finding none, prints "SKIPPED" and
exits 0. MEASURED in this worktree: "mailbox_delivery: no sibling mailbox checked out — SKIPPED",
rc 0. `git worktree list`: 24 checkouts, 23 outside the root (16 under .claude/worktrees, 7 under the
scratchpad). The root's parent holds 15 `*/integrations/hypersaw` mailboxes, so only the root
checkout runs the check. verify:196 calls it bare; it prints no KIT-GATE line. The same shape
private_name_check had (45 of 49 worktrees; fixed by B446 W1b via `git rev-parse --git-common-dir`,
tools/private_name_check.py:69).
**Minimal delta** Resolve the siblings' parent through `--git-common-dir` (copy private_name_check's
lookup); print `KIT-GATE skipped:` when none exists; add a control in which a worktree whose common dir
holds a planted undelivered filing goes red. Lines: 2 / 15.

### G3 — The lab-load sweep is a hand list of exact directories
**Class** a hand list beside a glob. **Who** LEAD (tightens the lab harness, not `./verify`).
**Status** NEW.
**Evidence** tools/labharness/sandboxed_node.mjs:68-70 LAB_HTML_DIRS = exact dirnames
{docs/design, reference, reference/maw, reference/scalpel/prototype, src/gui}; :236-241 runs ls-files
over docs/design, reference and src/gui, then filters to the set. Tracked HTML never loaded
(MEASURED): docs/wavetable/lab/wavetable-lab.html (303,777 B, ADR-421's reference lab),
reference/quadrant/quadrant-wavetable.html (ADR-384, protected), reference/tablecaster/tablecaster.html
(ADR-386, protected), docs/design/kuramoto-lfo-prototypes/*.html (4), docs/design/logo/*.html (1):
8 files. wavetable_lab_check only slices the lab. lab_load_check.mjs:44-49 records the same failure
on 2026-09-16 (B138: "fifteen labs loaded unchecked while it printed GREEN").
**Minimal delta** Replace the exact-dir Set with a prefix rule over tracked HTML under docs/design/,
docs/wavetable/ and reference/ (plus src/gui); add docs/wavetable to the ls-files roots; add a control
that the sweep's file count equals the tracked-HTML count. A page that cannot load becomes a named
exclusion with its reason. Lines: 3 / 12.

### C2 — build_flags_check re-tokenises the same files 6,800 times
**Class** cost: harness · a number nobody measured. **Who** LEAD; the comment at verify:246 is a
sanction the human would have to give. **Status** STILL OPEN (10-10 M2, bit-identical item 1).
**Evidence** MEASURED, cProfile at 952c3f7b: python_strings (tools/build_flags_check.py:106) took
117.1 of 119.4 s across 6,800 calls; code_text (:143) made 3,420 calls. A plain run: 75.6 s wall,
63.1 s user (load about 30), GREEN with 53 plants. The 10-10 audit measured 3,010 calls and 15 to
18 s. No cache in the file. The selftest calls extract_all/scan_fastmath per plant (:556, 565, 570,
590, 613, 635, 675, 689, 709, 717), each re-parsing all 81 tools/*.py. verify:246 still says
"~0.3 s"; verify:171 runs it at the head of the background chain, so every `verify fast` pays about
60 CPU-seconds. Skeptic did not re-run cProfile (budget); the counts agree with 10-10 M2's profile.
**Minimal delta** Memoise: `@functools.lru_cache(maxsize=None)` on a helper returning a tuple, with
python_strings returning `list(helper(text))`. Neither caller mutates the list. Verdicts and rows
identical. Lines: 1 / 5.

### G6 — Preset-only PRs run Linux jobs that build none of the preset oracles
**Class** green for the wrong reason. **Who** LEAD. **Status** STILL OPEN (11-10 #7, #9).
**Evidence** ci.yml:72-79 runs the Linux jobs (verify-fast, sanitize: :117-119, :154-156) on any
change under docs/presets/; ci.yml:5-8 says the bank's "oracles are compiled"; :107 sets linux=true.
The not-built ratchet from 11-10 #7 is in (tools/sanitize_unbuilt.pin; sanitize_oracles.sh:66-102),
but the pin names bank_check, preset_pitch_check, morphlayout_check and offcorner_check (pin lines
10-11), the four oracles verify full runs over docs/presets/factory (verify:1149-1168). In fast only
port_legacy_presets_check and paste_cap read presets. The pin's 19 names equal those of run
42903763815 (2026-11-10), 34 days ago, and include state_check, hostile_events_check and
bridge_utf8_check, which parse outside input. The human plans to re-voice the whole bank.
**Minimal delta** Either build the `hypersaw_debug_*` hooks on Linux (the cause the pin's header
names) so the 19 link and the pin shrinks, or run the four preset oracles in the macOS job when
docs/presets/** changes. Until then, correct ci.yml's comment. Lines: 0 / 20.

### G7 — The weakening counter cannot see "NOT RUN" or "|| echo"
**Class** a control that cannot fire. **Who** HUMAN (raising a baseline is the human's call).
**Status** STILL OPEN (11-10 #15).
**Evidence** tools/weakening_check.py:204-206 soft_fail matches only `|| true`, `|| :`,
continue-on-error and `if: false`; :212 VERIFY_SKIP_PRINT matches only echo/printf of SKIP/SKIPPED.
MEASURED: 9 SKIP echoes in verify = baseline 9 (docs/armor/weakening-baseline.json, "baseline
2026-10-08"). Four more skips spell it "NOT RUN": verify:800 (blame 2026-10-14), :816 and :853
(2026-10-16), :872 (2026-10-26), all after the baseline. verify:189 (2026-11-10) softens sluice_hold
with `|| echo ... WARNING`: sanctioned by the B418 demotion, but uncounted. Today: "weakening: 80
markers ..., 0 increases".
**Minimal delta** Widen VERIFY_SKIP_PRINT to `\b(SKIP(PED)?|NOT RUN|DID NOT RUN|HOLE)\b` and
soft_fail to `\|\|\s*(echo|printf|return 0)\b`, each with a planted control. The baseline rises by
about 5; the human approves that rise in the entry's `approved`. Lines: 2 / 8.

### G8 — The verify receipt records 18 of 169 invoked checks; four skip paths read as 0 skipped
**Class** green for the wrong reason (skip reads as pass). **Who** HUMAN (edits `./verify`).
**Status** STILL OPEN (11-10 #8, partly fixed).
**Evidence** MEASURED: 18 gate/tgate invocations in verify (:59-1732, excluding the comment at
:1465) against 169 distinct checks parsed the way test_table_check parses. Fixed since 11-10: rtsan,
tsan, h2_engine_rtsan, license_audit, choc_patch, admission and conformance print `KIT-GATE skipped:`
through gate. Still unrecorded: (1) gui3_browser's HOLE (exit 3, verify:919-920) on every CI ubuntu
run, echoed to stderr only; (2) mailbox_delivery_check's SKIPPED (verify:196, G4); (3)
clap_wrapper_patch_check --built-preview (verify:1654, bare; tools/clap_wrapper_patch_check.py:516-518
prints SKIPPED and returns 0, no KIT-GATE line); (4) twelve node-missing echoes at verify:767, 800,
816, 853, 872, 955, 973, 989, 1008, 1025, 1045, 1065. verify_receipt_line (:139-150) counts only what
`gate` recorded.
**Minimal delta** Wrap the four in tgate and have each skip print `KIT-GATE skipped: <reason>` (for the
browser HOLE, a `gate gui3_browser echo 'KIT-GATE skipped: ...'` line, the pattern verify:1732 uses).
No verdict changes. Lines: 0 / 20.

### G13 — Protected references are still guarded by prose only
**Class** prose asserting a relationship · a hand list beside a glob. **Who** HUMAN. **Status**
STILL OPEN (10-29 H2, 11-10 #12; third audit).
**Evidence** docs/armor/protected.json does not exist. No hook (.claude/hooks: deny_push,
pretool-deny, posttool-dirty, stop-gate) mentions reference/ or specs/. MEASURED: nine tracked
reference HTMLs are named by no file in tools/ or verify (decoherence-lab, distortion-engine,
formant-pulsar-fof, horde-module-macros, maw/maw-horde-distortion-prototype, network-lab-v0,
scalpel/prototype/scalpel-bench, quadrant/quadrant-wavetable, tablecaster/tablecaster). The first
seven are at least load-checked by the reference/ sweep; quadrant and tablecaster (protected by
ADR-384/386) are in neither (G3). Skeptic: quadrant_cost_bench.cpp implements the Quadrant spec and
never reads the HTML, so "their only reader" was loose.
**Minimal delta** As 10-29 H2 proposed: docs/armor/protected.json (each protected glob, each file's
SHA-256, a `sanction: ADR-n` per change), a ~60-line check in fast with two controls, one armor row.
Pointing CLAUDE.md's hand list at that file is a sanction the human would have to give. Lines: 0 / 80.

### C3 — The CPU budget still has no gate
**Class** a number nobody measured; reported, never gated. **Who** HUMAN (the pinned numbers and the
headroom are rulings). **Status** STILL OPEN (11-10 #10).
**Evidence** docs/armor/catalogue.json:104-110 R12 "partial": "the CPU measurement is run by hand; no
per-release gate on the worst-case patch". verify:1484-1485 "cpu_check is NOT here"; station and
subosc CPU rows "REPORTED, never gated" (verify:1809, :1822). tools/c2a_remainder has an
instruction-count mode needing no root (main.cpp:4, :17, proc_pid_rusage); verify never calls it.
B638 (ADR-380) is still "OPEN — proposed", with only A1 decisions 1 to 4 ruled.
**Minimal delta** A pinned instruction count per bench cell with a few per cent headroom, red on a
rise, in `verify full`, with a must-fail plant (an added loop). Adding the check is ungated (ADR-180
§1); the numbers are the human's. Lines: 0 / about 150 (rough).

### S8 — A default-change approval's "migration" passes if it names any existing file
**Class** green for the wrong reason. **Who** HUMAN (state_contract_check.py is CODEOWNERS-owned;
skeptic changed this from LEAD). **Status** NEW.
**Evidence** tools/state_contract_check.py:833:
`if not (ok(a['migration']) or (ROOT / a['migration']).exists())`. "README.md", or any ADR id,
satisfies it. The ADR text must name the field (:822); nothing checks the migration migrates anything.
docs/standards/MODULARITY.md:234 calls it "a migration that resolves". It is the only barrier between
a bank or default change and every saved Set while F2 stands (11 diff-encoded fields).
**Minimal delta** Require the migration to be a test path under tools/ or tests/ that names the field,
or a `migrate:` entry the runtime leg exercises; add a must-fail plant with migration "README.md".
Lines: 2 / 15.

### S7 — The preset index is positional data
**Class** insertion into positional data. **Who** HUMAN for the ledger (it must be CODEOWNERS-owned,
ledger_owner_check rule 3); LEAD for the loud load note (B719 H5). **Status** NEW.
**Evidence** tools/engine-preview/bank.h:22-24: factory bank first, then demos. Every chunk writes
`preset <index>` (bridge_core.cpp:538); the index is also a host parameter
(preview_plugin.cpp:2552, max kBankSize-1), so DAW automation addresses it. A factory preset added
at the engine pin moves every demo's index. Only whole-file base hashes guard this, and their
approval's migration rule is S8. The rack's host ids have an append-only ledger
(host_ids.lock.json; host_id_ledger_check.py:111-127); presets have none. state_load clamps out of
range silently (preview_plugin.cpp:3003).
**Minimal delta** An append-only `presets: [name…]` list in a ledger the check reads, red on reorder
or removal; state_load reports "preset index n past the bank, loaded <name>" through note_load.
Lines: 1 / 25.

### S6 — kPolyphonyCap is part of every save's diff base but no lock holds it
**Class** a number nobody locked · reachable but unrecorded. **Who** HUMAN (owned lock and check).
**Status** NEW.
**Evidence** preview_plugin.cpp:80 `constexpr int kPolyphonyCap = 8`; cap_polyphony is applied to
the diff base at :1028 (build_slot), :2713 (preset_values) and :805 (demo corners). Bank presets ask
for 16 (:79). An untouched polyphony row is not written, so changing the cap changes what every saved
Set reloads (ADR-418 r5). state_defaults.lock.json holds exactly 2 `base:` entries; tree_defaults
(state_contract_check.py:796-806) reads only file:/json: sources; the HOLE line (:1499) does not list
the cap.
**Minimal delta** Add `const:kPolyphonyCap` to diff_base bank-preset's lock list
(state_fields.json:72-73) and teach tree_defaults() to read it, or at least name it in the HOLE line.
Lines: 0 / 10.

### S9 — Smoke reclassifies a wrong-range host alias as plain and skips its range check
**Class** green for the wrong reason. **Who** LEAD (smoke.cpp is not owned; this strengthens a
check). **Status** NEW.
**Evidence** tools/engine-preview/smoke.cpp:1414 sets `d.plain = true` whenever an alias's published
range is not (0, host_max); :1489 checks range and default only `if (!a.plain …)`. The declared form
lives in host_ids.lock.json `aliases[].form` (7 host-form: 6 fxfilter + 1 scape; 29 plain; skeptic
correction), and the hello does not carry it (:1391-1404); host_id_ledger_check.py reads `form` 0
times. No plant publishes a wrong-range host alias. The save round trip (:1843-1878) sets by host id
only, so no second pass moves a key through an alias. Smoke runs in verify full only (:1635-1651).
**Minimal delta** Read `form` from the ledger (or publish it in hello) and check each alias against
it; a plant publishing one host-form alias with max+1; a second round-trip pass that moves one
plain-alias key after a load. Lines: 2 / 30.

### S4 — Declared load behaviour disagrees with code in 3 places
**Class** prose asserting a relationship. **Who** LEAD for the declarations; a load-to-test gate in or
beside the owned state_contract_check.py is HUMAN. **Status** NEW.
**Evidence** (a) tools/state_fields.json:627 declares `morph corner` host load "apply";
preview_plugin.cpp:2949 clamps to [0,1] ("apply-clamped" is a separate word) and drops corners where
`morph_resolves()` is false. (b) `preset` declares host "base", absent "zero" (state_fields.json:
444-449); :3003 clamps an out-of-range index silently, a behaviour with no word. (c) `fx` declares
"versioned" (:780-781) but the reader never reads the version (S5). MEASURED at state_fields.json:
37-60: 6 load_host, 2 load_patch and 5 load_absent words have empty definitions (13 of 20). The check's
own NOTE (state_contract_check.py:1489): load behaviour is not gated.
**Minimal delta** Define the 13 words; fix the three declarations (corner = apply-clamped plus
dropped-if-not-resolving; preset with a new `clamped` word; fx = consumed-unversioned or fix S5).
Lines: 5 / 30.

### S11 — Oversize and stream-error loads are refused silently
**Class** one rule with two implementations. **Who** LEAD. **Status** NEW to the audits; already
tracked as B719 stage B, H5 (ADR-418 lead reading, DECISIONS.md:14366: "every refusal a load makes is
loud"; continued at low priority by ADR-421 A1 ruling 9).
**Evidence** preview_plugin.cpp:2985 `if (got < 0) return false;` and :2988
`if (text.size() > 1 << 20) return false;` return with no note_load, load_report or frame; the
read_state refusal at :2993-3000 is loud, and smoke's PLANT_SILENT_REFUSAL guards only that path.
`1 << 20` appears 0 times in smoke.cpp and bridge_test.cpp.
**Minimal delta** Route both early returns through the refusal block with a reason; extend the
silent-refusal plant to an oversize chunk. Lines: 2 / 10.

### S2 — Three of four wavetable storage places, and WT-19's member, are declared nowhere
**Class** reachable but unrecorded · an exclusion with no expiry. **Who** LEAD (state_fields.json is
not owned). **Status** NEW.
**Evidence** docs/wavetable/CONTRACT.md:444-466 names four places: the host chunk's `tables`
dictionary, an exported preset file, the user library (WT-45, SPEC-WAVETABLE.md:252) and the table
preset (§3.4). tools/state_fields.json:222-383 has 9 writers, none the library, the exported preset or
the table preset; only `table dictionary` and `oscN.wt.table` are declared, unbuilt, under
shell.patch. Q1 (state_fields.json:195) admits WT-45's library is "held by no save here". WT-19
(SPEC-WAVETABLE.md:173) puts a per-oscillator `member` in engine state through S8; engine.if4 declares
none. S6 builds import and the library (ADR-421 A1 ruling 8) in the clean room, outside the census.
**Minimal delta** Add unbuilt writers `wt.library` (device scope), `wt.preset-file`,
`wt.table-preset`, and an unbuilt engine.if4 field `member` (WT-19; the 1.0 round drops it), so they
print as HOLEs every run. Lines: 0 / 60.

### S12 — Hosted-module state has no undo or branch rule
**Class** reachable but unrecorded. **Who** HUMAN (a ruling). **Status** STILL OPEN (10-29 M6, B577).
**Evidence** ROADMAP.md:7588 (B577): only the 4,096 B corner budget was ruled (ADR-401); "The undo
and branch rules and Arp's append-only lists stay open here". ADR-306 (DECISIONS.md:9926) has a save
rule for `draftFrom`/`pending.base` but no a → b → a result. GUI 3's `st` snapshot
(docs/design/gui3/device.js:74-78) holds no hosted-module state; its historytree test
(tools/labharness/gui3_seam_check.mjs:803-811) covers shell rows only. FX work is paused (ADR-421)
apart from S2 stages B/C, which lowers urgency.
**Minimal delta** A ruling (is "randomize all four" one step; is Sluice's revert one step; what does
a → b → a restore), then a historytree case for slot state. Lines: 0 / 20.

### CP-2 — TEST-PLAN's copy of the CPU-share table says K = 2; the ruling says K = 3
**Class** copies: a ruled table in two places, drifted. **Who** LEAD. **Status** NEW.
**Evidence** docs/wavetable/TEST-PLAN.md:91-94: "S7 and S8 the cells in the engine at K = 2".
docs/wavetable/CONTRACT.md:648 and :701: "K = 3 (ADR-388 #4a)"; DECISIONS.md:13504: "built with three
oscillators from the start". TEST-PLAN also drops the S6b row (CONTRACT.md:647). This is the current
focus lane (ADR-421).
**Minimal delta** Replace TEST-PLAN.md:92-94's list with "the shares are CONTRACT §5.4's table".
Lines: 3 / 1.

### D1 — ADR-427 L4's 12 unreferenced tool files: all present, and the list is wrong three ways
**Class** dead. **Who** LEAD for the deletions L4 rules (one PR each); deleting all six wavetable_s0
files is HUMAN (only five are on L4's list). **Status** STILL OPEN (10-10 L5, 11-10 #18, LINT-SPEC
target 6).
**Evidence** docs/standards/LINT-SPEC.md:101 lists them and :160 (ADR-427 L4) lets the lead delete
them. MEASURED at 952c3f7b: all 12 present; tools/lint/ absent. Truly unreferenced:
tools/scratch_b18_two_osc_matrix.cpp (premise at :6-12 gone; user_patch_bench.cpp:50 sets 1150),
tools/port_gap.py, tools/auhost/scripts/voices-1.json and voices-16.json. tools/quadrant_cost_bench.cpp
(1,313 lines) is not "truly dead": it produced the B648 figures ADR-390's WT-BUDGET was ruled on
(DECISIONS.md:13465, :13502, :13538; traces/2026-11-09-b648-timed-run.md), but L4 rules its deletion
and git keeps it. Three errors in the list: (a) tools/gen_random_roles_data.py is live
(docs/design/random-roles-lab.html:8, :199, :1273; docs/wavetable/INTEGRATION.md:304, :313, :512;
B644); (b) wavetable_s0 has 6 files, not 5: _common.py, imported by 4 of the 5 scripts, would be
orphaned; all six are the source of docs/wavetable/S0-RESULTS.md:5; (c) docs/armor/tolerances.json:
1130, 1139, 1454, 1463, 1472, 1481, 1490 register 7 tolerances in these files, and
tools/tolerance_registry_check.py:461-462 is red on "file … is gone" (its header :46-53 calls that a
weakening event needing a human ref), so the deletion PR must cite ADR-427 L4 as that ref. Row drift:
B691 (ROADMAP.md:7737) reads PROPOSED though L4 ruled its item 18 (only partly: bundle.js and design
rounds stay open); B648 (:7698) reads IN PROGRESS though done.
**Minimal delta** Delete scratch_b18_two_osc_matrix.cpp, port_gap.py, quadrant_cost_bench.cpp,
voices-1.json, voices-16.json (one PR each per L4), removing quadrant's 2 tolerance entries in the same
PR and citing ADR-427 L4. Give gen_random_roles_data.py an `UNWIRED: hand-run generator of
random-roles-lab.html` header. Keep wavetable_s0/ with an UNWIRED header (or, by the human's call,
delete all 6 after S0-RESULTS.md points at the last commit that holds them). Set B691 and B648 true.
Lines: 1,609 / 4 (the five files; skeptic correction from 1,585).

### DOC-1 — ADR-398's doc-drift fixes have not started; the cadence pause has no watcher
**Class** stale record (meta). **Who** LEAD. **Status** STILL OPEN.
**Evidence** DECISIONS.md:13651-13663 (ADR-398, 2026-11-14): item 1 archive ROADMAP's closed rows,
split DECISIONS; item 4 refresh README, engine2/README.md, h2/README.md, CHANGELOG.md, SESSION.md,
add CODEMAP.md and .claudeignore, draft §Domain; item 5 consolidate LIBRARY to ~30; item 7 the weekly
auditor stays paused while B683-B690 are open. ROADMAP.md:7729-7736: all of B683-B690 read only
`OPEN · § ADR-398`. MEASURED: docs/roadmap-archive/, CODEMAP.md and .claudeignore absent; LIBRARY has
76 entries. Since 2026-11-14 the only README commit is `02c142a4` (one Map row). SESSION.md, CHANGELOG,
engine2/ and h2/ READMEs last committed 10-29, 10-17, 10-16, 10-17. Skeptic: MEDIUM, as an umbrella
over DOC-2/9/10/11/12/13; its own new content is that the paused cadence has nothing watching.
**Minimal delta** Run B687 (DOC-2, DOC-6, DOC-9, DOC-10, DOC-11), then B683 (DOC-12), then B688
(DOC-13). Each row's status names its next step. Lines: none of its own.

### DOC-4 — About 25 ROADMAP status cells say "dispatched" or "in this PR"; every PR merged
**Class** stale record · truth contract. **Who** LEAD. **Status** STILL OPEN (10-29 M1).
**Evidence** MEASURED with `gh pr list` (#872 to #1571): 696 merged, 4 closed, 0 open. (a) "OPEN —
dispatched … BUILT … PR #n" with the PR merged: B340 (#839), B343 (#836/#838), B345 (#843), B348
(#848), B361 (#856), B366 (#863), B368 (#863), B372 (#869), B373 (#868), B375 (#871), B377 (#874),
B382 (#880-882), B383 (#878), B478 (#1085), at ROADMAP.md:7380-7422 and :7499. (b) B359 (:7399)
"OPEN — dispatched", but tools/sluice_hold_check.py is wired (verify:189). (c) B629, B630, B632
(:7685-7688) "an agent drafting/building"; #1410, #1424, #1425 merged 2026-11-06. (d) B700, B701
(:7746-7747) "Acceptance met", still OPEN. (e) B535, B536 (:7546-7547) "built (PR #1208/#1209)",
still OPEN (10-29 M1). (f) "in this PR" with no PR open: B368, B711, B723, B725, B733, B746, B748.
Skeptic: many of these rows also wait on the human's listen, so the fix is mostly restating the stale
prefix, not closing them.
**Minimal delta** One records pass restating each cell as DONE or "OPEN · awaiting <who/what>". Lines:
25 / 25.

### DOC-5 — Answered inbound mailbox files still say "filed, ball HYPERSAW"
**Class** stale record · mailbox protocol. **Who** LEAD (integrations/README.md:30-36: the resident
owns the front matter). **Status** NEW.
**Evidence** MEASURED by the skeptic's own front-matter parse of 178 files: 52 inbound files read
"filed" with ball HYPERSAW/horde; 29 are named by a horde reply's `in-reply-to` (the finder counted
30); 14 have no in-tree reply and are past respond-by (finder: 13). Examples:
integrations/arp/notice-chord-stream.md (answered by response-chord-stream.md, "status: answered");
integrations/bulwark/brief-cpu-rate.md (respond-by 2026-10-19); integrations/kiln/
brief-admission-adapters.md (2026-11-13); integrations/mangle/brief-admission-adapter.md (2026-11-20).
integrations/README.md calls an answered thread still reading the old ball "a lie the tree can
disprove". tools/mailbox_delivery_check.py checks outbound filings only.
**Minimal delta** In the 29 answered files set status answered, add `answered_by: <reply id>`, set
ball to the reply's; triage the 14 overdue into replies or "answered in ADR-n" notes. Optional new
check (ungated, ADR-180 §1): red when a file stays "filed" after a reply names it. Lines: 60 / 95.

### DOC-8 — The module cutoff passed during the FX pause with no ruling
**Class** doc drift · an exclusion with no expiry. **Who** HUMAN. **Status** NEW.
**Evidence** DECISIONS.md:8369 (ADR-236): "The module cutoff is Friday 2026-12-11. A module's MUST
rows are judged on that date." DECISIONS.md:14442 (ADR-421 ruling 3): later stages and hosting new FX
modules pause. docs/H2-PLAN.md:1698: "How that pause meets the module cutoff is not settled in the
records." No DECISIONS line after 14400 mentions the cutoff; ADR-423 (:14753) keeps FX paused without
addressing it. The date is still stated as upcoming in README.md:390, H2-PLAN.md:1656 and :1689, two
mailbox respond-bys (kiln, mangle) and DECISIONS.md:10410 (B592).
**Minimal delta** The human rules: judge now, move the date, or suspend until FX resumes. The lead
corrects the four documents and two threads in one records PR. Lines: 6 / 10.

### DOC-6 — The landing page index.html breaks its own same-PR card rule
**Class** doc drift · a hand list beside a directory. **Who** LEAD. **Status** NEW.
**Evidence** index.html:15-17: "Every ingest ADR now adds its card here in the same PR"; :144 "Last
verified against the tree: 2026-09-16". reference/ has 20 entries; no card for reference/subosc.html
(ADR-178), reference/scalpel/ (ADR-184), reference/quadrant/ (ADR-384), reference/tablecaster/
(ADR-386). :101 marks STATION "CANDIDATE" (docs/PARKED.md entry 22 removed it). :48-51 calls gui2
"the current shell" and does not link docs/design/gui3.html. TABLECASTER is parked (PARKED.md 25).
All links resolve.
**Minimal delta** Add the 4 cards and a GUI 3 card; mark STATION and TABLECASTER parked, SCALPEL
"out (ADR-424)"; re-date :144. Better: generate the reference cards from reference/ as
tools/gen_lab_index.py does for labs. Lines: 3 / 22.

### DOC-7 — docs/H2-PLAN.md has none of ADR-422 to ADR-430
**Class** doc drift. **Who** LEAD. **Status** NEW.
**Evidence** docs/H2-PLAN.md:3-4: "Last verified 2026-12-06 ... rows through B730, ADRs through
ADR-421 with A1 and A2". Today: B748, ADR-430 (ADR-421 at A8), GUI-86. ADR-422 to ADR-430 each have 0
mentions (ADR-424 SCALPEL out, ADR-425 structure chart, ADR-428 factory tables, ADR-429 modularity,
ADR-430 gain staging). :1656 and :1689 state the cutoff as upcoming.
**Minimal delta** One paragraph per ADR 422-430, the parts-table rows they touch, a new verified line;
regenerate docs/design/h2-plan-map.html in the same PR (CP-12 then holds them). Lines: 10 / 40.

### DOC-9 — SESSION.md's numbering line is 200 rows and 160 ADRs stale
**Class** stale record · duplicate-id risk. **Who** LEAD. **Status** STILL OPEN (10-29 M9).
**Evidence** SESSION.md:1 "closed 2026-10-29"; :57-58 "next ROADMAP row B544, next ADR ADR-271, next
records branch lead-records-314". MEASURED: highest B748, ADR-430, GUI-86. Last commit `fa7788ad`
(2026-10-29). B147 and B155 are each duplicated (pinned in roadmap_check KNOWN_DUPLICATES), so the risk
is real.
**Minimal delta** Rewrite SESSION.md at the next close; at minimum delete the "Carried from
2026-10-22" block and the numbering line (:36-60). Lines: 60 / 20.

### DOC-10 — CHANGELOG [Unreleased] has been empty since 2026-10-17
**Class** prose asserting a relationship. **Who** LEAD. **Status** STILL OPEN.
**Evidence** CHANGELOG.md:5-6: "Each line is one merged change set and cites its trace"; :14-19
[Unreleased] holds only the licence note; last commit `14c3098a` (2026-10-17). MEASURED with gh: 230
PRs merged in November, 29 so far in December, plus late October.
**Minimal delta** Restate the header to say what the file is now (legacy release notes; horde 2's
notes at the 1.0 cut), or add one line per H2 milestone. Lines: 3 / 15.

### DOC-11 — engine2/README.md and h2/README.md predate ADR-387
**Class** doc drift. **Who** LEAD. **Status** STILL OPEN (11-10 #13).
**Evidence** engine2/README.md:5 "Nothing is built yet" (true of this tree; no pointer to the
clean-room build, B502, or the wavetable stages, B728); last commit `f9fd842c` (2026-10-16).
h2/README.md:9-19 sets out "horde's swarm driving SCALPEL's blades"; :22 is a 3,487 B single-paragraph
"Last verified: 2026-10-14" (skeptic correction from 4.3 KB). Neither mentions wavetables, ADR-421 or
ADR-424.
**Minimal delta** A dated status paragraph in each (what the directory holds, where the build lives,
the ADR-387/421/424 consequences); move h2/README.md:22's B460 evidence to its trace. Lines: 25 / 20.

### DOC-12 — ROADMAP.md is 2.26 MB and still opens with July status blocks
**Class** stale record · consolidation. **Who** LEAD (ADR-398 item 1 sanctions the tool updates).
**Status** STILL OPEN (11-10 finding 6 step 2).
**Evidence** MEASURED: ROADMAP.md 2,263,353 B (ADR-398 measured 2,130,250 B; DECISIONS.md:13655);
DECISIONS.md 1,611,536 B (was 1,291,413 B). docs/roadmap-archive/ absent. ROADMAP.md:5-7 hold
"Status (2026-07-21)" and "(2026-07-18)"; :7016-7040 "PRIORITY TRACKS (human 2026-09-05)" sits above
the queue, listing "FX final form" first (it says "not in order", :7018) with no historical note,
while ADR-421 made the wavetable the focus and paused FX.
**Minimal delta** B683 as ruled: move closed rows (about 929 KB per ADR-398) and the pre-September
narrative to docs/roadmap-archive/; split DECISIONS by hundred with an index; replace :5-7 and the
PRIORITY TRACKS block with a pointer to ADR-421 and H2-PLAN; tools that read either file learn the
archive in the same PR. Lines: about 2,800 moved out of ROADMAP.md (into the archive, not deleted) /
40.

### DOC-13 — LIBRARY.md holds 76 lessons against its own limit of about 30
**Class** consolidation: knowledge loop. **Who** LEAD (ADR-398 item 5; the human reviews the merge
list). **Status** STILL OPEN (11-10 #14). CP-15 is merged here.
**Evidence** MEASURED: LIBRARY.md 133,606 B, 76 `^[L` entries; INDEX.md 17,277 B, read in full at
every ORIENT; both last committed `17af8831` (2026-10-29). CLAUDE.md's knowledge loop: consolidate past
~30. L0004 (LIBRARY.md:16) and L0044 (:103) are the same lesson (a stacked PR merged into an
already-merged base strands its work). The detector-calibration family overlaps (L0016, L0017, L0024,
L0032, L0033, L0039, L0059). B688 OPEN (ROADMAP.md:7734).
**Minimal delta** B688 as ruled: an Opus merge pass with one-line tombstones so the group scope's
`horde#Lxxxx` back-links still resolve; merge L0044 into L0004; fold the calibration family; update
INDEX atomically; the human reviews the merge list first. Lines: 110 / 40.

---

## LOW

Each entry: evidence, then minimal delta. Skeptic corrections are inline.

**G5 — Wavetable lab sync self-checks run only on a click.** LEAD, NEW. Uncovered behaviour · prose
asserting a relationship. docs/wavetable/lab/wavetable-lab.html:1895 "Run sync self-checks" button;
:2488-2568 the B661 offline renders (ratio 1 vs the old sync-off path, with must-differ controls).
ADR-389/B661 (ROADMAP.md:7709) rule "1x bit-identical to no sync". tools/labharness/
wavetable_lab_check.mjs:11-17 gates only linGainSelfCheck (B748); SYNC_CHECKS/B661 appear in 0 tools.
"no Math.random anywhere" (:46, :2747) is prose only. Lowered to LOW: the binding is the engine's,
which lives in horde-wavetable. *Delta:* run the B661 checks headless in the rig gui3_browser_check
uses (OfflineAudioContext; HOLE exit 3 with no browser) and ban `Math.random` calls in the lab's
scripts with a plant. **Not** Date.now: the lab's DSP-load timing uses it legitimately (:942, :1013,
documented at :2756). Lines 0 / 60.

**G9 — The WIRED/UNWIRED census misses 8 check files.** LEAD, STILL OPEN (10-29 L6, 11-10 #15).
tools/test_table_check.py:186-187 globs tools/*_check.{cpp,py,mjs} and tools/labharness/*_check.mjs.
Outside it: tools/patchspace/{dependency_tree,fidelity_scan,listening_pass,metrics}_check.mjs (wired,
verify:721, 1002, 1019, 1039), tools/{gui_webview,identity_store}_check.mm (wired, verify:1530, 1547),
docs/design/demo/{fx_chain,sources}_check.mjs (UNWIRED, with reasons). listening_pass_check.mjs and
both .mm have no declaration in their first 40 lines. MEASURED today: 158 WIRED + 1 UNWIRED = 159 of
167 tracked check files. *Delta:* glob `git ls-files '*_check.cpp' '*_check.py' '*_check.mjs'
'*_check.mm'` minus libs/; teach wired_checks() the `node tools/patchspace/` and .mm shapes; add the
three declarations. Lines 3 / 10.

**D2 — CMakeLists.txt calls 12 wired checks "NOT in ./verify" / "UNWIRED".** LEAD, STILL OPEN (10-10
M4; 10-29 L6 counted 3; LINT-SPEC target 1 counts 4). G10 merged here. Eight comment sites, each
confirmed against verify: CMakeLists.txt:503 statefix (verify:1147), :506 undo (:1141), :515 polarity
(:1162), :527 ncap (:1497), :548 tseed (:1498), :556 paramclass (:1477), :783 "ALL SIX ARE STANDALONE
AND UNWIRED" (alias, sr, blocksize, stability, denormal run at :1487-1491; only cpu_check is unwired),
:845 station (:1813). test_table_check reads tool headers only, so CMake prose is unguarded. *Delta:*
rewrite the 8 blocks as "wired: ./verify full" (or delete the wiring sentence and let the tool header be
the one copy). Comment-only. Lines 24 / 12.

**G11 — test_table_check's own WIRED declaration is its docstring example.** LEAD, NEW.
tools/test_table_check.py:38 `       WIRED: <where>          or          UNWIRED: <reason>` is the only
line in its first 40 that DECL_RE (:103) matches (MEASURED), so it passes rule 5 with body
"<where> or UNWIRED: <reason>". Right by accident: it is wired (verify:394). The selftest (:155-175) has
no example-line case. *Delta:* prefix the example with "e.g." and add a real `WIRED: ./verify fast`
line; add a selftest case where a body with `<` placeholders fails. Lines 1 / 4.

**G12 — intent_check's floor is 24 against 32 fixtures.** LEAD, NEW. tools/intent_check.cpp:2599-2601
is red only below 24 manifest lines (:2571). The generator makes 32 (gen_intent_goldens.mjs: 28
top-level CASES.push plus one inside a 4-way forEach at :583; the check's own comment at :475 says 32);
the floor came in `074599a5` (2026-09-18). 8 fixtures (25 %) could vanish green.
tools/parity_floor_check.py:66-78 GATES omits intent_check. *Delta:* pin the floor at 32 (not "read it
from the manifest", which is the thing that would shrink) and add intent_check to parity_floor_check.
Lines 1 / 3.

**G14 — The armor dashboard has one colour.** HUMAN, STILL OPEN (11-10 #10). MEASURED:
`armor: 0/12 green, 12 partial, 0 hole; signatures 0/7 green, 5 partial, 2 hole; security 0/4 green,
4 partial`. catalogue.json: 17 partial under B448, 4 under B446, 2 holes under B448; last changed
`75ce805e` (2026-11-30). docs/armor/README.md:25-26: `expires` required only for holes. *Delta:* each
partial row's gaps get their own ROADMAP id and date; armor_coverage_check shows an undated partial as a
hole. The cadence is the human's. Lines 0 / 15.

**G15 — admission_check can print "every control fired" over one that did not.** LEAD, STILL OPEN
(10-29 M5, the control half). tools/admission_check.py:437-438 verdict() returns FAIL before checking
controls (:439-440); a row whose failures are all PINNED raises no red (:536-543); :574-576 prints
"GREEN (... every control fired" unconditionally. Latent: PINNED is empty (:195-199). *Delta:* any
unfired control makes a row NOT PROVEN whatever its failures; the GREEN text becomes conditional; a
control where a pinned row's plant is disabled must go red. Lines 2 / 8.

**G16 — parity_check has no "golden is not silent" floor.** LEAD, STILL OPEN (11-10 #19).
tools/parity_check.cpp:131-147 judges only `rms < kEps`; spectra_check.cpp:137 also requires
`refRms > 1e-4`. Its verbatim twin h2_swarm_parity_check shares the gap. HYPOTHESIS whether any golden
is silent (goldens not regenerated). Legacy, frozen. *Delta:* accumulate the golden's RMS per scenario
and FAIL below 1e-4, with an allow-list for intentionally silent scenarios and a planted all-zero golden
as control. Lines 0 / 8.

**G17 — filter_fidelity_check counts a throwing plant as caught.** LEAD, STILL OPEN (10-29 L5).
tools/labharness/filter_fidelity_check.mjs:292 maps any non-anchor exception to MOVED (caught++ at
:293); :318, :342, :397, :434 turn an exception into a non-empty `bad`, also caught. ADR-307 moved the
filters to Weir, so the gate's future is open. *Delta:* caught only when the check itself reports the
moved row; any other exception prints and fails (name any plant that is meant to throw). Lines 5 / 10.

**G18 — legacy_gate.py's premise is stale.** LEAD (docstring); deleting the wrapper is HUMAN. NEW.
tools/nightly/legacy_gate.py:4-11 says rtsan_check and tsan_stress_check report a skip only by
"SKIPPED"; today rtsan_check.py:186-187, tsan_stress_check.py:164-165 and h2_engine_rtsan_check.py:
193-194 print `KIT-GATE skipped:` themselves, so the wrapper emits a duplicate. jobs.json:18, :24 route
through it; nightly_check.py:109-118 tests it. *Delta:* correct the docstring to "kept for any gate
without its own KIT-GATE line". Lines 0 / 2 (deletion alternative: 40 / 0).

**G20 — glide_check's scenario table copies the generator's by hand.** LEAD, NEW.
tools/glide_check.cpp:80-125 builds the list in code; its own comment at :111-113 (skeptic line fix,
not :100-102) admits "This table duplicates the generator's by hand (recorded, not fixed)". A missing
golden FAILs (:144); an extra one is never read. parity_floor_check has no glide entry. Wired at
verify:1834. *Delta:* list the golden directory and FAIL on any `*.golden` not read. Lines 0 / 10.

**CP-1 — Four parsers of "what ./verify runs".** HUMAN (rewrites four gates and widens a census), NEW.
tools/test_table_check.py:91-121 (no comment strip; narrow python/node shapes),
tools/armor_coverage_check.py:78-100 (strips comments, takes flags and subdirs),
tools/golden_registry_check.py:231-253 (a third regex set, lowercase subdirs), tools/sanitize_oracles.sh:
33-42 (embedded Python; reads only compiled oracles). armor_coverage_check.py:76-77 says they read "the
same shapes", which is false. MEASURED (skeptic): armor's verify_runs = 194 names, wired_checks = 169,
all 169 inside armor's set; after removing shell function names armor counts on purpose
(FUNC_CALL_RE, :106-108), about 21 tool names differ (finder said 27), including the 4 wired patchspace
checks, h2_ab, engine2_differential and the golden generators. No comment-only name today (latent).
*Delta:* one `verify_invocations(text)` in armor_coverage_check.py imported by the other three (keeping
their extras), plus a control that a name only in a comment does not count. Lines 35 / 12.

**CP-3 — Scape's parameter law exists twice.** HUMAN (reverses a documented GUI-session rule under
ADR-336), NEW. tools/rack/law/scape.json marks verb.decay, verb.lowCut, verb.modRate, verb.inHP,
verb.inLP, verb.spinRate, verb.glideTime "log"; docs/design/gui3/shell-data.js has `law: lin` for all 7
(MEASURED). tools/gen_gui3_controls.py reads tools/rack/law 0 times. docs/design/gui3/README.md:52
(skeptic line fix) states a deliberate rule: undeclared laws are not filled in, shown linear and marked.
Two vendored pins differ: docs/design/gui3/vendor/scape.manifest.lock.json at `70aa924` vs
tools/rack/pins/scape.pin `8350fb8` (key sets equal, 29 = 29). PLAUSIBLE, not traced: once GUI 3 drives
fx/N keys a knob would show linear while the rack plays log; today the preview strip shows host v
(bridge_core.h:77). *Delta:* the generator takes a row's law from tools/rack/law/<module>.json when the
manifest declares none; re-vendor Scape at the rack's pin or record why they differ. Lines 2 / 15.

**CP-4 — The preview's D.2 morph rows and their test are hand copies.** LEAD (tightens), NEW.
tools/engine-preview/morph_core.cpp:22-38 transcribes SPEC-ENGINE D.2 (morph_core.h:7-10 admits it);
bridge_test.cpp:174-177 hard-codes 13 default v literals and :192-194 the ranges and laws. A D.2 regen
of shell-data.js (gen_gui3_controls.py:1021) leaves the two C++ copies agreeing and the test green.
MEASURED today: all 13 values and 4 ranges/laws equal. Transitional (rows move to the lockfile).
*Delta:* bridge_test reads the morph rows from shell-data.js at run time; better, kRows becomes a
generated header. Lines 20 / 15.

**CP-5 — Three probes carry a verbatim copy of notefuzz_scaffold.inc.** LEAD, NEW. MEASURED by diff
against the .inc's lines 1-80: paramfunc_smoke.cpp:14-93 0 differing lines, paramleak_probe.cpp:31-110
0, notefuzz_check.cpp:32-111 2; the copies name their host "notefuzz_check". measure_fx.cpp:92 includes
the .inc and also defines mulberry32 at :132-140. *Delta:* `#include "notefuzz_scaffold.inc"` in the
three; drop measure_fx's second RNG for mrand. Bit-identical. notefuzz_check is a gate (verify:1507);
behaviour kept. Lines 245 / 4.

**CP-6 — ./verify runs gates three ways and restates tool headers.** HUMAN (`./verify` is protected),
STILL OPEN (10-29 L1; skeptic correction from NEW). MEASURED: 7 tgate invocations plus 11 plain `gate`
calls (skeptic correction from "17 tgate"), fast_run for 5 background gates (:104-121), about 40
hand-rolled `> /tmp/x.$$ 2>&1 || { …; ok=1; }` blocks and 14 `command -v node` guards with no timing;
the timings record covers about 11 of roughly 72 fast gates. 1,161 of 1,888 lines are comments.
verify:622 "twelve filter types" against filter_fidelity_check's printed "20 types × 7 checks" (the
"twelve" may count types, not rows; D13 counts it). *Delta:* every gate through tgate (or a node_gate
on it that keeps the "node missing: NOT RUN" line); each block comment to one line plus "see <tool>
header". Lines about 400 / 40 (estimate).

**CP-7 — mulberry32 is written 31 times outside the labs.** LEAD, NEW. MEASURED (`git grep
0x6D2B79F5`): 24 sites in 23 files under tools/, 3 in src/ (force_core.h:50, morph_core.h:24,
gui2.html:5100), 4 in h2/ (js.h:75, harness.h:92 "A copy on purpose", razor_core.h:114,
h2/cores/swarm/force_core.h). Exported copies: tools/h2_scenarios.mjs:21, h2_fuzz_check.mjs:488,
h2_soak_check.mjs:412, engine2_differential.mjs:89, patchspace/space.mjs:51; hash32 identical in
h2_fuzz_check.mjs:496, h2_soak_check.mjs:420, patchspace/gen_dependency_tree.mjs:414. The stated reason
(h2_fuzz_check.mjs:154-158: importing space.mjs evaluates lab text) does not apply to a leaf module. No
copy has drifted. *Delta:* tools/seeded.mjs and tools/seeded.h, imported by the tool copies; leave cores
and frozen legacy alone. Bit-identical. Lines 120 / 25.

**CP-8 — Python check helpers are copied and behave differently.** LEAD, NEW. strip_comments:
choc_patch_check.py:467 string-aware, keeps lines; playbook_check.py:135 collapses a block comment to
one space, shifting check_determinism's line numbers (:140-147); param_id_lock_check.py:62 and
gen_gui3_controls.py:1231 not string-aware. compiler() byte-identical in embedded_page_policy_check.py:
28, nan_latch_check.py:36, paste_cap_check.py:102. git() defined 11 times. *Delta:* tools/checklib.py
(string-aware strip that keeps lines, compiler(), git(cwd, *args)); **not** purely behaviour-preserving
for param_id_lock and playbook, so run their selftests before and after. Lines 70 / 30.

**CP-9 — 11 FFTs, 3 WAV decoders, 4 WAV encoders.** LEAD, NEW. FFT at
blep_alias_incommensurate_probe.cpp:56, measure_alias.cpp:105, engine-preview/demo_render.cpp:319,
quadrant_cost_bench.cpp:132, click_detector.mjs:165, engine2_differential.mjs:181, labharness/
reverb_check.mjs:158, station_check.mjs:161, subosc_check.mjs:117, patchspace/metrics.mjs:156,
src/hypersaw_clap.cpp:6486. Decoders: click_detector.mjs:394, auhost/analyse.mjs:25-48 (any 32-bit
extensible read as float, :36), h2_ab.mjs:180. Encoders: h2_ab.mjs:169 and engine2_differential.mjs:357
at 8388608, patchspace/os_quality.mjs:184 at 8388607, fidelity.mjs:300 16-bit at ×32767. *Delta:*
tools/wav.mjs (readWav + one encodeWav24 at 2^23) and an exported fft; leave reference-derived labs.
Unifying on 2^23 changes os_quality's output by one LSB of scale; say so. Lines 150 / 40.

**CP-10 — The parameter v-law is inverted in six places.** LEAD for the tool half; the demo-host.js
half is the GUI session's (docs/design/**). NEW. gen_gui3_controls.py:209-221 is the shared inverse
(patch_check.py:53 imports it). Others: docs/design/demo/demo-host.js:34-42 (no off-zone case),
wt-api.js:24-26, engine-preview/morph_core.cpp:87-94, smoke.cpp:1342-1346 (log/lin, no clamp unlike
law.h:47-51), morph_probe.cpp:102. No disagreement on today's rows. *Delta:* demo-host.js takes the
generator's inverse (note to the GUI session); smoke keeps its independent copy (oracle independence)
but says so and clamps as law.h does. Lines 15 / 12.

**CP-11 — roadmap_check's GUI-owned rows are a hand copy.** LEAD for parsing the Owns line;
adding handed-over rows is HUMAN (it loosens the rule on them). NEW. DOC-20 merged here.
tools/roadmap_check.py:35-37 GUI_B_ROWS, 15 ids, mirrors docs/design/CLAUDE.md:16, which also grants
"any row the lead hands over by a note in that row"; B699 (ROADMAP.md:7745) and B721 (:7767) carry such
notes. Parsing the Owns line fixes the copy but still cannot see those notes. Impact near nil: is_gui
(:46-47, used :122-128) only lets a malformed GUI row wait in roadmap_gui_pending.txt. *Delta:* parse
the ids from the Owns line (as known_duplicates does, :40-44) with a control. Lines 2 / 6.

**CP-12 — The plan map's parts table is held only by an in-browser check.** LEAD (adds a check,
ADR-180 §1), NEW. docs/design/h2-plan-map.html:26-28 says self-check 4 keeps it equal to
docs/H2-PLAN.md; checkDoc (:669-678) runs only over HTTP; only serve_labs.py references the page.
MEASURED by the finder in node: "the doc's parts table matches all 58 nodes" (not re-run by the
skeptic). *Delta:* a ~20-line node leg in verify fast running DATA/parseDocTable/checkDoc against
H2-PLAN.md, with a planted status change as control. Lines 0 / 25.

**CP-13 — gui2 hand-copies the shell's id layout; one bound disagrees.** LEAD by verdict, but it
edits the frozen legacy source, so it rides with the D8/D9 sanction. NEW. gui2.html:3405 refuses mod
destinations 161..178; the shell's modRouteAllowed refuses 161..177 (hypersaw_clap.cpp:4126); id 178 is
stepped (:640) so the shell refuses it anyway. gui2.html:2305 OSC_STRIDE = 1000 and :2313 SUB_ON_ID =
4015 are literals of shell constants. src/gui/hypersaw_gui.h:89 kVizOsc = 2 "mirrors" kNumOsc (:844),
no static_assert; :6278 loops kVizOsc. *Delta:* static_assert beside :845; align gui2's bound or note
why. Lines 1 / 2.

**CP-14 — js::, Mulberry32 and EventLog written twice in h2.** LEAD, NEW. h2/engine/js.h:33-70 vs
h2/cores/scalpel/razor_core.h:76-108 differ only in comments and namespace (js.h alone has frac and
toInt32); Mulberry32 and EventLog in both; h2/engine/blade.h:4 says "Copied from …razor_core.h". Each is
parity-gated (verify:1212, :1228); nothing holds them equal. SCALPEL is out (ADR-424). *Delta:* no core
edit; a comment in each naming its twin; retire with SCALPEL's core. Lines 0 / 2.

**CP-18 — Two byte-identical copies of support.js.** HUMAN (file deletion), STILL OPEN (09-19 L1;
skeptic correction from NEW). docs/design/logo/support.js and docs/design-system/support.js: one blob
(`cb009b69`), 69,150 B. The logo copy exists for docs/design/logo/text-distortion-reference.dc.html.
Skeptic: ADR-117's "one copy, not two" (DECISIONS.md:2965-2971) is about hp-support.js vs support.js,
so no ruling is contradicted. *Delta:* point the logo page at ../../design-system/support.js, delete the
copy, update tools/license_inventory.json:163,171 and docs/LICENSES-THIRD-PARTY.md:19. Lines 1 / 1.

**CP-19 — The design master's 1.5 MB bundle is tracked twice.** HUMAN (ADR-336's chain), STILL OPEN
(10-29 L4, 11-10 #18). docs/design/arp-face/bundle.js 1,496,487 B vs
docs/design-system/master/components/bundle.js 1,496,373 B (1 differing line, the vendor stamp);
bundle.css 176,542 vs 176,428 B. design_vendor.py and design_chain_check hold them equal: weight, not
drift. *Delta:* labs load the master directly (about 1.67 MB less), or keep the chain and record why.
Lines 2 / 5.

**CP-20 — engine2's bank equals the SCALPEL reference bank; no check holds it.** LEAD, NEW.
engine2/data/bank/presets.json and reference/scalpel/data/presets.json: one blob (`7b9d55ef`),
112,537 B. Skeptic: the provenance **is** recorded (traces/2026-10-16-b497-reference-renders.md:12),
but no gate compares them, and golden_registry_check.py:135's "asserted equal to its source" overstates
what the static check does. *Delta:* record source path and sha256 in engine2_cleanroom_check.py's DATA
comment (not inside engine2/, which the clean-room rule keeps free of old identifiers), and correct
golden_registry_check's comment. Lines 0 / 3.

**CP-21 — The filter lab's cost figures are two hand-typed tables.** LEAD via the GUI session
(docs/design/**), STILL OPEN (10-29 M3). docs/design/filter-lab.html:2160-2163 COST_CPP and :2164-2168
COST_ROWS; svf24 0.97 against a row max of .997 while svf12 0.75 ≈ its max .754, so no single rule.
ADR-307 moved filter DSP out. *Delta:* derive COST_CPP by a stated rule, or mark the lab frozen under
ADR-307 (the likelier route). Lines 4 / 3.

**D3 — h2/ awaits a retirement trigger nobody owns; auhost is missing from the list.** LEAD for the
row; adding auhost to ADR-426 D15's list is HUMAN. NEW. MEASURED: h2 headers, harness and mjs 9,492
lines; tools/h2_* plus measure_h2_* 12,220; 78 verify lines name h2. The only h2 include outside h2's
tooling is tools/auhost/auhost.cpp:106 (razor_core.h); tools/engine-preview includes nothing from h2/.
Retirement is ruled: ADR-424 D7 (DECISIONS.md:14794) and ADR-426 D15 (:14865, "only after the new
engine's fuzz has an output bound whose plant fires"). B732 acceptance (1) (ROADMAP.md:7778) and
TEST-STANDARD.md:320, :542-544 carry the trigger; no row owns checking it. D15's list omits auhost. The
blade half is 2,447 lines; verify:1187-1218 renders 386 scenarios for it every `full` run. *Delta:* one
ROADMAP row carrying D15's trigger as acceptance and the full set (h2/**, 13 tools, their verify lines,
7 armor rows, tools/auhost). Nothing deleted until the trigger fires. Lines 0 / 0 now; about 21,700
when the trigger fires (counted in the budget's "ruled, waiting" line, not here).

**D4 — 15 legacy probes compiled by every build and run by nothing.** HUMAN, STILL OPEN (10-10 L4).
MEASURED: add_executable targets with 0 verify and 0 workflow references (CMakeLists.txt line, length,
last commit): registry_dump :422 (176, 08-11), corner_probe :599 (185, 09-19), enable_probe :601 (58,
08-21), shell_bench :605 (67, 09-17), save_bench :610 (532, 09-21), glidepath_probe :621 (185, 08-22),
tailprobe :623 (86, 07-30), paramfunc_smoke :626 (160, 07-29), paramleak_probe :629 (208, 07-29),
ratchet_probe :660 (300, 08-25), robustness_matrix :680 (312, 09-10), pitch_probe :688 (69, 09-11),
morphscope_probe :694 (133, 09-03), bendsweep_probe :731 (186, 09-17), gain_probe :869 (179, 08-25):
2,836 lines. CMakeLists.txt:654-659 calls two of them scratch. Caveats: denormal_check.cpp:22, :185 and
stability_check.cpp:6 hand "the timing half" to robustness_matrix (a coverage hole of its own); ADR-426
D16 (DECISIONS.md:14866) defers legacy-shell cleanup to one ruling. *Delta:* a ruling to delete the 15
and their stanzas (keep render_neutral_digest), or a one-line `--help` smoke row so "builds" becomes
"starts". Lines 2,836 / 0.

**D5 — SWARM-FX's delete trigger cannot fire.** HUMAN, STILL OPEN (10-10 L4). docs/PARKED.md:27
(entry 21): delete when E1 folds into the rack (B50). B50 is DONE, the legacy rack holds notch_core
(fx_rack.h:30) but not filter_core, and legacy is frozen, so the trigger cannot complete.
src/swarmfx_clap.cpp, swarmfx_entry.cpp and .h (476 lines) build CLAP, VST3 and AUv2
(CMakeLists.txt:343-355, :237); registry_dump links it (:423). *Delta:* delete (with registry_dump's
leg), or set a new revisit trigger. Lines 476 / 0.

**D7 — osc_preset.h and svf_core.h: unused cores, still gated.** HUMAN (removing gates), NEW.
src/osc_preset.h (83) included only by tools/preset_check.cpp:23; src/svf_core.h (87) only by
tools/svf_check.cpp:16 (and a comment transcription in filter_cost_bench.cpp:80).
hypersaw_clap.cpp:10375-10382 says the wiring "is NOT here yet". B20 and B81 are SUPERSEDED (ADR-395).
verify runs svf_check (:1471) and preset_check (:1767); svf_check is armor R10's gate
(catalogue.json:89). *Delta:* delete both cores, both checks, their stanzas and verify lines; re-point
R10. Lines 490 / 0.

**D8 — Four src headers say "not wired" about seams that landed.** HUMAN (ADR-186 §1's freeze),
NEW. src/glide_core.h:25 (wired `3db23b61`, 2026-08-19), src/mod_core.h:31 (`7ce01ae9`,
2026-08-27), src/intent_core.h:34-36 (`c9b1c91b`, 2026-09-18), src/station_core.h:4-5 "NOT in
`./verify`" (`b783f135`; its "not wired into the shell" half is still true). Skeptic: the h2 twin of
glide_core.h is not byte-identical (namespace at :34); it is held by h2_lift_check.py:63 and the
src_blob pin at h2/cores/swarm/lift-ledger.json:9, so an edit needs a re-pin (as B454 item 9 did).
*Delta:* four comment edits plus the re-pin, under a comment-only sanction. Lines 8 / 4.

**D9 — Twelve uncalled functions in src/.** HUMAN (freeze; ADR-426 D16), STILL OPEN for 5 (10-10
L1), NEW for 7. MEASURED with `git grep -w`: fx_rack.h:274 typeOf, :373 shadowTypeOf, :564
processSlotWet; undo_tree.h:192 depthOf; time_core.h:374 bandTime; hypersaw_clap.cpp:1019
routingRowOfIndex (uncalled since `45fa86e8`), :7093 resetCorner (since `1dadf9cd`); filter_core.h:241
bandEnergy; swarmalator_core.h:212 spatialAngle; station_core.h:368 setTableSample, :403 noteOffSlot,
:410 activeVoices. *Delta:* about 40 lines in one render-neutral legacy PR. Lines 40 / 0.

**D10 — Two harness headers say the selftest is not in ./verify.** LEAD, NEW. h2/harness/
selftest.mjs:6-9 and tools/engine_enrolment_check.py:58-62; verify:1324 runs it (`c7dc9ab1`,
2026-10-11); the green line (:560) and h2/harness/README.md:222 already say so. *Delta:* "the selftest
runs in verify full (c7dc9ab1)", not a second `WIRED:` token (the file has one at :4). Lines 9 / 2.

**D11 — The lab index calls gui.html the shipped default.** LEAD (notify the GUI session), NEW.
tools/gen_lab_index.py:165-166 and docs/design/index.html:45-46; CMakeLists.txt:143 makes gui2 the
default; `79c05208` (ADR-113, 2026-08-23) demoted gui1. *Delta:* fix the two labels; regenerate (the
diff may carry other card changes). Lines 2 / 2.

**D12 — Five uncalled helpers in tools/.** LEAD, NEW. MEASURED with `git grep -w`:
engine-preview/smoke.cpp:1435 slot_key, patch_check.py:248 _is, feedback_scan.mjs:169 ringsAtEnd,
golden/gen_intent_goldens.mjs:206 finalsAt; h2/harness/harness.mjs:376 renderStream (exported, no
importer; goes with D3). Checked live: conformance_check.cpp:211 quiesce, weirModule,
passthroughModule, the vst3_save_bench overrides, serve_labs.list_directory. *Delta:* delete the first
four. Lines 22 / 0.

**D13 — ./verify describes five past shapes of itself.** HUMAN (protected), STILL OPEN (10-10 M8).
verify:154-156 "day-zero ... The real L0 suite lands in Phase 1"; :622 "twelve filter types"
(filter_fidelity_check prints 20 × 7); :1069 "Phase 0"; :1489 "pan motion reported, B151"
(blocksize_check.cpp:25-30: gated); :1745 pan motion "a KNOWN exclusion … pending" (ADR-177 §1 ruled
it; subdiv_check prints "no exclusions"). *Delta:* five comment edits under a sanction. Lines 10 / 5.

**D14 — A published measurement's source has no build target.** LEAD, STILL OPEN (10-10 L5).
tools/blep_alias_incommensurate_probe.cpp:1 "SCRATCH tool, not wired into CMakeLists"; cited by
docs/MEASUREMENTS.md:40; one tolerance at docs/armor/tolerances.json:617. *Delta:* one
UNWIRED-documented CMake target, declared above the sanitizer and /STACK loops, recorded with
`build_flags_check --append` (build_flags_check.py:44-46). Fix G2's M_PI hits in the same PR. Lines
0 / 5.

**D15 — A stray root audits/ directory.** LEAD (move); deleting is HUMAN. STILL OPEN (09-19 L6, 10-10
M10). audits/2026-08-13/seams.yaml (650 lines, `06ee5eb4`, 2026-08-14) is the only tracked file there;
referenced only by docs/audits/2026-09-19-repo-audit.md:479-481. engine2_cleanroom_check.py:67-69
denies both audits/ and docs/, so its verdict is unchanged. *Delta:* `git mv` to
docs/audits/2026-08-13-seams.yaml. Lines 0 / 0.

**C4 — The preview re-sends all four corners on every morph Setting edit.** LEAD, NEW (ESTIMATED).
tools/engine-preview/preview_plugin.cpp:1333-1338 sets settings_dirty; push_morph_inputs (:1384-1395)
fills and set_corner()s all 4 corners; in the clean-room resolver (resolver.cpp:222-244, :325-339 at
`104dd92`) each takes a pool slot (kCornerPool 32), copies every row, re-parses ratios and marks them
unsent, so set_ratios runs again. The comment at :1381-1383 says the resend is needed only for the
hand-over. Setting edits arrive at user pace; the pool-overflow claim is speculation. *Delta:* re-send
all only when decode() changes `on` or `audible`, else only dirty corners; prove with
`preview-morph-probe --pair` first; if outputs differ it becomes the human's. Lines 1 / 3.

**C5 — Wavetable lab: at FM mix 0 the modulated read is discarded.** LEAD, NEW. wavetable-lab.html:837
`dry = fmOn && mix < 0.999`; :889-890 both reads run and `y = yd + (y - yd)*mix`. MEASURED (8 voices,
both oscillators, U = 7, FMI = 3): finder FM off 13.5 %, mix 1 22.2 %, mix 0 35.4 %; skeptic 13.8 /
22.3 / 41.8 %. The fm.mix default is 1 (:1253), so exactly 0 is rare. Caveats: f1/f2 (:889) hold the
modulated read for Self FM (source 2), so skipping is not bit-identical if the source later switches;
a non-finite read currently gives NaN×0. *Delta:* when mix === 0 and src !== 2, advance the modulator
and state but skip the modulated read. Lines 1 / 3.

**C6 — The preview rewrites its session log on every main-thread callback.** LEAD, NEW (ESTIMATED).
preview_plugin.cpp:2334-2340 always calls write_stats; :729-775 rewrites and renames the whole file
(up to 83 preset, 4,096 overrun, 512 host lines). Callbacks are requested every block while
rescan_pending is set (:2295) and every 2 s; hosts coalesce them (:3059). The intended cadence is
"about every 2 s, and at deactivate" (:269, README:52). The content is not unchanged between calls
(counters move). *Delta:* keep the activate/save/load writes and keep calling drain_overruns and
note_host_counts every callback; write at most once per 2 s of audio on the callback path. Smoke reads
the log only after save/deactivate (smoke.cpp:5190-5206, :6286-6296). Lines 0 / 6.

**C8 — Heard setting sets are published every block, read 30 times a second.** LEAD, NEW.
preview_plugin.cpp:2071-2092 runs every block while the page wants the morph: 11 observe_setting_set
calls and a ~2 KB copy under the sequence lock (:312-322). The only reader is bridge_frame (:3477) on a
1/30 s timer (preview_webview.mm:38). At 128-sample blocks and 48 kHz: 375 publishes against 30 reads,
about 92 % overwritten. Bit-identical audio; unmeasured cost. *Delta:* a "consumed" flag. Caveat: a
frame then shows the first block after the previous read, up to ~33 ms old, a freshness change; re-run
the smoke checks that process a block then read a frame. Lines 1 / 6.

**C10 — The rack computes pow(10, dB/20) when the gain has not moved.** LEAD, NEW. tools/rack/
rack.cpp:26 gain_of_db; :375-378 per side per sub-block before comparing with g_target. ESTIMATED under
0.01 % of a core. *Delta:* cache the last dB; only if the file is touched for another reason.
Bit-identical. Lines 1 / 3.

**C11 — The scope tap writes every sample with no reader.** LEAD, NEW, **no action recommended**.
preview_plugin.cpp:1849-1862 on every block, idle included (:2236, :2267); read only by the
ss.want.summed branch (:3540). One add, one multiply and one store per sample. FROZEN_TAP/SILENT_TAP
plants hold it. Kept as a note so the next sweep does not re-find it. Lines 0 / 0.

**S3 — The clean-room IF-4 report reads one file through one quoting shape.** HUMAN
(CODEOWNERS-owned check), NEW. tools/state_contract_check.py:1125 takes members from one regex over
engine2/core/state/document.cpp (:139). The clean room's writer emits params and unknown members via
`json::quoted(key)` (document.cpp:54, 56, 58; skeptic correction: :18 is the reader). Today it misses
no declared member (the missed writes are params keys and declared unknown pass-through), so this is
future-proofing for S6's state, not a false green now. It is a REPORT, never in the exit code
(ADR-247). *Delta:* render a document with the clean room's own test binary when present, or grep every
file under engine2/core/state for both shapes; print the file count; a must-read-nonzero control that
plants a quoted() member. Lines 3 / 25.

**S5 — `fx` and `prefs` section versions are written but never read.** LEAD (report loudly; refusing
would be a ruling), NEW. tools/rack/chunk.cpp:95, :112 write "fx 1" and "prefs 1"; :147 consumes them
and "any line of a later layout" without reading the number. chunk.h:17-19 reserves prefs for S3/S5
content "so the format does not churn"; bridge_core.cpp:562 refuses only magic outside 1..7. Bites only
when a pre-S3 build loads an S3+ save; prefs is empty today; the preview shell is throwaway (B624).
*Delta:* parse `fx <n>`/`prefs <n>`, report "section version n unknown" for n > 1, and a bridge_test
plant reading `fx 2`. Lines 2 / 12.

**S13 — The defaults lock says `pre-release` is accepted; the check refuses it.** HUMAN (owned lock),
NEW. tools/state_defaults.lock.json:2 _about: "`pre-release` is accepted while first_release is null".
state_contract_check.py:826-831 and ~:1438 refuse it (`d68fb44b`, 2026-12-11, after the lock text of
`3a2888f9`/`dc68854e`). `first_release` (lock line 3) is read by no tool, verify or MODULARITY.md.
*Delta:* rewrite the sentence to "refused (ADR-418 r5; question R4)"; drop `first_release` or label it
"read once R4 is ruled". Lines 2 / 1.

**S14 — The fx writer and reader have mismatched fixed buffers.** LEAD, NEW (latent).
tools/rack/chunk.cpp:94 `char line[256]`: snprintf truncates an fx.key line past about 190 bytes and
drops its newline; the reader uses `%159s` (:123, 137, 143). slot_table.cpp:170 bounds no address
length or whitespace. Real addresses are short. Skeptic: origin "-" is already documented (chunk.h:8,
:44), so that half of the finding is done. *Delta:* build fx lines with std::string and read with
string_view splits; refuse addresses over a stated bound at slot-table load. Lines 15 / 20.

**S15 — One saved chunk uses two number forms.** LEAD, NEW. Skeptic correction: the shortest
15-to-17-digit loop exists 3 times, not 5: bridge_core.cpp:62-69 put_num, morph_core.cpp:41-47 num,
rack/descriptor.cpp:34-41 json_number (demo_render.cpp:411 `%.4g` and frames_dump.cpp:80 `%.9g` are
deliberate). Rows and morph lines use shortest; fx lines use `%.17g` (chunk.cpp:103, 108; documented at
chunk.h:11). CONTRACT §3.2 lists the number form as an open mismatch. *Delta:* one shared
`shortest(double)` for the 3 sites (bit-identical, saves ~15 lines); switching fx lines is optional and
a format change (goldens and migration note). Lines 27 / 12.

**S16 — Rack slot numbers follow modules.json order with no append-only guard.** HUMAN (the proposed
rule edits CODEOWNERS-owned host_id_ledger_check.py; a standalone check would be LEAD), NEW.
tools/rack/modules.json _about: slots numbered by entry order (today Filter, Scape, Pass). Host ids are
keyed by (module, key) and append-only; the chunk reader matches by module (chunk.h:43), so saves
survive a reorder today. Page keys `fx/N/...` (preview_plugin.cpp:181) are messages, not stored; the
risk is to future `mod` routes. *Delta:* modules.json keys at the merge base must be a prefix of the
current list, with a plant. Lines 0 / 15.

**S17 — MODULARITY §5 says ENFORCED while B745 is IN PROGRESS.** LEAD, NEW.
docs/standards/MODULARITY.md:169; ROADMAP.md:7791 (B745) "Not DONE until ./verify full is green"; the
runtime leg's 1,413-save run was outside verify full; `state_contract_runtime` appears only in verify
(:1651). The static leg is in fast (:357). *Delta:* retitle "ENFORCED in fast; runtime leg pending
./verify full (B745)". Lines 1 / 1.

**S18 — The page-storage census reads 2 files.** HUMAN (owned check; skeptic changed from LEAD), NEW.
state_contract_check.py:136 PAGE_FILES = gui3.html and the master bundle.js ("6 setItem sites").
Skeptic recount: `git grep -c setItem` = 50 lines across 25 tracked files (finder said 30 across 21).
Not read: docs/design/arp-face/bundle.js (loaded by three labs, not the shell; its duplication is B691
item 18), docs/wavetable/lab/wavetable-lab.html:2457 (the library stand-in), demo-host.js:568.
Ungated until Q4. *Delta:* glob docs/design/**/*.{html,js} and docs/wavetable/lab/**, print per-file
counts, stay ungated. Lines 1 / 6.

**DOC-14 — PARKED.md has no SCALPEL entry.** LEAD, NEW. README.md:361 calls docs/PARKED.md the
register; it has entries 1-25 and none is SCALPEL (mentions only at :31, :33 in ARCHIVED ENGINES).
ADR-424 (DECISIONS.md:14776): "Scalpel is out". *Delta:* entry 26 with the six keepers baked as tables
and a revisit trigger if the human gives one. Lines 0 / 2.

**DOC-15 — "Last verified" stamps older than later edits.** LEAD (ENGINE-NEEDS.md via the GUI
session), NEW. docs/design/gui3/ENGINE-NEEDS.md:5 "2026-11-04, GUI-1 to GUI-33", edited 2026-12-12,
cites up to GUI-86. docs/wavetable/INTEGRATION.md:647 "2026-11-08", edited 2026-12-08, 18 ADR-422..430
citations (finder: 13). Merely old: docs/design/gui3/README.md:3 (11-01), docs/design-system/README.md:3
(10-30), docs/manual/README.md:3 (10-09), docs/integrations/corelib-insights.md:8 (08-08). *Delta:*
restamp the two edited files with their checked commit; re-verify or mark the four as dated. Lines
6 / 6.

**DOC-16 — The manual scaffold describes blades.** LEAD, NEW. MEASURED: 7 of 21 docs/manual/*.md
mention blade/scalpel (finder: 23 files); 04-engine.md has 23 "blade" hits; 0 files mention
wavetable. Last commit 2026-11-07, before ADR-387. B451 IN PROGRESS (210 of 244 pending). *Delta:*
re-outline 04-engine.md and the glossary around the wavetable member; mark blade sections retired.
Lines 30 / 20.

**DOC-17 — The project manifest predates ADR-114 and ADR-336.** HUMAN (ratified spin-up record),
NEW. project.manifest.json: name "HYPERSAW"; naming_note says horde "remains open until the Phase 5
naming decision" (settled by ADR-114, 2026-08-23); architecture_rung.earned_by "the lead remains the
ONLY writer of ROADMAP.md" (ADR-336 made the GUI session a writer). Last commit 2026-08-18.
verify:565-577 pins only rung, tags and model. *Delta:* update the two clauses; renaming the name field
is a separate call. Lines 2 / 2.

**DOC-18 — TESTING.md, a ratified protocol dead since August.** HUMAN, STILL OPEN (10-10,
2026-10-10-repo-audit.md:672). CP-16 merged here. TESTING.md:3-4 "(ratified 2026-07-31): every PR that
changes human-testable behavior updates this file"; :8 "main @ post-#135"; last commit `df1b1c6c`
(2026-08-03); 54 unchecked items. ROADMAP.md:8967 restates it. tests/feature_tests.tsv holds the human
rows the checks read (test_table_check: 204 tests, 88 human; the skeptic counted 232 data lines in the
file, not reconciled). *Delta:* move any item with no row into the table, then retire TESTING.md or
reduce it to a pointer. Lines 120 / 3.

**DOC-19 — 7 of 64 merges since 2026-11-15 carry no trace.** LEAD (the GUI traces are the GUI
session's), NEW. traces/README.md:3 "One entry per merged change set". MEASURED (reproduced exactly):
#1565, #1566 (GUI demo work) and #1520, #1521, #1545, #1547, #1550 (mailbox-only). traces/ holds 813
files, 5.6 MB; the largest is traces/2026-10-13-b459-steal-fade-d7.md (74,117 B); the most repeated
60-plus-character line appears 34 times. *Delta:* state a mailbox-only exemption in traces/README.md;
write the two GUI demo traces. Lines 0 / 30.

**DOC-21 — INTEGRATION-STANDBY.md says it is kept current.** LEAD (banner); moving it is HUMAN. NEW.
:3-4 "Kept cheap and current; becomes the first brief"; last commit `e0168dcf` (2026-08-10), 12,238 B.
ROADMAP.md:82 "no FOUNDATIONS extraction"; :41 lists FOUNDATIONS as parked. *Delta:* a dated
"historical, not maintained" banner. Lines 0 / 2.

---

## Reduction budget

Lines are the findings' own estimates, with skeptic corrections applied (D1 1,609; S15 27/12; CP-1
35/12; merged duplicates counted once). "Removed" includes lines moved out of the files people read;
DOC-12's 2,800 move into an archive and D15 is a pure move.

| class | findings | lines removed | lines added | net |
|---|---:|---:|---:|---:|
| gates (G) | 18 | 63 | 323 | +260 |
| copies (CP) | 18 | 1,070 | 241 | −829 |
| dead (D) | 14 | 5,526 | 34 | −5,492 |
| cost (C) | 9 | 5 | 177 | +172 |
| storage (S) | 17 | 64 | 293 | +229 |
| docs (DOC) | 20 | 3,443 | 524 | −2,919 |
| **total** | **96** | **10,171** | **1,592** | **−8,579** |

| decider | findings | lines removed | lines added | net |
|---|---:|---:|---:|---:|
| LEAD | 64 | 5,596 | 968 | −4,628 |
| HUMAN | 32 | 4,575 | 624 | −3,951 |

Of LEAD's 5,596, 2,800 are DOC-12's move into docs/roadmap-archive/ and 1,609 are D1's ruled
deletions. Of HUMAN's 4,575, 2,836 are D4's legacy probes and 400 are CP-6's verify comments (an
estimate).

**Ruled, waiting on a trigger (not in the totals).** D3: about 21,700 lines (h2/ 9,492 plus
12,220 of h2 tools) retire when ADR-426 D15's fuzz-bound trigger fires.

**Files.** Removed if every decision says yes: 5 (D1, ruled by L4) + 15 sources (D4) + 3 (D5) + 4 (D7)
+ 1 (CP-18) + 1 (DOC-18) = 29; plus 1 moved (D15) and optionally 6 (wavetable_s0) and 1 (legacy_gate).
Added: tools/seeded.mjs, tools/seeded.h, tools/checklib.py, tools/wav.mjs, docs/armor/protected.json
and its check, and the roadmap archive directory.

**Checks.** Removed: 2 (svf_check, preset_check; D7, HUMAN). New checks: 5 (G13 protected-reference
ledger, C3 CPU instruction gate, G5 lab sync gate, CP-12 plan-map leg, optionally DOC-5's inbound
front-matter check). New must-fail controls or plants: about 14 (G2, G3, G4, G7 ×2, G11, G15, G16, G20,
S5, S8, S9, S11, S16).

## What changed since the last audits

**FIXED** (confirmed by reading):
- The nightly is installed and runs (.github/workflows/nightly.yml, 103 lines; no draft left in
  tools/nightly/) — 11-10 #2 (CP-23).
- The admission harness's second copy of the A19 budget is gone (tools/admission/state_budgets.json,
  state_budget_check.py:8-16) — 10-29 M5, budget half (CP-22). The control half is G15.
- The sanitize not-built ratchet exists (sanitize_unbuilt.pin, sanitize_oracles.sh:66-102) — 11-10 #7,
  10-29 H4. The oracles behind it are G6.
- license_audit, choc_patch, rtsan, tsan, h2_engine_rtsan, admission and conformance print
  `KIT-GATE skipped:` through gate — 11-10 #8, in part (the rest is G8).
- CI's verify-fast checks out submodules; ci.yml has a docs/presets carve-out (ineffective, G6).
- playbook_check's clock/RNG ban covers h2/ and engine2/core — 11-10 #11.
- roadmap_gui_pending.txt is empty; no check counts as wired through a comment in verify; every
  invocation's exit code is judged.
- 10-29 H2's "2 reference entries missing from CLAUDE.md" now reads fixed by name (the hash ledger
  half is G13).

**Improved but open.** S1: the clean-room repos went from 12 and 15 commits ahead to 2 and 2.

**Worse.** C2: build_flags_check went from 3,010 calls and 15-18 s (10-10) to 6,800 calls and 63 s of
CPU. DOC-12: ROADMAP.md grew 133 KB since the archive split was ruled. DOC-3, DOC-2: §Domain and README
fell further behind (ADR-421 to ADR-430 landed since). DOC-2's lab count: 36 stated against 78.

**Carried for the third time or more.** CLAUDE.md §Domain (DOC-3: 10-10, 10-21, 10-29, 11-10);
protected references by prose only (G13: 10-29, 11-10); the CMake wiring comments (D2: 10-10, 10-29);
the legacy scratch probes and SWARM-FX (D4, D5: since 10-10); the stray audits/ file (D15: since 09-19).

**Not re-checked this time:** 10-29 H3 (tolerance exclusions without pinned values), 10-29 M7 (spec
provenance, B534), 11-10 #20 (137 of 166 tolerance approvals still "baseline 2026-10-08").

## Refuted or unverified

| id | claim | why it did not stand |
|---|---|---|
| G19 | The macOS nightly leg did not run on 3 of 14 nights and nothing reads that | Runs 46743751589, 47828880143 and 49368404240 do have a cancelled macOS job, but each whole run concluded "failure", and tools/nightly/freshness.py:83-84 reports "NIGHTLY HOLE -- newest night ... ended failure". Those nights read red. A per-leg age readout is a nice-to-have, not a false green. |
| D6 | Blade-era yardstick tooling outlived ADR-424 and no row schedules it | The bulk is scheduled: HG-34 (engine2_cleanroom_check, engine2_differential, engine2_reference_renders, engine2_structure_check: exactly 1,898 lines) is RETIRE-WITH-BLADES (TEST-STANDARD.md:330), retired by ADR-426 D15 and listed in B732 acceptance (1); ADR-424 D3 retires version0-states. Genuinely unscheduled is small: tools/c2a_remainder (443 lines) and six 2-line stubs in engine2/core/blade. At most a LOW note for B732's list. |
| C7 | During a morph hand-over the preview asks for a full value rescan every block | The callback is requested every block (:1905-1908, :2295), but the rescan runs in on_main_thread (:2337), which hosts coalesce (:3059: clap-wrapper's request_callback "is only a flag its onIdle takes later"). The rate is the host's idle rate; a throttle would save little and trades the panel truthfulness IF-4 keeps the rescan for. |
| C9 | Preview CPU figures are pinned to engine 1ad270a, which has moved | Both places already say "Measured on 1ad270a" (preview_plugin.cpp:2205-2206, README:50). A dated measurement is what the doctrine asks for. At most a nit on the present-tense heading. |
| S10 | B719 stage B has been paused 14 days with no ruling | The human ruled: ADR-421 A1 ruling 9 (DECISIONS.md:14504, :14510): stages B and C "Continue, low priority"; restated at :14755. What remains is a 1-line LEAD fix: B719's row still says the question is open (batch L9c). |

## Coverage holes (not covered, per class)

**gates.** Scope: charter items 1 and 6 at 952c3f7b, from source. Ran only test_table_check,
weakening_check, armor_coverage_check and mailbox_delivery_check one at a time, plus a scratch regex
test; a batch run of fast()'s 57 Python gates was refused by the permission classifier and not routed
around, so whether the other gates are green in a worktree with no submodules is unconfirmed. Not run:
`./verify`, any build, the sanitize script, the nightly, the browser and node lab checks. Not reached:
each of the ~160 self-calibrating checks' controls (sampled: admission, filter_fidelity, parity, intent,
glide, force). HYPOTHESIS worth one read: sanitize_oracles.sh drops every non-golden argument
(statefix_check, `stability_check --seconds=60`, onset_ref_check, h2_engine_parity_check,
`h2_engine_fma_control --full-from`), so under sanitizers those oracles, including two must-fail FMA
controls, run in a different mode than in verify; what the no-argument mode does was not established
(start at h2_engine_parity_check.cpp main()). Also not reached: whether the Stop and push gates treat a
recorded "skipped" as green; the kit-owned leak_gate and kit_integrity (.kit/); tolerance_registry's
free-text approvals (11-10 #20); the 24 composed-engine keys the nightly fuzz prints as an unfuzzed
HOLE; horde-wavetable's own verify beyond listing its files.

**copies.** Scope: items 2 and 5, read-only. Ran test_table_check, an import of armor's verify_runs
against test_table_check's wired_checks, and the plan map's checkDoc in node; parsed shell-data.js for
the D.2 and Scape rows; diffed the scaffold, js::, golden-generator and bundle copies. Not reached:
(1) the clean-room spec mirrors in the clean-room repos; (2) SPEC-ENGINE §5 against engine2/structure,
params.json and the lock files (assumed held by engine2_structure_check and gen_gui3_controls' hash
table, not re-derived); (3) about 40 more self-declared "second copy" comments in hypersaw_clap.cpp and
gui2.html (8 checked; legacy frozen); (4) the 63 docs/design labs and 14 reference files carrying
mulberry32 (single-file by design, excluded); (5) whether more of CMakeLists' 110 targets could share
its two foreach lists; (6) wavetable docs beyond the CPU-share table (only WT-BUDGET checked, consistent
at 5 % / 15 %); (7) amendment preambles restating DECISIONS (CONTRACT.md 44 lines across 9 blocks,
SPEC-WAVETABLE.md 25 across 6: counted, not judged); (8) whether the 17 other per-probe EvList structs
could take the shared scaffold; (9) CP-3's runtime consequence (hypothesis).

**dead.** Scope: item 3 at 952c3f7b. TODO/FIXME/XXX/HACK markers in src/, h2/, engine2/, tools/, verify
and CMakeLists.txt: zero (the only "TODO" is the counted page=TODO gap in src/param_presentation.tsv,
0 rows), so there are no month-old TODOs. Not covered: tools/rack/** and tools/admission/** (paused by
ADR-421; report-only under LINT-SPEC §2.3); the donor tree tools/engine-preview beyond the
uncalled-function scan; proposals superseded by ADRs in docs/proposals/; superseded lab rounds in
docs/design/ (the GUI session's). Method limits: the uncalled-function scan is lexical and single-line;
functions reached only through pointers or vtables appear as false positives (each hit was read); a
name colliding with another symbol is a false negative; JS/Python scans cover tools/, h2/, engine2/ only.
Not run: any build, any never-run probe (registry_dump's abort not re-tested). Open question for the
human, not a finding: does STRATA (src/strata_core.h, B77 still OPEN) survive the 1.0 structure chart
(ADR-425)?

**cost.** Not swept: the legacy shell src/ (frozen); h2/ (superseded by ADR-223); the clean-room engine
itself (only the resolver's set_corner and apply paths and the Event struct were read); GUI 3's
per-frame cost; 12 of 14 other audio-worklet pages under docs/design and integrations/; the total time
of `verify fast`. Not measured: the engine preview could not be built within budget (needs the
clean-room export and an SDK fetch), so C4, C6, C8 are estimates; `preview-morph-probe --pair` is the
probe to use. Clean bills (measured or sized): the preview's glide pitch streams (0.9-1.9 % of a core at
16 gliding notes, -O3; caching gave no gain and 0 of 7,680,000 samples differed); the lab's per-block
readout (0.09-0.13 %); the lab's STEP.indexOf (~416 compares per block; `||j===UNI` at :947 is
redundant, UNI is in STEP at :672); the preview's audio buffers (~2.75 MB reserved, 0.92 MB touched per
instance: a safety cap by doctrine); Scape's finite tail (fx_module.cpp:135-139); the demo's FX chain;
no allocation found on the preview's audio-thread paths (B718's RTSan covers them); license_audit 5.7 s
and deny_hook 3.1 s wall.

**storage.** Not run: `./verify full`, the state_contract_check runtime leg, smoke, bridge_test,
rack_test; every runtime claim is from reading. Ran state_contract_check fast: GREEN, 9 writers, 53
fields, 19 built, 78 plants (1.5 s). Out of scope by ruling: the legacy shell's storage in src/
(state_check, statefix_check, presetstore_check, undo_check, param_id_lock). Partly covered: GUI 3's
device.js and page storage (header, snapshot shape, branching test only); Sluice/Arp hosted-module state
(B577's text only); the FX device document and the B398 shell patch (unbuilt; declarations only); the
wavetable lab's own save/export; waypoint and lock values (not round-tripped numerically);
HORDE_PREVIEW_ENGINE overrides (not checked against the lock). The clean-room repos were read with
`git -C`, `show` and `ls-remote` only (no fetch).

**docs.** Ran roadmap_check (GREEN, 784 rows) and test_table_check (GREEN; 204 tests, 116 agentic, 88
human, 16 awaiting an oracle; 158 wired, 1 unwired). Not checked: README's "156/156 parity scenarios,
worst 4.262e-09" (:468) and "238 controls generated" (:577), which need a build or a full run; the 14
overdue inbound items against the senders' own trees; whether each of the ~309 OPEN/IN PROGRESS rows is
really done (sampled by wording and PR number; multi-step rows such as B494, B498, B502, B714, B728
legitimately stay open); each lab's ledger status in docs/design/index.html against its ruling; the
design-system README, docs/playbooks citations, docs/port, and docs/proposals beyond the §Domain trim.
Noticed, not written up: tools/engine-preview/README.md ("all 83 bank presets ... blade-envelope
routes") is stale after ADR-424.

---

## Cleanup plan

### LEAD batches

Each batch is one PR, behaviour-preserving unless marked, based on `main`, with its row, ledger line
and trace as the last commit (records fold into the work PR). The verify target is what must be green
before the PR is called ready. Order is the order to run them.

| batch | findings | what it does | verify target |
|---|---|---|---|
| **L1 Harness: checks that never ran** | G4 (tool half), G3, G9, G11 | mailbox check finds siblings through `--git-common-dir` and prints KIT-GATE skipped; the lab sweep becomes a prefix rule with a count control; the census globs every `*_check.*` and the 3 missing declarations land; test_table_check gets a real WIRED line and a placeholder selftest | `./verify fast`; G3 may turn up a lab that does not load: a named exclusion with its reason, never a silent drop |
| **L2 Harness: oracles that could not fail** | G12, G15, G16, G17, G20 | intent floor 32 and parity_floor coverage; admission verdict judges pinned controls; parity's silent-golden floor (with an allow-list); filter_fidelity counts only real catches; glide reads every golden | `./verify full` (oracles are full-lane) |
| **L3 Cost, bit-identical** | C2 | memoise python_strings | `./verify fast`; compare build_flags_check's output before and after byte for byte; record the new wall time in the trace |
| **L4 Comments that lie** | D2, D10, G18 (docstring), CP-14, CP-20, D11 | CMake wiring comments, the two selftest headers, legacy_gate's premise, twin comments, the bank's source sha, the lab index labels (regenerated; note to the GUI session) | `./verify fast` plus a CMake configure |
| **L5 Shared helpers, C++** | CP-5, CP-4, CP-10 (smoke half) | the three scaffold copies include the .inc; measure_fx drops its second RNG; bridge_test reads the morph rows from shell-data.js; smoke's law copy says why it is independent and clamps | `./verify full` (notefuzz_check and the preview smoke are full-lane) |
| **L6 Shared helpers, JS and Python** | CP-7, CP-8, CP-9, CP-11 | tools/seeded.mjs and .h; tools/checklib.py; tools/wav.mjs and an exported fft; roadmap_check parses the Owns line | `./verify fast` and `full`; run each touched check's selftest before and after; CP-8 and CP-9 are **not** fully bit-identical (comment stripping in two checks; os_quality's one-LSB scale) and the trace says so |
| **L7 Dead code ruled by L4** | D1, D12, D14, D15 | five PRs as L4 requires (one deletion each, quadrant's 2 tolerance entries with its PR, citing ADR-427 L4); gen_random_roles_data.py and wavetable_s0 get UNWIRED headers; uncalled helpers go; the blep probe gets a target (and G2's local kPi); seams.yaml moves | `./verify fast` per PR; tolerance_registry_check must show the ADR-427 L4 ref, not a bare deletion |
| **L8 CI** | G6 | run the four preset oracles in the macOS job when docs/presets/** changes (or build the debug hooks on Linux), and correct ci.yml's comment | a preset-only test PR showing the four oracles ran |
| **L9 Storage declarations** | S2, S4 (declarations), S17 | unbuilt wavetable writers and the WT-19 member as HOLEs; 13 load words defined; three declarations matched to code; MODULARITY §5 retitled | `./verify fast` (state_contract_check) |
| **L10 Storage code** | S5, S9, S11, S14, S15, S7 (note_load half) | section versions reported; smoke checks aliases by declared form with a plant and a second round-trip pass; oversize/stream refusals loud; fx lines without fixed buffers; one shortest() for 3 sites; out-of-range preset reported | `./verify full` (smoke, bridge_test, rack_test) |
| **L11 Preview cost** | C4, C6, C8 (C10, C11 only if touched) | corner resend only on hand-over; log write throttled; heard sets published on demand | `./verify full` plus `preview-morph-probe --pair` bit-identity; C4 becomes HUMAN if outputs differ |
| **L12 Wavetable lane** | CP-2, G5, C5 | TEST-PLAN points at CONTRACT §5.4; the lab's sync self-checks run headless with a Math.random ban (not Date.now); the FM-mix-0 skip for sources 0 and 1 | `./verify fast` (wavetable_lab_check) plus the new headless leg; C5's trace states the Self-FM caveat |
| **L13 Plan-map gate** | CP-12 | the node leg holding H2-PLAN's parts table to the map | `./verify fast`; run after L14b so the doc and map agree |
| **L14 Records (B687, ADR-398 item 4)** | a: DOC-2, DOC-6, DOC-14, DOC-21; b: DOC-7, DOC-11, DOC-16, DOC-15 (lead half); c: DOC-4, DOC-1, DOC-9, DOC-10, plus the B568 "Today" line (S1), B719's row (S10), B691/B648 (D1), the D3 trigger row; d: DOC-5 | four PRs: README, landing page, PARKED entry 26, standby banner; plan docs, READMEs, manual outline, restamps; ROADMAP status cells, SESSION, CHANGELOG; mailbox front matter and the 14 overdue triages | `./verify fast` (roadmap_check, test_table_check, private_name_check) |
| **L15 ROADMAP archive (B683)** | DOC-12 | closed rows and pre-September narrative to docs/roadmap-archive/; DECISIONS split with an index; tools learn the archive | `./verify fast`; every tool that reads ROADMAP or DECISIONS green on both before and after |
| **L16 LIBRARY consolidation (B688)** | DOC-13 | Opus merge pass with tombstones; INDEX atomically; the human reviews the merge list before it lands | `./verify fast`; the group scope's back-links resolve |

**Notes to the GUI session** (its files, not the lead's): CP-10's demo-host.js inverse; CP-21 (mark the
filter lab frozen under ADR-307); DOC-15's ENGINE-NEEDS.md restamp; DOC-19's two demo traces; D11's
regenerated index.

### HUMAN decisions

One list. Each is a yes or no. "Lead" means the lead does the work once you say yes.

1. **(S1) Push the two clean-room repos to GitHub now?** Yes: the last two spec deliveries (Dec 7 and
   Dec 10) stop existing on one disk only. You lose nothing; they are spec text, no engine code.
2. **(DOC-3) Replace the project description at the top of CLAUDE.md with a refreshed short version
   the lead drafts?** Yes: every session stops starting from about 11 false statements (for example,
   that SCALPEL is still a candidate). The long history moves out of the file every session reads
   (it stays in DECISIONS). You approve the exact words before they go in.
3. **(G1) Should horde's risk dashboard name the wavetable engine's own tests (in its separate repo)
   as the 1.0 engine's checks?** Yes: the dashboard stops showing green over engines that do not
   ship. **And should horde's full check also run that repo's checks when it is on the machine?** Yes:
   one command checks the 1.0 engine too; the full check takes longer when it is present.
4. **(C1) In the wavetable lab and the demo, should an oscillator turned all the way down (or off,
   muted, un-soloed in the demo) stop computing?** Yes: about 46 % of the lab's audio CPU comes back
   when it is silent. The catch: when you bring it back up, its waves restart from where they froze
   rather than where they would have been, so the return sounds slightly different.
5. **(G2) Fix the Windows-portability check so it catches `2 * M_PI`, the most common way to write
   it, with a test that proves it fires?** Yes: the trap that has bitten three times is really
   guarded. Two probe files get a one-line fix. Nothing loosens.
6. **(G7) Let the "weakening" counter also count skips spelled "NOT RUN" and failures softened with
   "|| echo", and approve its baseline rising by about 5 to match what already exists?** Yes:
   future skips cannot hide by spelling. Nothing changes for the existing lines; they are recorded as
   approved.
7. **(G8, G4's wrapper) Make every skip in the check script show up in its run receipt (the browser
   check without Chrome, the sibling mailbox check, the built-preview patch check, the 12 "node
   missing" lines)?** Yes: a run that skipped something says so; today it says "0 skipped". No pass
   or fail changes.
8. **(G13) Keep a fingerprint list of the protected reference files and specs, so an unapproved edit
   turns the check red?** Yes: "protected" stops being words only (third audit asking). Each
   approved edit also updates one line in that list. **And point CLAUDE.md's list of protected files
   at it?** Yes: one copy of the list instead of two.
9. **(G14) Should every half-covered risk on the dashboard need a dated next step, and show as a hole
   when it has none?** Yes: the dashboard gets a second colour (today 0 of 23 rows are green, 21
   are "partial" forever). About 21 rows turn into holes until dated. You choose the cadence.
10. **(C3) Add a CPU budget check: a fixed instruction count per benchmark that goes red when it rises
    by more than a margin you choose?** Yes: "measure the budget every stage" becomes enforced. You
    approve the starting counts and the margin; a real cost increase then needs your re-approval.
11. **(CP-1) Make the four tools that decide "what does the check script run" share one reader?**
    Yes: one answer instead of four that differ by about 21 names. The census may then see four
    patchspace checks it never saw (they are already wired, so probably no red).
12. **(CP-3) Should GUI 3 show Scape's 7 reverb knobs on the same curve the FX rack plays, and use
    the same Scape version the rack pins?** Yes: one curve per knob before GUI 3 drives the FX. It
    overrides the GUI session's written rule of not filling in curves a module does not declare, so
    the GUI session should agree too.
13. **(CP-6, D13) Shrink the check script's long comments to one line pointing at each tool's own
    header, run every gate through the timing wrapper, and fix the five comments that describe its
    past?** Yes: about 400 fewer lines, comments that cannot drift, timing for about 72 gates instead
    of 11. You lose being able to read the whole story in the script alone.
14. **(CP-18) Delete the second copy of the design system's support.js under the logo folder, pointing
    that page at the original?** Yes: one copy (69 KB less). You lose nothing.
15. **(CP-19) Let labs load the design master's 1.5 MB bundle directly instead of a vendored copy?**
    Yes: about 1.67 MB less. You lose the vendoring step that freezes a lab at a design version.
16. **(D4) Delete 15 old diagnostic programs for the frozen legacy plugin (2,836 lines; built every
    time, run never)?** Yes: faster builds and less to read. One of them is where two checks say a
    timing test lives, so that hole becomes visible. Alternative: keep them and add a one-line "does
    it start" test. Or fold this into the single legacy-cleanup ruling ADR-426 already deferred.
17. **(D5) Delete the parked SWARM-FX plugin (476 lines, three plugin bundles every build), whose
    delete condition can no longer happen?** Yes: faster builds. No: give it a new revisit date.
18. **(D7) Delete two unused legacy cores (osc_preset, svf_core) and their two checks?** Yes: 490
    lines and two checks guarding code nothing uses. One dashboard row needs a new check named.
19. **(D8, D9, CP-13) Allow comment-only and dead-code edits in the frozen legacy source (fix 4 "not
    wired" comments, delete 12 unused functions, add one compile-time consistency assert)?** Yes:
    the legacy code stops lying and shrinks about 40 lines, proven to render identically. No: keep
    the freeze absolute until the legacy retirement ruling.
20. **Save-state checks you co-own** (each tightens; none loosens):
    - a. **(S8)** Require a default-change "migration" to be a real test, not any existing file? Yes:
      a bank change cannot pass by naming README.md.
    - b. **(S7)** Keep an append-only list of preset names, so reordering the bank is caught? Yes:
      a saved song pointing at preset number n cannot silently switch to another preset.
    - c. **(S6)** Lock the polyphony cap (8) as part of what every save is compared against? Yes:
      changing it cannot silently change every saved Set.
    - d. **(S3)** Make the clean-room save report read every writer file in both quoting styles? Yes:
      future wavetable save fields cannot read "0 differences" by being invisible.
    - e. **(S16)** Require the FX rack's module order to only ever grow at the end? Yes: future
      modulation routes keep pointing at the right slot.
    - f. **(S13)** Fix the defaults lock's sentence that says "pre-release" is accepted (the check
      refuses it), and drop or label its unused first_release field? Yes: the lock says what the
      check does.
    - g. **(S18)** Widen the page-storage count from 2 files to every design and wavetable lab page
      (report only, no gate)? Yes: you see all 25 places pages store things.
    - h. **(S4)** Add a check tying each declared load behaviour to a test? Yes: a declaration can no
      longer disagree with the code unnoticed.
21. **(S12) For hosted FX modules: is "randomize all four" one undo step, is Sluice's revert one
    step, and does going a → b → a restore a exactly?** A ruling is needed before the undo test can
    be written. FX is paused, so this can wait if you prefer.
22. **(DOC-8) The module cutoff of 2026-12-11 passed during the FX pause. Judge the modules now, move
    the date, or suspend it until FX resumes?** The lead then fixes the four documents and two
    sibling threads that still call it upcoming.
23. **(DOC-17) Update the project manifest so its naming note says horde is settled and its writer
    rule includes the GUI session?** Yes: the ratified record matches ADR-114 and ADR-336. **And
    rename its project field from HYPERSAW to horde?** Separate yes or no.
24. **(DOC-18) Retire TESTING.md (last touched in August, 54 unchecked items) in favour of the human
    rows in the feature test table, moving any item with no row first?** Yes: one list of tests that
    need your ears instead of two. You lose a ratified protocol nobody follows.
25. **(D1) Delete all six wavetable S0 scripts, including the shared one the ruling did not list,
    after S0-RESULTS.md is pointed at the last commit that has them?** Yes: 1,096 lines go and git
    keeps them. No: the lead keeps them with an "unwired" header.
26. **(D3) Add the audio-unit test host (which includes the SCALPEL blade core) to the list of things
    retired with h2?** Yes: the retirement cannot strand it.
27. **(G18) Delete the nightly's legacy_gate wrapper (it now only prints duplicate lines)?** Yes: 40
    lines less. No: the lead corrects its description instead.
28. **(C2) Correct the check script's comment that says build_flags_check takes "~0.3 s"?** Yes: it
    states the time measured after the lead's fix.
29. **(DOC-21, D15) Move INTEGRATION-STANDBY.md to an archive folder, and delete (not just move) the
    August seams file?** Yes: two fewer stale files at the top level. No: the lead adds a "historical"
    banner and moves the seams file into docs/audits/.
30. **(CP-11) Count rows you handed the GUI session (B699, B721) as GUI-owned in the ROADMAP format
    check?** Yes: those two rows follow the GUI session's rules. It slightly loosens the check on
    them, which is why it is yours.

**The one question I would ask first:** number 3. The 1.0 engine is the product, and today none of
horde's checks, nightly runs or dashboard rows look at it.

## Five to act on first

1. **S1** (HUMAN): push the two clean-room mains; one command, and the only loss risk in this audit.
2. **DOC-3** (HUMAN, lead drafts): the file every session loads is wrong in at least 11 places.
3. **DOC-2 with B687** (LEAD, batch L14a): the README's horde 2 section describes an engine that no
   longer exists.
4. **G1** (HUMAN): put the 1.0 engine's gates on the dashboard; decide whether `verify full` runs them.
5. **C2** (LEAD, batch L3): a five-line memo returns about 60 CPU-seconds to every `verify fast` on a
   shared machine, bit-identical.

Then G4 and G3 (L1): two checks that print green while skipping 23 of 24 checkouts and 8 pages.
