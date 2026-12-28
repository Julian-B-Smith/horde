# Content pins

Files that must not change unnoticed, each held by its git blob. `tools/golden_pin_check.py`
(`./verify fast`) reads every backticked path-and-blob pair in this file and is red when a file
is missing or differs.

This is the only home of these pins: the blade engine's lift ledger and README, which also held them,
left with that engine (B761, ADR-437). The check requires every row below by name (`MUST_PIN`), so a dropped row is red.

Re-pin on purpose, in the PR that changes the file, with the reason in that PR:
`git hash-object --no-filters <path>`.

| pin | what it is |
|---|---|
| `src/swarm_core.h@399be5d40ecd808cdbf65941aa83a66bd77dd618` | the legacy swarm core |
| `src/force_core.h@a8be38879ff611922bb7569262f99feb07f539a3` | the legacy force law |
| `src/glide_core.h@5cf891a176fdc525f81fd7f8a568e11e7b5aa79d` | the legacy glide |
| `tools/parity_check.cpp@6dc4b8fff7ea3fd23b7b2d92462413cfbf6f3ad5` | the legacy core's parity gate against the JS reference |
| `reference/scalpel/prototype/razor-core.js@0ce6a713410d89c65bf55f761f1dc791fae61b16` | the blade reference; the 48 kHz golden generator and the preset porter load it |
| `docs/design/scalpel-horde-engine.js@27dbb5bdd8a15b5bf7d202177624c52630d3afa9` | the composed JS engine; the 48 kHz golden generator and the preset porter load it |
| `reference/swarmsaw.html@e47da6c9e0b4a058e18d79f62d71ab31c3d3b1b0` | SwarmSynth, the reference the legacy core is judged against |
| `reference/scalpel/data/presets.json@7b9d55efd7db217c5c881f6644519dbf137af19a` | the reference preset bank |
| `docs/design/scalpel-interface-lab.html@577c522195009daba088221ec0bd29265de96733` | the interface lab and the presets it holds |
