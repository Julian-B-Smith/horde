# horde lint specification

> **Status.** ADOPTED 2026-12-08 (ADR-427); the four questions are ruled in section 4. Last verified 2026-12-08.
> **Origin.** horde lead session, 2026-12-08, the human's request to deterministically prune redundancy/inefficiency/antipatterns.
> **Measured on.** horde origin/main 572750cc (a `git archive` export) and horde-wavetable main 6c4c6b7. Every count is a dry-run count. The PR that lands a rule regenerates that rule's count with the runner and prints it.
> **Ids.** `LINT-nn` is a rule in this document. `L0nnn` is a horde LIBRARY lesson. A sibling's lesson carries its repo's name (`Kiln L0003`). An audit finding is cited by audit date and id (`2026-10-29 L5`). A path in another repo is written `repo:path`. Companion document: `STYLE-GUIDE.md`.

## Summary

This proposal sets out sixteen deterministic rules and one dashboard line. Fourteen rules block, one warns and one only reports. They are what survived a 46-rule draft after three critiques. Eight of the sixteen are rows or scope edits in gates that `./verify` already runs. The other eight share one runner, `tools/lint_check.py`, and three small modules. Every rule ratchets: today's findings are pinned in a list that may only shrink, so a new finding is red from the day the rule lands, and every prune deletes its own pins. The whole regime is capped at 1,500 new lines and must remove more lines than it adds. The first prunes fix the gates themselves: four plant handlers that count any exception as caught, a lab check that passes a dead lab, two skips the receipt never records, and four false "NOT in ./verify" sentences. Next come `include_check`'s scope, which misses 47 of the 164 C/C++ files under `tools/`, 11 of which fail it unseen; one shared C/C++ lexer in place of five copies; and the drifted tool helpers (`goertzel` is defined in 8 files with 5 different bodies). Frozen `src/` and retiring `h2/` are report-only, and their findings become a do-not-copy-forward list. Nothing goes to the clean room until after S7 (ADR-427 L1).

## 1. The rules

