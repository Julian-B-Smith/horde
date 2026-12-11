# b737-lab-morph-static — the wavetable lab's presets lose their morph motion (ADR-425 R2)

- **Queue item:** B737 (ADR-425 R2: the morph position is no modulation target). Records ride here: B733 item (5), B738's clean-room leg, B740's bake-tool leg.
- **Why:** MS-29 now says no source moves `morph.x` or `morph.y`; the lab still offered them as destinations and nine presets moved the pad.
- **What changed:** `docs/wavetable/lab/wavetable-lab.html` only. The morph destinations are gone. `routeTo` is the one route path and refuses a morph destination by name. `assertNoMorphRoute` replaces `morphRouted` as an invariant, checked on every preset load and reported on the page's `routeWarn` banner; it repairs the route and says so, so nothing is clamped silently. The Walk's pad mapping and its trail are gone. Each preset keeps its puck and every other route: the slots are freed, not renumbered, and nothing is re-voiced (the factory patch session does that). The help text and preset descriptions now match.
- **Evidence consulted:** the lab at origin/main 51d2cb92; SPEC-ENGINE MS-29 as amended; two review lenses (completeness, runtime) and a fix round, all findings applied except the demo's `wt-api.js` (the GUI session's; routed).
- **Verify:** in a localhost browser pane:
  - The plant `?plant=morphroute` returns `{refused, presetRefused, noMorphRoute, mustFire: true, padMoved: false}`. The must-fail control writes a morph route straight into the state, and the invariant catches and reports it.
  - Must-read-zero: all 31 presets and 7 A/B versions load with no morph route.
  - A real-mouse drag moved the puck from 0.50,0.50 to 0.16,0.19, with the weights following.
  - Sync sweep lead's heard position held for 2.5 s.
  - The lab's own sync self-checks pass 7/7, the must-differ controls included.
  - The inline script passes `node --check`.
  - `./verify fast` runs at the PR.
- **Alternatives rejected:** keeping the destinations greyed out (a dead control is still a target, and it invites a route back in); re-voicing the nine presets now (that is the factory patch session's job).
- **Open questions:** none for the human. The demo prototype extracts this lab: the GUI session rebuilds it when it chooses.
