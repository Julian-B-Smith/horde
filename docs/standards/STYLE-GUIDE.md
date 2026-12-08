# horde coding style guide

> **Status.** ADOPTED 2026-12-08 (ADR-427), with `LINT-SPEC.md`. Last verified 2026-12-08.
> **Origin.** horde lead session, 2026-12-08, the human's request to deterministically prune redundancy/inefficiency/antipatterns. Companion to `LINT-SPEC.md`.
> **How to read it.** It is written for an agent starting cold. Charter and memory rules are not repeated here. A line that began as a memory note cites the tracked ruling behind it instead.
> - `[LINT-nn]` means a rule in `LINT-SPEC.md` enforces the line once that rule is wired.
> - A gate name in brackets means an existing gate already enforces the line.
> - An unmarked line is checked by a reviewer.
> - `L0nnn` is a horde LIBRARY lesson. A sibling's lesson carries its repo's name. An audit finding is cited by audit date and id.
> - Never take a pattern from frozen `src/` (ADR-186 §1) or retiring `h2/` (ADR-224). Both break several lines below; LINT-SPEC §2.5 lists what not to copy forward.

## 1. Where code goes

- **One concept per file** (SPEC-ENGINE BD-1).
- **Each leaf utility lives once:** the random streams, the control-interval formula (SPEC-ENGINE PA-3), the one-pole coefficient, π, and the tick and sample-rate constants. Every other site uses the owner's name (SPEC-ENGINE BD-2: one value of each constant, one random-stream facility). `[LINT-04]`
- **No test code in product.** Product code includes nothing from `tests/`, `harness/` or `tools/`, and it has no test `main`. A plant build adds no branch to a product line (SPEC-ENGINE BD-4, BD-9; LINT-SPEC §2.5 makes this a B398 acceptance row).
- **Cores are copied forward, never shared** (ADR-186 item 4).
  - A copy opens with `COPY-OF: <repo:path> <class>` and has a copy-ledger line that pins both blobs. `[LINT-01]`
  - Its class says why the copy exists. A test-side re-derivation of an engine law is class `oracle` and is never pruned (`cleanroom-tests:morph_reference.h`).

## 2. Naming

- **Match the naming of the file and tree you are in.** There is no repo-wide naming rule. camelCase holds in frozen `src/`. horde-wavetable's core defines its functions in snake_case, with no camelCase definition.
- **One name per concept, and one concept per name.**
  - `src/` spells 2π as `kTau` with two values: truncated at `swarm_core.h:153`, full precision at `station_core.h:156`.
  - `tools/lfoenv_check.cpp:595` uses `kTau` for 0.05 seconds.
  - `[LINT-04]`
- **Say the unit when a value has one:** `Seconds`, `Hz` or `Samples`. `kBendGridSeconds` (`src/hypersaw_clap.cpp:833`) and `morphGlideS` already do this (ADR-009). Unit confusion turned a typed "3.0 ms" into 3 seconds (2026-09-22 units inventory, item 2).
- **Name the role, not the index.** Write `osc(role)`, never `cores[0]`. An alias to element 0 turned "not yet ported" into a stuck note (L0028, L0029). `[LINT-08]`
- **Bodies that differ get different names.** Eight tool files define `goertzel` with five bodies and three argument orders, so a swapped call still compiles. `[LINT-03]`

## 3. Headers and includes

- **Include what you use.** Every `std` symbol gets its header in the file that uses it, because PR #607 broke only MSVC (ADR-174). 47 of the 164 C/C++ files under `tools/` are outside `include_check`: 40 of them are in the shell donor and the paused FX trees, and 11 of the 47 fail it. `[LINT-05]`
- **No `M_PI`** (L0003). Use the registered constant. `[portability_gate]`
- **A header `#undef`s each function-like macro it defines,** at the end of the file, because macros ignore namespaces. Eight `H2E_*` macros once leaked to every includer (2026-10-10 L6; `h2_rules_check` rule 4). `[LINT-07]`

## 4. Comments

