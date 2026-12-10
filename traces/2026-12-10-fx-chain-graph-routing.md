# fx-chain-graph-routing — chain.setGraph: the demo's FX rack follows a routing graph

- **Queue item:** unqueued: GUI-78 job demo brief (human: "add the routing diagrams"; the diagram must drive the sound)
- **Why:** the FX page's routing diagram needs the rack to follow a graph; serial stays the default and the exact result of a serial graph.
- **Evidence consulted:** docs/design/demo/fx-chain.js, fx_chain_check.mjs; build.py run once, then the check.
- **Alternatives rejected:** a graph that rebuilds slot order (rack order is the evaluation order, so back edges are just not-yet-run slots); clamping non-finite silently (it latches flags().fault).
- **Verify:** `node docs/design/demo/fx_chain_check.mjs` exit 0, all 19 passed (UNWIRED in ./verify by its header: needs the built binaries). Git base 2ff9307c, uncommitted. `./verify fast` not run (docs/design/demo only; header-declared unwired).
- **Open questions:** a 0.5 echo-to-filter back edge peaked at +52.7 dBFS over 2 s (finite, so no fault): only non-finite is guarded, so the page decides whether to cap loop gain.
