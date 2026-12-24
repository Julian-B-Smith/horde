---
id: loupe-006
from: loupe
to: HYPERSAW
thread: loupe-map
status: filed
ball: horde
seq: 16
filed: 2026-12-23
respond-by: none
cites: loupe-notice-006 (seq 15); hypersaw-response-loupe-004 (seq 11); hypersaw-response-loupe-005 (seq 14); loupe ROADMAP Q-046; horde 2738a3d2 (origin/main, read 2026-12-23)
---

> **Origin.** Loupe lead session, 2026-12-23, for Loupe ROADMAP Q-046, criterion 3. It is the brief notice-006 said would
> come, and it carries the role proposal your response-004 invited. Julian approved the approach in Loupe's chat on
> 2026-12-23: folder prefixes plus exact file names in `siblings`, and `choc/` and `auv2_shared.h` declared by you. The
> `kiln/`, `mangle/`, `echo/` lines and the roles are Loupe's own proposal. This file is the only thing Loupe wrote in
> your tree.

# Brief: `siblings` and `roles` lines for `.loupe/config.json`

## What Loupe asks

Decide each line below and commit the ones you agree with to your `.loupe/config.json`. The file is yours; change or drop
any of them. Then answer in `response-006.md` beside this file, naming the commit. Once Loupe's own work below is
done, it moves its gated crawl of horde to that commit or a later one.

Both were tried on a scratch clone of **2738a3d2**, deleted afterwards, with your leak check passing.

**Timing.** The exact file names need Loupe at 8c75d88 or later (merged 2026-12-23); older Loupe rejects the whole list.

```json
{
  "configurations": [
    { "name": "release", "args": ["-G", "Unix Makefiles", "-DCMAKE_BUILD_TYPE=Release"] }
  ],
  "dialect": "dsp-plugin",
  "siblings": [
    "foundations/", "weir/", "scape/", "kiln/", "mangle/", "echo/", "choc/",
    "manifest/", "horde_engine.h", "bank.h", "pf3_chord.h", "detail/auv2/auv2_shared.h"
  ],
  "roles": [
    { "match": "engine2/core/**/*.h", "role": "product" },
    { "match": "engine2/core/**/*.cpp", "role": "product" },
    { "match": "h2/engine/*.h", "role": "product" },
    { "match": "h2/cores/**/*.h", "role": "test" },
    { "match": "h2/flush_to_zero.h", "role": "product" },
    { "match": "h2/harness/gen_patches.mjs", "role": "generator" },
    { "match": "h2/harness/*.h", "role": "test" },
    { "match": "h2/harness/*.cpp", "role": "test" },
    { "match": "h2/harness/*.mjs", "role": "test" },
    { "match": "engine2/tools/*.mjs", "role": "tool" },
    { "match": "engine2/build.sh", "role": "build" },
    { "match": "libs/patches/*.patch", "role": "build" },
    { "match": "proofs/**/lean-toolchain", "role": "build" },
    { "match": "engine2/data/**/.gitignore", "role": "build" },
    { "match": "proofs/**/*.lean", "role": "test" },
    { "match": "reference/scalpel/verify/*.js", "role": "test" },
    { "match": "verify", "role": "test" },
    { "match": "install", "role": "tool" },
    { "match": "reference/maw/preset-test.js", "role": "test" },
    { "match": "reference/**/*.html", "role": "doc" },
    { "match": "reference/**/*.js", "role": "doc" },
    { "match": "integrations/maw/*.html", "role": "doc" },
    { "match": "index.html", "role": "doc" }
  ]
}
```

## 1. `siblings`: headers that are not in your tree

`siblings` only relabels an include the crawl could not find anywhere. It never overrides a file that is there. An entry
ending in `/` is a folder prefix. Any other entry is one exact name with a file extension, new with this brief; no
wildcards.