- **A wrong comment is a defect** (FOUNDATIONS L0014).
- **No comment narrates history** (SPEC-ENGINE BD-6). Dates, "used to" and lists of ADRs belong in DECISIONS and traces. One core ran 0.55 lines of comment per line of code and cited 49 ADRs (2026-09-30 C1).
- **Cite with an anchor.**
  - Write `path:line <anchor text>` or a function name.
  - Write another repo's path as `repo:path`.
  - Every cited path must exist. A bench still cites a tool that never existed (2026-10-29 L2). `[LINT-16]`
- **Status lives in ROADMAP, not in comments.** `src/glide_core.h:25` still says "NOT YET WIRED", although the feature is wired (2026-09-30 C3). A row id beside the words would not have kept them true.
- **Never type a number a tool can print.** One audit found 31 false statements in eight documents (2026-10-10 M9). A claim about what `./verify` runs is checked against verify itself. `[LINT-11]`

## 5. Numbers, time and units

- **No literal smoothing coefficients and no sample-rate literals** outside the owner. A `* 0.08` smoother is 4.35 ms at 44.1 kHz but 1.99 ms at 96 kHz (2026-09-18 saw-engine audit 1.1). Time constants are in seconds, converted once (ADR-009). `[LINT-04]`
- **Size buffers from seconds times the highest rate.** Quote state memory at 192 kHz (Echo L0001).
- **Discrete values are typed:** `enum class`, `bool` or `int`, read through one conversion.
  - `p.law == 4` in one place and `(int)p.law != 4` in another disagree at a non-integer law (2026-09-30 C1).
  - A `switch` over a non-enum integer has a `default:` that latches and reports.
  - A `switch` over an `enum class` has no `default:`, so `-Wswitch` reports a missing case.
- **State text is exact and locale-free.**
  - Use `to_chars`, or the repo's exact parser where libc++ lacks floating-point `from_chars` (Kiln L0003).
  - Never use `atof`, `strtod`, `stod`, or a `%g` or `%f` printf or scanf. `[LINT-06]`
  - A double through `std::to_string` or a stream is the same hazard.
  - Why: the host sets the process locale (Sluice L0013), and an exact round trip never passes through arithmetic (FOUNDATIONS L0008).

## 6. The audio thread

- **No hidden blocking work.** The charter already forbids allocation. Beyond that, the audio thread:
  - takes no lock and throws nothing;
  - does no I/O and reads no clock or environment;
  - builds no strings.
  - The `rt` list sets where `h2_rt_lint_check` and `playbook_check` scan for these `[LINT-05]`. The rtsan gates prove it on running code (armor R1).