| id | rule | detector (home) | severity | origin (draft id) | today, block scope |
|---|---|---|---|---|---|
| LINT-01 | **Copies are declared and pinned.** Two tracked files of 1 KiB or more may share a blob only if a copy-ledger line names the pair and its class. A file that is a copy opens with `COPY-OF: <repo:path> <class>`, and its line pins both blobs. A pin whose blob has changed is red. | `git ls-tree -r -l` grouped by blob; header lines; `git hash-object`. The ledger is this rule's exempt file (§2.2); lift rows are derived from `h2/cores/*/lift-ledger.json`. New: `tools/lint/copies.py`, because no gate compares blobs. [1] | block | 2026-09-19 L1 (a file committed twice); 2026-10-21 L5; ADR-421 A2 (the classes); the models are `tools/h2_lift_check.py` and `horde-wavetable:tests/tools/vendor_check.sh` (L-01, L-02) | 4 exact groups, 560,600 B; 0 headers |
| LINT-02 | **Clone report.** Lists the code-unit pairs in the product, donor and tool trees that share most of their normalised tokens, largest first. | A stdlib 60-token windowed hash of about 100 lines. The prototype ran 190 files and 535k tokens in 4.1 s. New: `tools/lint/clones.py`, in `./verify full`. [2] | report | 2026-09-19 L2 (241 lines of same-named helpers in three lab harnesses); 2026-10-10 L7 (five parity rigs that re-implement one reader) (L-03) | `slotcontract_check`/`notchslot_check` share 109 lines |
| LINT-03 | **(a) A registered helper is defined once:** `goertzel`, `mtof`, `rms`, `fnv`, `hash32`, `fft`, `outPush`, `evSize`, `host_noop`, `oev_try_push`. Bodies that differ on purpose get different names. **(b) No uncalled code:** a function or member whose name appears only at its own definition, across all code roots, is dead. The exceptions are exempt entries that name the indirect caller: a registration, `dlsym`, `extern "C"` or a host callback. | One definition scan: C/C++ through the shared lexer and brace tracker, Python through `ast`, JS by pattern. Name counts over the lexed roots. New: `tools/lint/definitions.py`. | block | 2026-10-10 L1 (five uncalled functions); 2026-10-10 L7; `goertzel` has 3 argument orders, so a swapped call compiles and returns a plausible number (L-04, L-30) | (a) see target 4; (b) about 1 |
| LINT-04 | **Registered constants and formulas have one owner.** Every other site uses the owner's name. The rows: the mulberry32 constant `0x6D2B79F5`; `kTick`; the control interval `/1500`; the one-pole coefficient `1 - exp(-1/(tau*sr))`; π and 2π literals; sample-rate literals (44100 to 192000); literal per-tick slews (`+= (a - b) * 0.08`). | Rows of (name, owner, pattern, exempt files) inside the module, extending `tools/playbook_check.py` rule 2 (the layout marker). Scope: `product` and `donor`, but not `donor-test`. The mulberry32 row also covers C/C++ files under `tool`. | block | SPEC §5.7; SPEC-ENGINE BD-2 ("one value of each constant") and BD-7; SPEC-ENGINE PA-3 (the control interval); ADR-009; 2026-09-19 M2 (marker 5 bare in seven places); 2026-09-18 saw-engine audit 1.1 (a `* 0.08` smoother is 4.35 ms at 44.1 kHz and 1.99 ms at 96 kHz); `horde-wavetable:tests/s2/frame_literals.sh` (L-05, L-06, L-12 a-b) | `/1500` 1 (`preview_plugin.cpp:997`, the natural owner); π 0 (the donor's are in `donor-test` files); mulberry32 in 8 C/C++ tool files |
| LINT-05 | **One lexer, one roots list.** (a) C/C++ comment and string blanking comes from `tools/lib/cxx_lex.py`, which is `banned_api_check.strip_noncode` moved there. No other C/C++ stripper is defined under `tools/`; the JS and CMake strippers stay separate. (b) A tool that enumerates C/C++ files takes its roots from `tools/lib/roots.py`. | `ast`: functions named like strippers outside `tools/lib`, and modules that call `walk`, `glob`, `rglob` or `ls-files` and name a C/C++ suffix without importing roots. Migrations: `include_check`; `playbook_check`, whose clock and RNG tokens gain `getenv\|thread_local\|call_once\|once_flag`; `banned_api_check`; `h2_rt_lint_check`; and `weakening_check`'s `dsp_guard`. [5] | block | 2026-10-21 H4 (seven armor checks never saw `engine2/`); 2026-11-10 fable audit, Also found 11 (the clock ban read `src/` only); 2026-10-10 L7 (nine blankers then); rack-slot contract RS-7.10 (L-37, L-38; absorbs L-09, L-11, L-20) | strippers 5 C++ copies; enumerators 25 |
| LINT-06 | **State number text is exact and locale-free.** No file in the `state` list calls `strtod`, `strtof`, `strtold`, `atof`, `stod` or `stof`, and none uses a `sscanf`/`printf` float conversion. Use `to_chars`, or the repo's exact parser where `from_chars` is missing. | Rows in `tools/banned_api_check.py`'s table, scoped to the `state` list. The outcome proof is a save, load, save round trip under a comma-decimal locale (target 9). [6] | block | Sluice L0013 (the host sets the process locale); Kiln L0003 (Apple clang 16's libc++ has no floating-point `from_chars`); FOUNDATIONS L0008 (canonical); rack-slot contract A18 and RS-6.11 (L-13, narrowed) | 5 (`bridge_core.cpp:56, :67, :75, :711`; `morph_core.cpp:45`); 3 more in paused `rack/chunk.cpp` |
| LINT-07 | **A header `#undef`s every function-like macro it defines** by the end of the file, unless an exempt entry names the macro as an intended export. | Runner row over lexed headers. | block | 2026-10-10 L6 (`h2/engine/engine.h` left eight `H2E_*` macros visible to every includer); `h2_rules_check` rule 4 (L-17 a) | 0 |
| LINT-08 | **A role goes through one indirection.** No non-const reference alias is bound to element 0 of an instance array (`auto& core = cores[0]`). | Runner row: `(?<!const )\b(?:auto\|[A-Za-z_][\w:]*)\s*&\s*\w+\s*=\s*[\w.>()\-]*\[\s*0\s*\]\s*;` | block | L0028, L0029 (eight event-loop sites addressed oscillator 0, and a note stuck); 2026-09-26 seam audit, headline 1 (L-18, alias half) | 0 (1 in a donor probe, which only reports) |
| LINT-09 | **Size ratchet.** A new function is at most 100 lines. A function or file that is already over its bar (100 lines for a function, about 2,000 for a file) may not grow. | Brace tracker on the shared lexer (C/C++, JS), `ast` line spans (Python). Entries are keyed `file::function` with the length. [9] | warn; block in `product` once it exists | 2026-09-30 C1 (`renderSeg` about 420 lines, `controlTick` about 395); src and h2 hold 22 functions of 100 lines or more, `applyParam` about 595; horde-wavetable's core peaks at 54-84 lines (L-21) | product empty |
| LINT-10 | **One pinned warning set for new targets:** `-Wall -Wextra -Wshadow`, plus an MSVC `/W4` leg. Legacy targets, and targets linked against src or h2, are excluded. | `tools/build_flags_check.py`, with the set pinned as a class in `tools/build_flags_pin.json`. Warnings are measured on a full build of each new target before the ruling. | block, after ADR-427 L3 | the shipped targets carry no `-W` flag (`build_flags_pin.json`, class `legacy_plugin`); under the set, 22 src headers give 2 warnings (`src/swarm_core.h:1033`, `:1874`); ADR-186 §1; ADR-209 (Windows x64) (L-22) | no new target yet |
| LINT-11 | **Wiring claims are true.** (a) The wiring-declaration rule also covers `tools/*_check.mm` and `tools/patchspace/*_check.mjs`. (b) Every tracked file under `tools/` is referenced by a build target, `./verify`, a workflow, an import or an include, or carries `UNWIRED: <reason>`. (c) A sentence saying a check is or is not in `./verify` matches the gate list parsed from verify. | Extends `tools/test_table_check.py`, which already parses what verify invokes (its glob is at `:186-187`). | block | 2026-10-10 L4 (26 executables run by no gate, one of which aborted unnoticed); 2026-10-10 M4 and 2026-10-29 L6 (CMake's "NOT in ./verify", reported twice); 2026-11-10 fable audit, Also found 15 (L-31, L-35's verify half) | (a) 3; (b) 12; (c) 4 |
| LINT-12 | **A gate softened by `\|\| echo` or `\|\| return 0` counts like `\|\| true`.** | Add the LINT-12 pattern below the table to `weakening_check`'s `soft_fail`. Its scope stays verify and the workflows. | block (via weakening_check) | 2026-11-10 fable audit, Also found 15 (L-40, narrowed) | 1 (`verify:189`, advisory by B418), approved in the landing PR with REF B418 |
| LINT-13 | **Labs load with their controls.** `lab_load_check` (i) takes its lab list from the `lab` list in roots; (ii) fails a lab that loads without the controls its list row declares, or that shows an error text; (iii) runs `node --check` over every tracked `.mjs` and `.js`. | Extends `tools/labharness/lab_load_check.mjs` and its launcher's list. Each `lab` row carries (path, minimum controls), so no protected or GUI-owned page is edited. | block | 2026-10-29 L7 (green on a lab that opened on "spec not available", B564); L0026, L0041 (TDZ crashes) (L-43 to L-46) | (ii) 1, the B564 page; (iii) 0 of 99, about 6 s |
| LINT-14 | **A plant counts as caught only if the check's own anchor fired.** A catch that records any exception as a catch is red. | Runner row: `catch\s*\(\s*\w+\s*\)\s*\{[^}]*\belse\s+bad\s*=`, plus its Python twin. | block | 2026-10-29 L5; Maw L0003 (a plant proves a gate only if it landed); Kiln L0008 (L-39, anchor part) | 4 (`tools/labharness/filter_fidelity_check.mjs:318, :342, :397, :434`) |
| LINT-15 | **Tool Python compiles and imports nothing it does not use.** | Runner row: imported names that `ast` shows are never loaded, plus `py_compile`. | block | the human's request (redundant code); 2026-10-10 L7's reduction rule (L-42, shrunk) | 4 imports (`agent_manual_check.py:30`, `armor_dashboard.py:32`, `license_audit_check.py:87`, `wavetable_s0/bb41_recipe_size.py:31`, deleted 2026-12-23); 0 compile errors in 89 files |
| LINT-16 | **Cited paths resolve.** A repo path in a code comment names a tracked file, or one in history marked `(retired)`. Another repo's path is written `repo:path`. | Extends `tools/playbook_check.py`'s citation resolver to code comments. Plant placeholder names start as exempt entries. | block | 2026-10-29 L2 (a bench cites a tool that never existed, and still does); FOUNDATIONS L0014 ("an inaccurate comment is WRONG") (L-33, comments only) | 16 in tool and donor, about 10 real |

LINT-12 pattern (a Python regex; \|\| matches the literal ||):

```
(?:\btgate\b|_check\b)[^\n|]*\|\|\s*(?:echo\b|return\s+0\b)
```

**Dashboard line (no rule id).** This is one armor-dashboard line. It prints the net lines added and removed per top directory for each merge window, test lines against product lines per module, the parked lines still compiled, and the size of CLAUDE.md in bytes. Its consumer is the budget in §2.1. Origin: 2026-10-10 L8 (73,315 lines added and 930 removed in three weeks); the charter ("every new abstraction must displace at least as much complexity as it introduces"). It replaces draft rules L-29, L-32 and L-36.

Notes, given only where they are not obvious:
- [1] The classes are the ones ADR-421 A2 rules for horde-wavetable's similarity gate: checked copy and spec-forced (rulings 21-22), with interface-forced and common idiom read under spec-forced. This spec adds two for the human to rule: `recipe-forced`, a copy that exists because the clean room's builder may read only `engine2/` (engine2/CLEANROOM.md:20, :52), ledgered and never merged; and `oracle`, a test-side re-derivation of a law. Near copies belong to LINT-02, not here.
- [2] The threshold is set from horde's own known copies (the slot-check pair and the `goertzel` set) before any severity is proposed. This is a report and not a gate because horde-wavetable needed 48 interface-forced exemptions at 3.7k lines with the same method. horde-wavetable keeps its own `tools/similarity_check.mjs` unchanged, and nothing is vendored from it.
- [5] Each migration PR prints the old and new finding sets over the whole tree and over the gate's existing plants. The new set must contain the old one, and every old plant must still fire. A smaller set is a weakening, and it goes to the human.
- [6] No file in the shell or rack donors pins the C locale (none calls `setlocale` or `uselocale`). Today the comma-locale round trip runs only for hosted modules (`tools/admission/harness.cpp:1293-1323`). The regex finds where to fix; the round trip proves the fix (B714 S2, rounds 5-6: a text rule gets dodged by a new spelling).
- [9] It warns in `donor` and `tool` because the files over the bar are the most-edited ones: `smoke.cpp` is 6,445 lines with 32 commits in 30 days, and `preview_plugin.cpp` is 3,775 lines with 27. Blocking there would turn ordinary fixes red. It blocks in `product` from the first 1.0 shell PR.

## 2. Adoption plan

### 2.1 Before PR 1, and the budget
- **Needs:** a ROADMAP B row with acceptance criteria, written by the lead, and the human's answer on priority (ruled, ADR-427 L1) (charter: no work without acceptance criteria).
- **Budget:** the regime adds at most 1,500 lines, plants included. Each PR that adds lint code also lands a prune that removes more lines than the PR adds. The dashboard line prints the delta.
- **New code:** a rule that is not a row or a scope edit in an existing gate states why in its Home. Only four modules are new (`lint_check.py`, `copies.py`, `clones.py`, `definitions.py`), plus `tools/lib/roots.py`. `cxx_lex.py` is moved code, not new code. A rule cut from the draft returns only with a ruling and a named consumer.

### 2.2 The ratchet
- **Files.** Each rule keeps `tools/lint/pins/<LINT-nn>.pinned.txt` and `<LINT-nn>.exempt.txt`: sorted, one line per entry. Pinned is debt, and it may only shrink. Exempt holds judged exceptions, each with a reason and a ruling. The model is horde-wavetable's `similarity_pinned.txt` and `similarity_exemptions.txt`. There is one file per rule, so two sessions rarely conflict. They live under `tools/`, not `docs/`, because a docs-only PR runs only `docs.yml`'s depth-1 verify (`.github/workflows/docs.yml:26-28`), which cannot diff them; any change under `tools/` runs `ci.yml`'s fetch-depth-0 verify.
- **Key.** An entry is keyed by (rule, enclosing unit, matched span), and the path is kept only as a hint. Entries are matched as a multiset, so a `git mv` voids nothing. If a stale entry and a new finding share a key in the same change, that is a move: it is printed, not red.
- **Stale is red.** A prune deletes its pins in the same PR. Pinned entries in a scope that closes (for `donor`, the B398 cutover) are red at that close.
- **Additions.** The runner diffs each file's keys against the merge base with origin/main, as `host_id_ledger` does (`ci.yml:124-130` fetches depth 0 for that diff). An added key must carry `approved: <ADR-n|Bn|GUI-n|GBn>`, and the cited ruling or row must exist, with the prefixes registered in `tools/design_chain_check.py` (`DOMAINS`, `:355`). The file a rule's own PR creates is not a weakening. With no merge base (a depth-1 checkout), the diff is SKIPPED through `tgate`, as `host_id_ledger` already is (`verify:463`); such a run cannot carry a pin change, because the pins live under `tools/`.
- **No inline exemption tags.** A comment never exempts a finding. A tag that quiets a counter would let an agent quiet the ratchet by itself (ADR-213 item 1). The key-level diff also closes the count blind spot that ADR-213 item 2 accepted for `dsp_guard`.
- **Every rule proves itself on every run.** One table in `lint_check.py` holds rows of (rule, plant text, control text, floor). The plant must fire through the same scan as the verdict, the control must read zero, and the scan must reach its floor (autonomous Decision 85; L0016, L0032, L0033). A rule whose block scope is empty today prints `scope empty`; its floor is set in the PR that fills the scope.
- **No observe mode.** A rule lands at its severity, with its pins, in one PR, and the reviewer reads the pins there.
- **Whole tree, every run.** There is no changed-files mode, because a depth-1 checkout has no merge base. Every rule runs in `fast` except LINT-02, which runs in `full`. The added time is about 10 s, mostly `node --check`.
- **Never weaken without a ruling.** Each of these needs a human ruling recorded in ROADMAP: removing a rule, relaxing a threshold, narrowing a scope, adding a pin or exemption after the creating PR, or demoting block to warn (charter; ADR-180 §1). Adding a rule wired in the same PR is not gated.
- **Wiring.** One `tgate lint` line in `./verify fast` and one in `full`, each an addition. Armor rows (ADR-197): LINT-04 to R4; LINT-05 to R1, S1 and S4; LINT-06 to R7 and SEC-input; LINT-10 to R11; LINT-11 to LINT-14 to S4; the rest are outside the armor. Each row's `gates` list names the gate that carries the rule (`lint` where the runner does). No row is added, so `armor_coverage_check`'s 23 ids hold.
- **Tools.** Only the stdlib, Node (which the lab gates already need) and git. Heavy runs use `nice -n 10` and at most 4 jobs. No rule uses clang-tidy or any other Homebrew LLVM tool; ADR-199 keeps that toolchain for the sanitizers.

### 2.3 Scope tags (`tools/lib/roots.py`)
| tag | trees | lint there |
|---|---|---|
| `product` | the 1.0 shell (B398) once it exists; empty today | block |
| `donor` | `tools/engine-preview` (the shell donor) | block on new findings |
| `donor-test` | the donor files no plugin target compiles (`tools/engine-preview/CMakeLists.txt`), listed by name: `smoke.cpp`, `bridge_test.cpp`, `demo_render.cpp`, `demo_bank.cpp`, `gen_bank.cpp`, `morph_probe.cpp`, `morph_hole.cpp`, `frames_dump.cpp`, `gui_shot.mm` | report |
| `paused` | `tools/rack`, `tools/admission` (the FX lane, paused by ADR-421) | report until the pause lifts |
| `tool` | the rest of `tools/**`, `verify`, `CMakeLists.txt` | block where the rule says so |
| `frozen` / `retiring` | `src/` (ADR-186 §1) / `h2/` (ADR-224, ADR-387, ADR-422) | report: the do-not-copy-forward list |
| `cleanroom-record` | `engine2/**`, the clean room's recipe tree (engine2/CLEANROOM.md; B502, B533) | report; lint work never edits it |
| `protected` / `gui-owned` | `reference/**`, `specs/**` / `docs/design/**`, `docs/design-system/**` (ADR-336) | report; findings go to the human, or to the GUI session by notice |
| `third-party` | `libs/` | excluded |

The `rt`, `state`, `lab` and `donor-test` lists are explicit, reviewed file lists, not globs. A rule scoped to a tag that is not defined is red when the runner loads.

### 2.4 Per repo
- **horde:** all sixteen rules, with the severities in the table above.
- **horde-wavetable:** only LINT-04 now, as a generalisation of `tests/s2/frame_literals.sh`, which the lead owns. Product purity and an intrinsics shim are not lint findings there. The builder's plant hooks are the lead's own mechanism (W BRIEF: "Plants are plant builds only"), so both are S7 collapse items for the human to rule on.
- **Clean room:** nothing goes there until after S7 (ADR-427 L1). After that:
  - Engine-side rules travel as SPEC-ENGINE BD text. BD-2, BD-4 and BD-9 already say them in prose.
  - The lead runs those rules on a clean `git archive` export at stage boundaries, holding each at zero with no baseline. Findings reach the builder as spec requirements.
  - Test-side rules (LINT-01, LINT-14) go to the test author by brief.
  - Ruled text goes to both repos in the same turn.
  - No engine count goes into any tracked file or brief (ADR-247).

### 2.5 First pruning targets, in order (gates able to fail, then scope, then shared helpers, then deletion)
| # | target | measured today | rules | who acts |
|---|---|---|---|---|
| 1 | Gates that cannot fail or that misreport | 4 plant handlers count any exception as caught (`filter_fidelity_check.mjs:318, :342, :397, :434`). `lab_load_check` is green on B564's page. 2 SKIPPED prints bypass the receipt: `mailbox_delivery_check.py:56`, run plainly at `verify:196`, and `clap_wrapper_patch_check.py:517` (`--built-preview`, `verify:1593`). 3 checks have no wiring line (`gui_webview_check.mm`, `identity_store_check.mm`, `patchspace/listening_pass_check.mjs`). 4 false "NOT in ./verify" sentences (`CMakeLists.txt:503, :506, :527, :548`). | 11, 13, 14 | lead. B564 is the GUI session's. Moving a verify line onto `tgate` is a human gate. |
| 2 | `include_check`'s scope | 47 of the 164 C/C++ files under `tools/` (`.mm` included) are outside `include_check`: 21 in the shell donor, 19 in the paused trees, 7 elsewhere. 11 of the 47 fail it: `bridge_core.cpp`, `morph_core.cpp`, `blade-archive/archive_render.cpp` (deleted 2026-12-23), `notefuzz_scaffold.inc`, plus 7 in paused trees (report only). This is the MSVC class (L0003; ADR-174, after PR #607). | 05 | lead |
| 3 | One lexer | Migrate `param_id_lock_check.py:62`, `playbook_check.py:135`, `choc_patch_check.py:467`, `h2_rt_lint_check.py:163` and the C mode of `tolerance_registry_check.py:154`. The first two cut a line at a `//` inside a string. | 05 | lead |
| 4 | Drifted tool helpers | `goertzel` 8 files, 5 bodies; `outPush` 12 files, 3 bodies; `host_noop` 13 files, 1 body; `evSize` 9, 2; `mtof` 8, 3; `oev_try_push` 8, 3; `rms` 7 files, 7 bodies (rename these apart rather than merge them); 28 `clap_host_t` definitions; the mulberry32 constant in 8 tool files (3 more in paused trees). The consolidations 2026-10-10 L7 proposed are still open: the five golden-parity rigs (`filter`, `notch`, `time`, `spectra`, `swarmalator` `_check.cpp`, 924 lines) and three parsers of verify's gate list (`test_table_check.py:91`, `armor_coverage_check.py:96`, `sanitize_oracles.sh:32`). The audit estimated about 500 lines fewer. | 02, 03, 04 | lead |
| 5 | Unused imports | 4 (LINT-15) | 15 | lead |
| 6 | Unreferenced tool files | 12: `scratch_b18_two_osc_matrix.cpp` (107 lines), `port_gap.py` (165), `gen_random_roles_data.py`, `quadrant_cost_bench.cpp`, 5 `wavetable_s0/*.py`, 3 `auhost/scripts/voices-*.json` | 11 (b) | lead lists them; **deletion: the lead, one PR each (ADR-427 L4)**. 2026-12-23, ADR-436: all deleted but `gen_random_roles_data.py` and `voices-8.json` (the auhost README runs it) |
| 7 | Exact duplicate files | 4 groups, 560,600 B. `click_detector.mjs` and the bank `presets.json` in `engine2/` are recipe-forced, so they get ledger rows and are never merged (`engine2_cleanroom_check` already holds the first one identical). The fixture pair `tests/state_fixtures/chunk-v2-noheader.f32` = `chunk-v2-rev1.f32` (352,256 B) gets a row with its reason, or one file is deleted. The two `support.js` copies belong to the GUI session. | 01 | lead; GUI session by notice; **deletion: the lead for the state fixture, one PR (ADR-427 L4); every other deletion stays a human gate** |
| 8 | A save version booked twice | `docs/wavetable/INTEGRATION.md:334, :471, :473, :529` book version 5 for tables, but `tools/engine-preview/bridge_core.h:186` already gives 5 to B660, 6 to B710 and 7 to B714. Fix: renumber the tables' version in the doc. | (B398 row) | lead |
| 9 | Shell donor hazards, fixed during B398 (report now) | 77 plant `#if` lines: `preview_plugin.cpp` 56 and `bridge_core.cpp` 2, plus 19 in paused trees. Choose the plant mechanism first: a separate plant TU or a link-time seam (BD-4, BD-9). State text at 8 sites (5 in the donor, 3 in paused `rack/chunk.cpp`), with no locale pin anywhere in the donor. 81 sample-rate literal lines across the donor and paused trees, about 73 of them in test, demo or probe files. Untriaged heap and growth constructs: engine-preview 245, admission 74, rack 44. Nine non-plugin files inside the donor (the `donor-test` list), `smoke.cpp` the largest at 6,445 lines. | 04, 05, 06 | lead, during B398 |
| 10 | verify and CMake boilerplate | 141 verify lines use a fixed `/tmp/<name>.$$` path, under 41 names, against 4 uses of `mktemp`. `CMakeLists.txt` has 64 `-O2` stanzas and 78 MSVC conditionals. | (style guide) | the verify `/tmp` lines: the lead (ADR-427 L4, lead's reading, open to overrule); the CMake boilerplate stays a **human gate**. Proof: every verdict unchanged. |

**Acceptance rows for the 1.0 shell (B398), not lints:**
- Product code includes nothing from `tests/`, `harness/` or `tools/`, has no test `main`, and a plant build adds no branch to a product line. The proof is object identity with every plant macro undefined (BD-4, BD-9).
- A save version is used only once, and a build refuses a version that was used twice.
- Save, load and save under a comma-decimal locale gives byte-identical text.
- Includes point down, once a layer table has been ruled.

**Do not copy forward.** These are report-only, in frozen `src/` and retiring `h2/`. Every one of them is blocked in the new trees:
- 6 role aliases to element 0 (`src/hypersaw_clap.cpp:1709` and `:11125`; 4 in `h2`), and 93 lines of raw `id ==` comparisons in `src`;
- 11 uncalled-function candidates in `src` by a name-count scan, among them 2026-10-10 L1's five, still present;
- 6 literal slews (ADR-009), 4 in `src` and 2 in `h2`;
- 65 inline one-pole formulas beside `onePoleCoef`;
- π literals on 89 lines, with two values of 2π (`src/swarm_core.h:153` truncated, `src/station_core.h:156` full);
- `kTick` defined 7 times (5 in `src`, 2 in `h2`) with two values: 16, and 32 at `h2/harness/control_spread.h:140`;
- the 70-branch string chain `paramSlot` (`swarm_core.h:1393`);
- about 2,100 parked C++ lines in `src` and about 1,500 blade lines in `h2`, all still built;
- `applyParam` at about 595 lines.

### 2.6 Human gates this needs
- **Answers:** ruled 2026-12-08 (ADR-427 L1 to L4), and a B row before PR 1.
- **New dependencies:** none are proposed. ESLint, ruff, shellcheck, clang-tidy or any other tool would each be a human gate.
- **`./verify` edits beyond adding a wired check:**
  - none from the rules themselves: an edit that only widens an existing gate (LINT-04 to -06, -10 to -13, -16) is an addition under ADR-180 §1, and a migration whose finding set shrinks is a weakening that goes to the human ([5]);
  - the boilerplate refactor (target 10);
  - moving `verify:196` and `verify:1593` onto `tgate` (target 1). Earlier `tgate` conversions were approved on condition that no verdict changes (`verify:81-82`).
- **Gate configuration:** the warning class in `build_flags_pin.json` (ruled, ADR-427 L3).
- **Deletions:** targets 6 and 7 (ruled, ADR-427 L4).
- **Weakenings,** as defined in §2.2.
- **SPEC-ENGINE BD text,** and the clean room's queue (ruled, L1: after S7).
- **Protected or GUI-owned findings** are routed to their owner and never edited by the lead.
- **Ratification.** The lead presents the rule table, the tag matrix and the target counts to the human as an HTML page (charter: visual-first).

## 3. Judgment only: the reviewer's checklist

No rule decides any of these. A rule may surface a candidate, and a reviewer or the critic decides. The armor's agent-signature list is also on the checklist (ADR-197).
1. Whether a duplicate is deliberate, and which class it gets. LINT-01, -02 and -03 only surface candidates.
2. Whether a comment is true. LINT-16 checks paths, not claims (FOUNDATIONS L0014).
3. Whether a switch or parity shim is still needed (SPEC-ENGINE BD-3: no switch keeps two behaviours side by side).
4. Whether a new abstraction, a lint rule included, displaces at least as much as it adds (charter).
5. Which kind of oracle a claim needs: parity, invariant, property or outcome (ADR-224; Lathe L0004).
6. Symmetric lies that only an independent consumer catches (L0005, Maw L0011).
7. Whether a plant landed and reaches the worst case (Maw L0003, Kiln L0008, Weir L0004, Mangle L0013).
8. Whether a counted guard hides a defect: count how often the clamp binds (Scape L0002).
9. Partial fan-out across a family of operations, beyond LINT-08's pattern (L0028).
10. Pipes: a build piped into `grep` without `pipefail` (Maw L0027, Bulwark L0006), and `cmd | grep -q` when `cmd` is expected to fail (Echo L0012).
11. Whether a flagged cost matters, which the CPU bench decides (ADR-347). Cases: string dispatch per event (2026-09-30 F12, rated LOW), an unguarded `rebuild()` (2026-09-18 saw-engine audit 2.5, 31%), and loop-invariant transcendentals (reverb audit 1.8).
12. Bounds that come from a table: literal loop bounds, hand-packed indices, and id blocks with no `static_assert` (saw-engine audit 1.2; L0023; seam audit, headline 3).
13. Whether to split a long function (LINT-09 only flags it), and naming and formatting taste. No formatter is proposed.

## 4. Rulings (2026-12-08, ADR-427)

All four accepted as recommended.

1. **Start now (ADR-427 L1).** Targets 1 to 5 start as small lead PRs in lane 3's spare time, each removing more lines than it adds. Nothing touches the paused FX trees until the FX pause lifts. Nothing goes to the clean room until after S7.
2. **Shrink-only baseline (ADR-427 L2).** Existing violations sit in a list that may only shrink, so new ones are blocked from the day a rule lands. Adding to the list is weakening a gate and is the human's ruling.
3. **Warning set for new targets (ADR-427 L3).** `-Wall -Wextra -Wshadow` (`/W4` on Windows) for new build targets only, measured first, from the first 1.0 shell target. The legacy plugin and anything linked against `src/` or `h2/` are excluded.
4. **Deleting what the scan finds unused (ADR-427 L4).** The lead may delete the 12 unreferenced tool files, one of the two identical state fixtures, and the `./verify` scratch-path cleanup, one PR each. Each PR lists what goes and when it was last used, and shows every gate's verdict unchanged.
