# 2026-12-15 — the repo audit (B749)

**Origin.** horde lead session, 2026-12-15. The human: "Is there a way to audit this codebase for messiness and then
run a process to clean up anything that fails?" The auditor's cadence (B159, ADR-179 §3) was also overdue: the last repo
audit was 2026-10-29, the independent one 2026-11-10.

**What changed.** Two new files, `docs/audits/2026-12-15-repo-audit.md` and `docs/audits/2026-12-15-repo-audit.html`
(the one-page summary), and ROADMAP row B749. No code, check or spec changed.

**How it was made.** A read-only workflow over a fresh worktree of `main` `952c3f7b`, under
`.claude/agents/auditor.md`'s charter: six Opus finders, one per class (gates and harness; second copies and
consolidation; dead and stale; cost; storage; doc drift), each told to form its own view before reading the earlier
audits; one Opus skeptic per class re-checked every finding against the files and defaulted to refuted when it could
not confirm; one Opus writer assembled the report from the confirmed findings only, with the skeptics' corrections.
Nothing was built; no `./verify full` ran.

**Result.** 103 confirmed, 5 refuted (each listed with the reason), 96 open after five merges and two found FIXED:
0 CRITICAL, 3 HIGH, 32 MEDIUM, 61 LOW; 61 NEW, 35 STILL OPEN from earlier audits; 64 the lead's, 32 the human's.
Each class's coverage holes are listed in the report.

**Verify.** `./verify fast` on this branch: see the PR.
