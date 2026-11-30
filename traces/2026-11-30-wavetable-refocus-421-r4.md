# wavetable-refocus-421-r4 — fix round 4 on the wavetable refocus docs (ADR-421)

- **Queue item:** unqueued: the horde lead's ADR-421 refocus brief, fix round 4 (the lead records the ADR and row).
- **Why:** eleven critic findings. The docs claimed four times that S7 "can open when S5b closes" while INTEGRATION
  §11's step 9 waits on S5b and step 8 waited on checkpoint 3 (S6b's share moved there in round 3); step 8 called
  decision 18 "still unruled" against CONTRACT §7 I18 (answered, ADR-390); §6.1 condition 1 asked for every earlier
  stage, which lane 2 cannot have; S8's gates cell left MS-29 and BB-F10 ambiguous. Fixed in scope: the reading kept
  once (CONTRACT §7) with the chain stated as it is, pointers elsewhere; S6b's two share cells back to base; condition
  1 reads "every stage already closed"; S8's cell names MS-29's refusals and BB-F10's routes as step 11b's gates;
  "still unruled" deleted.
- **Evidence consulted:** docs/wavetable/CONTRACT.md (header, §5.4, §5.6, §5.7, §6.1, §7 incl. I18 :885 and C3k
  :847), docs/wavetable/INTEGRATION.md (§8.1, §11 steps 3, 8, 9, 10, 11b, §12 decision 18 :602),
  docs/wavetable/BLADE-BAKE.md:146 (BB-F10 is a route test), traces/2026-11-30-wavetable-refocus-421-r3.md.
- **Alternatives rejected:** finding 1's option (a), changing step 9's depends cell (outside the scope list);
  finding 2's new S6b wording (adds a rule; finding 7's revert is smaller and gives the same judgement); finding 3's
  "merged into main" (leans on the §5.3 lanes paragraph that finding 10 disputes; "already closed" stands alone).
- **Verify:** ./verify fast, exit 0, run on the edited tree (.harness/last-verify.json git 9847fb33, the parent);
  committed as 2c8ce16f.
- **Open questions:** step 9's S5b dependency against ruling 2 (S7 cannot open at S5b's close as §11 stands);
  TEST-PLAN :143 and :430 (out of the file scope); §5.7's lane ambiguity; the round-3 widening (a)-(g) that the critic
  cannot see (the §5.3 lanes paragraph, the TEST-PLAN hunks); CONTRACT C3k :847 still puts F10 at S8; INTEGRATION
  decision 18 :602 not marked answered by ADR-390. All escalated, none edited.
