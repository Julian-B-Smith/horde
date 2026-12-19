# 2026-12-18 — B755 to B759: the visible build (ADR-435)

- **Queue items:** ROADMAP B755 to B759 (ADR-435). This PR records the rulings only; the building follows.
- **Why:** the human asked for an audit and a scope after the clean-room CPU miss, and for "a highly visible and
  regularly tested build with a way for me to see it without manually reviewing the code". The lead's audit found the
  miss was a scheduling failure (a budget with no scheduled reader and no slot on any page the human saw) and that the
  same shape is live today. The human ruled four questions by poll, each the recommended option.
- **What changed:**
  - `DECISIONS.md`: ADR-435 (context, the four rulings verbatim, the rejected options, what it amends, owners, the
    readings R1 to R6).
  - `ROADMAP.md`: B755 to B759, after B752 (B753 and B754 are open PRs #1592 and #1594).
  - `docs/design/design-ledger.json`: ADR-435's `not_design` entry.
  - This trace.
- **Evidence consulted:**
  - The audit: workflow wf_b4b6100c-5ee (five Opus auditors with adversarial verifiers, two proposals, a judge, a
    critic), read-only, against horde `origin/main`, cleanroom-engine, cleanroom-tests and horde-wavetable.
  - The lead's spot-checks the same day: B684 and B685 OPEN (ROADMAP.md:7731); horde-wavetable has no remote;
    both clean-room repos 3 commits ahead of origin, oldest 2026-12-07; the audit-loop cron log's last write
    2026-11-22 with "No such file or directory"; the machine is a MacBook Air M3 (Mac15,12).
  - `docs/wavetable/INTEGRATION.md` PF-2 row (the 7.1 % arithmetic); DECISIONS.md ADR-347 :10760, ADR-387 :13509,
    ADR-396 :13626, ADR-421 :14435 (rulings 1 and 6).
  - The report: the Artifact "The number nobody read".
- **Did not fit / left open:**
  - The tracer's code placement against ADR-421 A2 (B758, first step).
  - Whether a fanless Air throttles during long timed runs (R3): the first nights measure it.
  - The weekly audit-loop cron is the autonomous repo's; filed as a separate task, not fixed here.