- **No lazy statics on the audio path.** That means no function-local static with a dynamic initialiser, no `thread_local` and no `call_once`. Warm them at prepare instead (rack-slot contract RS-7.10; Bulwark's `statics_scan`). `[LINT-05]`
- **Size everything at prepare, and clamp a capacity at the core's own boundary.** A core once trusted the shell to cap `n` (2026-09-18 saw-engine audit 1.2).
- **Look up by index on the audio thread.** Keyed lookups belong on the main thread. The 70-branch `paramSlot` chain was rated LOW, at about 0.9% of a 128-sample budget (2026-09-30 F12). The CPU bench decides whether a cost matters (ADR-347).
- **Rebuild only if something changed.** An unguarded `rebuild()` added 31% to block cost under automation (2026-09-18 saw-engine audit 2.5).
- **Guards latch and count.** An output guard or internal repair latches and increments a counter that some check reads. Input validation at a trust boundary carries `dsp_guard: boundary` and its approval (ADR-197). `[weakening_check]`

## 7. Size

- **A new function is at most 100 lines.** An existing function or file over its bar may not grow. `[LINT-09]`
- **Split along concepts, never along line counts.** The rule only flags; a reviewer judges the split. For scale: horde-wavetable's core peaks at 54-84 lines per function, and the legacy shell's `applyParam` runs about 595.

## 8. Adding something

- **A gate.**
  - Name it `tools/<topic>_check.<ext>`, with one WIRED or UNWIRED line, and wire it into `./verify` in the same PR (ADR-180 §1). `[LINT-11]`
  - Its default path runs a must-fail plant, a must-read-zero control and a floor, not behind `--selftest`. "A calibration you have to remember to run is the failure mode" (traces/2026-09-21-harness-thin-spots.md:187; L0016, L0032, L0033).
  - A plant proves the gate only if it landed: assert that its input actually changed (Maw L0003).
  - A plant counts as caught only if the check's own anchor fired. `[LINT-14]`
  - Register its tolerances; changing one weakens the gate (ADR-197). `[tolerance_registry_check]`
- **A parameter.** Add it to the one list. Ids are append-only from the first release (ADR-424 removes the retired blade params before it). `[param_id_lock_check, host_id_ledger_check]` GUI and morph tables are generated, never hand-written (ADR-186 item 5(a); SPEC-ENGINE BD-5; L0005).
- **A save-format change.**
  - Take a version number nothing has used; the list is at `tools/engine-preview/bridge_core.h:186-190`.
  - Refuse a newer version loudly.
  - Write migrations as data, with goldens (ADR-186 item 5(b)).
  - `docs/wavetable/INTEGRATION.md` booked version 5 a second time (LINT-SPEC target 8).
- **An FX module.** Follow `docs/proposals/rack-slot-contract.md`. The FX lane is paused under ADR-421.
- **A replacement that deletes code.**
  - Delete per-module code only after its replacement has gone red on the same fault, and carry the old-to-new map in the PR (ADR-412 ruling 1).
  - For patched or vendored code, gate on the outcome, with the text rule only as a backup (ADR-418 A1 ruling 8). A regex check gets dodged by a new spelling.

## 9. Python tools

- **Lexing and roots come from `tools/lib`:** `cxx_lex.py` for C/C++ comments and strings, and `roots.py` for file roots. Two of the five C++ stripper copies cut a line at a `//` inside a string (`param_id_lock_check.py:62`, `playbook_check.py:135`). `[LINT-05]`
- **A skip goes through `tgate`,** so `.harness/last-verify.json` records it as skipped.
  - A SKIPPED that bypasses the receipt is the defect (2026-11-10 fable audit, Also found 15). Today's cases are `verify:196` and `:1593`.
  - A gate softened with `|| echo` counts as softened. `[LINT-12]`
- **No unused imports, and every file compiles.** `[LINT-15]`

## 10. Shell and build

- **Every gate script sets `pipefail`.** For a command that is expected to fail, capture its output first and match it with `case`, never with `cmd | grep -q` (Maw L0027, Bulwark L0006, Echo L0012).
- **In `grep -E` and `git grep -E`, `\s`, `\d`, `\b` and `\w` silently match nothing.** Write POSIX classes, or match in Python `re` (autonomous L0002).
- **Scratch files come from `mktemp`,** never `/tmp/<name>.$$`. `verify` has 141 lines of the second kind, under 41 names.
- **Force a rebuild before a plant runs.** Make 3.81 compares mtimes to the whole second (Weir L0003).
- **A timing figure is a report, never a verdict.** Record the machine's load beside it: loaded runs read high (Weir L0001, Kiln L0007). The convention is `tools/station_check.cpp:1176` and `tools/subosc_check.cpp:2103`, which print "CPU (REPORT, not gated)".
- **New targets carry the pinned warning set:** `-Wall -Wextra -Wshadow`, plus `/W4` on MSVC. Legacy targets and targets linked against src or h2 are excluded (ADR-186 §1). `[LINT-10]`

## 11. Where tests go

- **Gates and oracles go in `tools/<topic>_check.*`, lab checks in `tools/labharness/`, and fixtures in `tests/`.** Nothing goes in a product directory. The shell donor's nine non-plugin files move out as it becomes the shell (B398).

## 12. Labs (HTML)

- **Every script parses.** `[LINT-13]` No `let` or `const` is read before its declaration, `typeof` included: a `typeof` guard on a `let` is itself a crash (L0041, L0026).
- **A lab ends on a page with usable controls, and shows when it is busy.** One lab passed its check while opening on "spec not available" (2026-10-29 L7, B564). `[LINT-13]`
- **Draws are seeded, and a worklet's `process()` allocates nothing.** The reverb lab once allocated on every sample (2026-09-18 reverb audit 1.12).
