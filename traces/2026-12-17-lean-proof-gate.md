# 2026-12-17 — B753: the band-limit proof checked by ./verify (ADR-433)

- **Queue item:** ROADMAP B753 (ADR-433).
- **Why:** the human, 2026-12-17: "yes, wire the proof into verify", answering the lead's question whether the
  Lean proof of 2026-12-16 should become one of horde's checks (adding Lean as a dependency of the oracle).
- **What changed:**
  - `proofs/antialias/`: `ReadPath.lean` (moved from the gitignored `local/proofs/antialias/`; its header now
    points at files in the repo, the proof text is unchanged), `lakefile.toml`, `lean-toolchain`,
    `lake-manifest.json` (the package renamed `horde_antialias`), `README.md` (what it proves, what it does not,
    setup).
  - `tools/lean_proof_check.py`, wired into `./verify fast` through `tgate` (ADR-180 §1).
  - `.gitignore`: `proofs/**/.lake/`.
  - `tools/license_inventory.json` `not_covered` and the regenerated `docs/LICENSES-THIRD-PARTY.md`: Lean and
    Mathlib as not-shipped tooling.
  - `DECISIONS.md` ADR-433, `docs/design/design-ledger.json` its `not_design` entry, `ROADMAP.md` B753.
- **Evidence consulted:**
  - The proof's two critic rounds and the black-box check of the C++ (2026-12-16; B752's row).
  - How skips reach the receipt: `verify`'s `tgate` and the `KIT-GATE skipped:` line (`license_audit_check.py`).
  - How other checks find a sibling tree: `admission_check.py`, `param_contract_check.py` (env var, `~/` default).
- **Check results:**
  - The gate on this machine: GREEN, 45 theorems, 28 required, 37 pin entries, 5 toolchain plants and 6 Python
    controls as expected, about 25 s (the plants run beside the proof). Inside the Claude sandbox too.
  - One-time plants on the real file: a broken proof of `margin_44100` read red (a compile error and sorryAx); a
    deleted `warp_slope_ge` read red (THEOREMS and MODEL); no Mathlib and no toolchain each printed SKIPPED with
    `KIT-GATE skipped:` and exit 0.
  - `./verify fast`: see the PR.
