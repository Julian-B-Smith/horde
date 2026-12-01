# wavetable-refocus-421-r3 — fix round 3 on the wavetable refocus docs (ADR-421)

- **Queue item:** unqueued: the horde lead's ADR-421 refocus brief, fix round 3 (the lead records the ADR and row).
- **Why:** six critic findings on rounds 1-2 left the docs contradicting ADR-421 (lane 2's S6b gated on S5b, S7's
  "as soon as S5b closes" dropped, checkpoint 4 unpassable while S8 gated on modulation, the over-share procedure
  and TEST-PLAN still closing stages on a timed run, the human listening per stage, one builder's repo layout). The
  lead widened scope (a)-(g) to fix exactly these.
- **Evidence consulted:** docs/wavetable/CONTRACT.md (header, §5.1, §5.3, §5.4, §5.6, §5.7, §6.1, §7),
  docs/wavetable/INTEGRATION.md (owners :27-31, §8.1, §10, §11), docs/wavetable/TEST-PLAN.md (:86-91, :425-433);
  the lead's round-3 authorisation (a)-(g); the human's ADR-421 poll text as quoted in the brief.
- **Alternatives rejected:** "clean-copy ./verify of the merge" for (g) written as "every gate re-run on a clean
  export of the merge (§6.3)": the build repo has no ./verify (grep of CONTRACT finds none), §6.3 is its clean-copy
  rule. S6's own "within 2 % of S5b" left unchanged though it has the same pre-S5b problem as S6b: not authorised.
- **Verify:** see the implementer report (./verify fast in the worktree).
- **Open questions:** step 9 depends on S5b, which contradicts the lead's reading that it runs ahead so S7 opens when
  S5b closes; step 8's and steps 5/7's parallel cells omit lane 2's overlap; S6's share; TEST-PLAN :430's stage-close
  row still lists the listening batch; S6b cannot close before checkpoint 3 under (b). All escalated, none edited.
