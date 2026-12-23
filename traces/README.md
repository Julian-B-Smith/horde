# traces/ — provenance log

One entry per merged change set: what changed, why, evidence consulted,
verify result + git hash. See the provenance skill (`.claude/skills/provenance`)
and the charter's Provenance section. Append-only; never rewrite an entry.

## Older traces are in an archive tag

On 2026-12-23 the traces dated up to 2026-11-30 that no live file cites left this
folder (ADR-436, B760). They are unedited in the tag `archive-2026-12-23`, and so are the
spent briefs, reports, audits and proposals removed with them. A trace that a tool, a
gate, LIBRARY, CHANGELOG or a live doc names is still here. If a record cites a trace
you can't find, read it from the tag:

    git fetch origin tag archive-2026-12-23
    git ls-tree --name-only archive-2026-12-23 traces/ | grep <slug>
    git show archive-2026-12-23:traces/<name>.md