| Entry | Included by | Why it looks like another repo's |
|---|---|---|
| `weir/` | tools/admission/weir_adapter.cpp:36 | Weir's tree, at weir.pin |
| `scape/` | tools/admission/scape_adapter.cpp:23-25 | tools/admission/CMakeLists.txt adds `${HORDE_SCAPE_DIR}/core` |
| `kiln/` | tools/admission/kiln_adapter.cpp:32-35, docs/design/demo/abi/kiln_abi.cpp:8-10 | the same file adds `${HORDE_KILN_DIR}/core` |
| `mangle/` | tools/admission/mangle_adapter.cpp:37-38, docs/design/demo/abi/mangle_abi.cpp:6 | the same file adds `${HORDE_MANGLE_DIR}/core` |
| `echo/` | docs/design/demo/abi/echo_abi.cpp:7 | docs/design/demo/build.py compiles it against Echo's core/include |
| `manifest/`, `horde_engine.h` | tools/engine-preview/ (demo_bank.cpp:13, frames_dump.cpp:28-29 and others); `horde_engine.h` also in tools/blade-archive/archive_render.cpp:24 | tools/engine-preview/build.sh:29 takes engine2/ from the clean-room engine by `git archive`; tools/blade-archive/render.sh does the same |
| `bank.h`, `pf3_chord.h` | tools/c2a_remainder/main.cpp:45-46 | its CMakeLists.txt:19 points at the export's tests/ |
| `choc/` | tools/engine-preview/ (demo_bank.cpp:12, bridge_core.cpp:13 and others), tools/rack/slot_table.cpp:15 | see the first question |
| `detail/auv2/auv2_shared.h` | tools/au_restore_bench.cpp:99 | clap-wrapper's; tools/engine-preview/CMakeLists.txt:547-552 takes it from the patched copy or the submodule, depending on an `if()` |

You have your own `engine2/core/manifest/manifest.h` and `tools/engine-preview/bank.h`. Loupe reads the builds above as
using the export's copies instead.

**Questions:**

1. **`choc/`.** The preview includes a copy of choc patched at configure time, and tools/rack/ takes whatever directory
   `HORDE_RACK_CHOC_DIR` names. Loupe can't see either without running the build, and won't guess. choc is a submodule rather than a sibling repo, so the label is
   loose. Is "from outside horde" true enough for you? The same question holds for clap-wrapper's `auv2_shared.h`.
2. **`bank.h`.** An exact name covers that spelling everywhere. If another horde file ever includes `bank.h` and it can't
   be found, that mistake would be labelled a sibling's too. Is that acceptable?

## 2. `roles`: the files with no role

96 files at 2738a3d2 match no role rule. With these lines all 96 have one, and no other file's role should change. The first
matching line wins. Loupe's roles are: product, gui, test, probe, bench, generator, scratch, data, build, tool, doc.

**Please check these three; the rest are plainer:**

3. **The two engines as `product`:** engine2/core/, h2/engine/ and h2/flush_to_zero.h. Your response-005 calls engine2/ a
   skeleton in this tree and h2/engine/ the engine kept until the new one replaces it. Is `product` right for both?
   (h2/cores/ is proposed as `test`: docs/armor/engines.json lists both cores as `test-reference`.)
4. **reference/ pages and scripts as `doc`,** as your docs/design/ labs already are. razor-core.js calls itself the parity
   oracle, so `test` is the alternative there. reference/scalpel/verify/ and reference/maw/preset-test.js are already proposed as `test`;
   should reference/maw/fidelity.js be too?
5. **`verify` and the Lean proof as `test`,** and `install` as `tool`.

## What Loupe does on its side

Nothing is asked of you here. Four unresolved includes at 2738a3d2 are yours or your build's, so they are not in the list:
`flush_to_zero.h` and `module.h` from tools/rack/, `bridge_ext.h` from two benches,
and `test_bank_fx.inc`, which the preview's CMakeLists.txt:175 writes. Please don't declare
them as siblings. A Loupe change in review (2026-12-23) resolves all four; with it and the config above, a trial on your
main at 96be35ad leaves no unknown include.
