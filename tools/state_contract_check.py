#!/usr/bin/env python3
"""state_contract_check -- every field a save writes is declared: owner, scope, load behaviour, default-change migration.

WIRED: ./verify fast (the static rules); ./verify full adds --runtime (the preview's real saves), through `gate`.

WHY. MODULARITY.md section 5 (ADR-429 M1, B745): "Every field a patch or the host state saves is declared with its owner;
its scope; its behaviour on load (ADR-418: hosts save the working sound itself); its migration when a default changes
(ADR-197: every default change carries a migration). A field no declaration names is a failure." Save, state and
migration is TEST-STANDARD section 2's severe class, so every rule here is BLOCK. This check holds the DECLARATION and
that it matches what the writers emit. Load behaviour as CODE behaviour is not gated here: the `load` attribute is read
against the vocabulary only, and the round trips (bridge_test, smoke, rack_test) exercise the preview's load paths; the
run prints how many built fields name a test in their evidence.

SCOPE. horde 2's writers: the engine preview's host chunk (B624), its morph lines and the rack's fx section, the plug-in's
state_save that hands them to the host, and the unbuilt documents (the engine's IF-4, the B398 shell's patch, the FX
device's). NOT the legacy shell (src/): ADR-209 item 1, RULED, "Legacy gets no new gates"; ADR-186 froze it and ADR-197
lets legacy sessions "stay on the old system". Its saves stay held by its existing checks (MODULARITY section 5's map).

THE DECLARATION. tools/state_fields.json: a closed vocabulary, every writer of saved state (and the non-state writers the
census meets), and every field, keyed by (writer, token). A field's `family` names an expansion rule over a table that is
already mechanical (SPEC-ENGINE section 5 through gen_gui3_controls.read_spec; preview morph_core.cpp's kRows; the slot
table's module manifests), never a hand list of members. A field whose ruling is still the lead's reading carries
`open`, printed every run.
THE DEFAULTS LOCK. tools/state_defaults.lock.json: every default and every diff base a saved field depends on, plus
append-only approvals (--approve-default). Modelled on tools/param_id_lock.json and, like it, an owned ledger
(tools/ledger_owner_check.py LEDGERS, .github/CODEOWNERS; ADR-209 item 3: only the human approves a ratchet ledger).

HOW THE WRITERS ARE READ (static, no build). Each built writer's function is found by its declared signature in its
source (comments stripped, string and char literals respected, preprocessor lines blanked), and its body is split into
statements at depth-0 `;`, `{` and `}`. A statement WRITES a sink when it appends to it (`+=`, `.append(`), assigns it,
returns a concatenation of it, formats into it (snprintf), or passes it to a function. Any other member call on a sink
(`.insert(`, `.push_back(`, `.assign(`, `.replace(`, ...), an indexed write or a `<<` is a shape this check does not
read: red unless a form names it. So is a statement that binds a reference or a pointer to a sink, and a `#define`
anywhere in the writer's source whose body names a sink (a write through either never names the sink). What a write
appends is RENDERED: every string and char literal's text in order (adjacent literals joined), every other expression a
gap; snprintf renders its format with each conversion a gap. Lines split at every escape that writes a newline (`\n`,
`\012`, `\x0a`, ...). Each line the rendered text starts gives a token, its leading words (`words`), cut at a space,
`=` or a gap; a line that starts with a gap or holds key text with no key (a computed key or a computed line) is red.
A line a statement writes whole carries the field's declared `values` (a value added to an existing line is a field
too), and the header's version constants spell exactly its declared `versions`. A declared FORM (`is`) names one
statement exactly, whitespace aside, and `times` how many statements it names (default 1): it attributes that
statement to a token, a continuation of the previous line, or a delegate writer; a statement it does not name exactly is
read like any other, and a form that matches a different number of statements is red, so a writer that changes shape
is re-read here, never believed. The plants below write fields in each of these shapes, so they do not share the
reader's assumption (LIBRARY: detector-shares-assumption).

WHAT EACH TAG GATES (BLOCK; the rule's MODULARITY section-5 number in brackets):
  structure  [R5] a declared writer's function is found exactly once; every write in it is attributed; every declared
             form matches its statements exactly, as many as it declares; every delegate is a declared writer; no
             reference, pointer or macro writes a sink.
  undeclared [R1] every token a built writer emits is a declared field of that writer (or a delegate), built; a token
             declared never-saved, or unbuilt, that a writer emits is red; a whole line carries its field's `values`;
             the header writes its declared `versions`; every module manifest key has a class the slot table routes to
             a saved line (morph and flip to fx.key, device to fx.device).
  unwritten  [R2] every declared field of status built is emitted by its writer. An `unbuilt` field prints a HOLE.
  attributes [R3] each writer and field has every attribute from the closed vocabulary; every rests_on resolves (a
             `## ADR-n` or `## GUI-n` heading in DECISIONS.md, a `| Bn |` row in ROADMAP.md, a clause id in SPEC-ENGINE,
             SPEC-WAVETABLE (WT-) or the rack-slot contract (RS-)); every evidence `path::text` names a file holding it.
  family     [R7] each family's members agree with the column they derive from: section 5's class cell -> scope (M and S,
             and "D, saved with the patch", are patch; any other D row needs an override naming its scope and open
             question); kRows' keys are D.2's settings (morph.x and morph.y travel as `morph position`); module keys of
             class device are declared under fx.device, patch-once, and morph and flip keys under fx.key, per corner
             (RS-4.5); every override names a real member.
  defaults   [R4] every tree default and diff base equals the lock, or carries an approval naming an existing ADR whose
             text names the changed member, and a migration that resolves (a clause, an ADR or a file); `pre-release` is
             no migration (ADR-418 r5: changing a default never changes a saved Set; question R4); a tree default the
             lock lacks is red until --append records it; the lock is append-only against origin/main.
  census     [R6] every persistence surface in the preview's and the rack's sources, every C, C++ and Objective-C file
             under tools/engine-preview and tools/rack that git would track (anything naming CLAP's state extension, the
             context one included; an output file stream by any spelling; an fopen-family call unless its mode is a
             literal read-only one; open(2) for writing; a stream write; NSUserDefaults, writeToFile:, writeToURL:,
             createFileAtPath:, a file handle for writing, CFPreferencesSet) is a declared census entry of a writer or
             a non-state writer, and every declared entry still matches one. The tree and a plant's file are matched by
             one pattern matcher.
  clause-reading [R9] the sha256 of each clause the declaration rests on equals the pinned one, so a spec edit makes the
             lead re-read the declaration (param_contract_check's pa4-reading pattern). --pin-clauses prints new pins.
  runtime    [R8] real saves, tokenised: their tokens are declared, built, and among the static extraction's; each line
             carries its field's `values`; the header's version is a declared one; each engine-row id (the word a
             field's `id_at` names: an `<id>` line's, and the id on morph corner, mode, waypoints and lock lines) is a
             host parameter of the build that saved it (a reserved row is none: F3 reversed); each fx.key and fx.device
             address is a key of the module its slot names, of a class that line saves, in the manifest at its pin.
             Only with --runtime <dir> (./verify full): every chunk the preview's bridge_test and smoke wrote there
             (HORDE_STATE_DUMP_DIR, tools/engine-preview/state_dump.h), each named by the build that saved it, with
             that build's host parameter table. A must-fail plant build's saves (`plant` as a word of its name) are
             excluded and counted; bridge_test's ids are synthetic, so only its tokens are read. No chunk, a build with
             no table, or a module with no manifest here: the run prints `KIT-GATE skipped:` and PARTIAL, never GREEN.
             A built field no save exercised prints a HOLE line, never red.
  cleanroom  REPORT, never in the exit code (ADR-247: horde reads, never writes): the clean-room engine's IF-4 writer
             (engine2/core/state/document.cpp at origin/main, in $HORDE_ENGINE2_REPO, the repo rack_check and
             build.sh read) against the IF-4 members declared here. An absent clone is a HOLE.

NOT GATED, printed every run: the open questions (Q1 scope words, Q2 engine Device rows, Q4 page storage, R4 default
changes) and every field's `open` as NOTE lines; page localStorage (a NOTE naming the keys that look like patch state,
until Q4 is ruled); load behaviour as code behaviour; RC-11.1 completeness (known-hole fields print as HOLE); F2 and the
diff bases fixed by code constants (HOLE lines). Known blind spots of the static reader, backstopped by the runtime leg
only on the saves the tests make: the bodies of the helpers a writer calls (put_num, num, escaped, mode_name,
saved_fx) are trusted, not read; an address written as a literal on an fx.key or fx.device line is not checked against
the manifests statically.

MUST-FAIL PLANTS AND MUST-READ-ZERO CONTROLS, every run, on in-memory copies (they test this file, which is horde's):
one or more plants per rule, each of which must add a finding under its own tag and with its own reason to what the real
tree reads; the real tree is every rule's control, and twins built to read zero (a declared token in a new statement
shape, an unbuilt `unwritten` field, an approval whose ADR names its member with a real migration, a well-formed save
with known ids and manifest keys) must add nothing to it. A plant whose anchor text is gone (compared with whitespace
ignored) is red and named as vacuous, as in param_contract_check (whether it should print a HOLE instead is the lead's
ruling, TEST-STANDARD's "Did not run").

Usage:
  python3 tools/state_contract_check.py                       gate; exit 0 green, 1 red
  python3 tools/state_contract_check.py --runtime <dir>       also tokenise every chunk file in <dir>
  python3 tools/state_contract_check.py --append              record tree defaults the lock lacks (never changes one)
  python3 tools/state_contract_check.py --approve-default <field> <ADR-n> <migration>
  python3 tools/state_contract_check.py --pin-clauses         print the clause pins to paste into state_fields.json
"""
import copy
import functools
import hashlib
import json
import os
import pathlib
import re
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
from param_contract_check import read_rows, edit_cell   # after the path insert: section 5 with its raw class cells

DECL = ROOT / "tools/state_fields.json"
LOCK = ROOT / "tools/state_defaults.lock.json"
SPEC = "specs/SPEC-ENGINE.md"
WAVETABLE = "specs/SPEC-WAVETABLE.md"
CONTRACT = "docs/proposals/rack-slot-contract.md"
MODULES = "tools/rack/modules.json"
MORPH_CORE = "tools/engine-preview/morph_core.cpp"
PAGE_FILES = ("docs/design/gui3.html", "docs/design-system/master/components/bundle.js")   # read only (ADR-336)
# The repo rack_check.py and engine-preview/build.sh already read: one variable for one repo.
CLEANROOM = {"env": "HORDE_ENGINE2_REPO", "default": "~/Documents/Claude/cleanroom-engine",
             "ref": "origin/main", "path": "engine2/core/state/document.cpp"}
TAGS = ("structure", "undeclared", "unwritten", "attributes", "family", "defaults", "census", "clause-reading", "runtime")
GAP = "\x00"   # a computed value in rendered text: never a key, never value-only literal text


# ---------------------------------------------------------------- reading C++ without a compiler

_LEX = re.compile(r'//[^\n]*|/\*.*?\*/|R"(?P<d>[^(\s]*)\(.*?\)(?P=d)"|"(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])+\'', re.S)
_SPEC_FMT = re.compile(r"%[-+ #0]*\d*(?:\.\d+)?(?:ll|l|h|z)?[a-zA-Z]")


@functools.lru_cache(maxsize=1024)
def lexed(src):
    """(code, mask): comments blanked to spaces (newlines kept), literals kept; `mask` is `code` with every literal's
    inside replaced by 'x', so braces, parens and semicolons can be counted on it and sliced from `code`."""
    code, mask, at = [], [], 0
    for m in _LEX.finditer(src):
        code.append(src[at:m.start()])
        mask.append(src[at:m.start()])
        t = m.group(0)
        if t.startswith("//") or t.startswith("/*"):
            blank = re.sub(r"[^\n]", " ", t)
            code.append(blank)
            mask.append(blank)
        else:
            code.append(t)
            q = t.index('"') if t.startswith("R") else 0
            mask.append(t[:q + 1] + "x" * (len(t) - q - 2) + t[-1])
        at = m.end()
    code.append(src[at:])
    mask.append(src[at:])
    return "".join(code), "".join(mask)


def norm(s):
    return re.sub(r"\s+", " ", s).strip()


def function_body(src, signature):
    """(body text, None) or (None, why). The definition: the signature (whitespace-insensitive) followed by `{`."""
    code, mask = lexed(src)
    pat = re.compile(r"\s*".join(re.escape(p) for p in re.split(r"\s+", signature.strip())) + r"\s*(?:const\s*)?\{")
    hits = [m for m in pat.finditer(mask)]
    if len(hits) != 1:
        return None, f"its signature `{signature}` is defined {len(hits)} times in the source (must be once)"
    i = hits[0].end() - 1
    depth = 0
    for j in range(i, len(mask)):
        if mask[j] == "{":
            depth += 1
        elif mask[j] == "}":
            depth -= 1
            if depth == 0:
                return code[i + 1:j], None
    return None, "its body's braces do not close"


_PP = re.compile(r"(?m)^[ \t]*#(?:[^\n]*\\\n)*[^\n]*")


def statements(body):
    """Depth-0 pieces of `body` split at `;`, `{` and `}` (a for-header's `;` and a lambda's braces stay inside parens).
    Preprocessor lines are blanked first, so `#endif` never joins the next statement (a `#define` naming a sink is red
    on its own: macro_findings)."""
    body = _PP.sub(lambda m: re.sub(r"[^\n]", " ", m.group(0)), body)
    _, mask = lexed(body)
    out, start, depth = [], 0, 0
    for j, ch in enumerate(mask):
        if ch == "(":
            depth += 1
        elif ch == ")":
            depth -= 1
        elif depth == 0 and ch in ";{}":
            piece = norm(body[start:j])
            if piece:
                out.append(piece)
            start = j + 1
    piece = norm(body[start:])
    if piece:
        out.append(piece)
    return out


_STR = re.compile(r'"(?:\\.|[^"\\])*"')
_LIT = re.compile(r'"(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])+\'')
_WRAP = re.compile(r"std::string(?:_view)?\b")


def render(expr):
    """The text `expr` appends, as the writer would produce it: each string or char literal's text in order, any other
    expression a GAP. `+`, parentheses, braces and the std::string wrappers between literals are nothing, so adjacent
    literals and `std::string("a ") + "b"` join. A ternary's two literals both render: conservative, never a miss."""
    out, at = [], 0
    for m in _LIT.finditer(expr):
        if re.sub(r"[\s+(){};]", "", _WRAP.sub("", expr[at:m.start()])):
            out.append(GAP)
        out.append(m.group(0)[1:-1])
        at = m.end()
    if re.sub(r"[\s+(){};]", "", _WRAP.sub("", expr[at:])):
        out.append(GAP)
    return "".join(out)


def printf_render(stmt):
    """snprintf into a sink writes its format, each conversion a value: the first string literal, conversions GAPs."""
    m = _STR.search(stmt)
    return _SPEC_FMT.sub(GAP, m.group(0)[1:-1]) if m else GAP


# Member calls on a sink. `append` is read like `+=`; every other one writes in a shape this check does not read.
_MEMBER = r"\s*(?:\.|->)\s*(append|insert|push_back|emplace_back|assign|replace|swap|resize|operator\s*\+=)\s*\("


def emission(stmt, sinks):
    """(shape, rendered text) when `stmt` writes one of `sinks`, else None. Shapes: `append` (+=, .append, =, a return
    concatenation: the rendered text is read), `printf` (snprintf into the sink: its format is read), `call` (the sink
    passed to a function: rendered whole, so only a form attributes it), `opaque` (any other member call, an indexed
    write, `<<`: red unless a form names it)."""
    for x in sinks:
        s = re.escape(x)
        m = re.search(r"(?<![\w.>])%s\s*\+=(.*)$" % s, stmt)
        if m:
            return "append", render(m.group(1))
        m = re.search(r"(?<![\w.>])%s%s" % (s, _MEMBER), stmt)
        if m:
            return ("append", render(stmt[m.end():])) if m.group(1) == "append" else ("opaque", "")
        if re.search(r"(?<![\w.>])%s\s*\[[^\]]*\]\s*=(?!=)" % s, stmt) or re.search(r"(?<![\w.>])%s\s*<<" % s, stmt):
            return "opaque", ""
        m = re.search(r"(?<![\w.>:])%s\s*=(?!=)(.*)$" % s, stmt)
        if m:
            return "append", render(m.group(1))
        if re.search(r"\b(?:std::)?v?s?n?printf\s*\(\s*%s\b" % s, stmt):
            return "printf", printf_render(stmt)
        if re.search(r"[(,]\s*%s\s*[,)]" % s, stmt):
            return "call", render(stmt)
        m = re.search(r"\breturn\b(.*)$", stmt)
        if m and "+" in m.group(1) and re.search(r"(?<![\w.>])%s\b" % s, m.group(1)):
            return "append", render(m.group(1))
    return None


def value_only(lit):
    """Text that carries no key: only value formatting and JSON punctuation after formats and escapes go."""
    rest = re.sub(r"\\.", "", _SPEC_FMT.sub("", lit))
    return re.fullmatch(r"[\s,\[\]{}]*", rest) is not None


def line_key(seg, words):
    """The key a rendered line starts with: its leading `words` identifiers, cut at a space, `=` or a GAP. None when it
    starts with none, or its first word holds a conversion or a GAP (a computed key: `o%u.%s=`)."""
    head = re.match(r"([A-Za-z_][\w.\-]*)((?: [A-Za-z_][\w.\-]*)*)", seg)
    first = re.split(r"[ =]", seg, maxsplit=1)[0]
    if not head or "%" in first or GAP in first:
        return None
    return " ".join((head.group(1) + head.group(2)).split(" ")[:words]).split("=")[0]


# Every escape that writes a newline, not only `\n`: a line written as `\012tempo` or `\x0atempo` is a line (C reads at
# most three octal digits; a hex escape runs on, so `\x0a` followed by a hex digit is another byte).
_NEWLINE = re.compile(r"\\n|\\0?12(?![0-7])|\\x0*[aA](?![0-9a-fA-F])|\\u000[aA]|\\U0000000[aA]")


def read_lines(text, words):
    """(tokens, unread, counts): each line of the rendered `text` gives its key; `unread` holds the index of each line
    that has key-bearing text but starts with no key, or starts with a computed value (0 is the line the statement
    continues or starts: a GAP there is a line nobody can read, since the reader cannot tell a continuation from a new
    line); `counts` holds (key, value positions) for each line this statement both starts and ends, so a value added to
    an existing line is counted against the field's declared `values`."""
    toks, unread, counts = [], [], []
    segs = _NEWLINE.split(text)
    for i, seg in enumerate(segs):
        if not seg:
            continue
        key = line_key(seg, words)
        if key is not None:
            toks.append(key)
            if i < len(segs) - 1:   # a newline follows: the whole line is in this statement
                rest = seg[len(" ".join(seg.split(" ")[:len(key.split(" "))])):]
                counts.append((key, len([p for p in rest.split(" ") if p])))
        elif seg.startswith(GAP) or not value_only(seg.replace(GAP, "")):
            unread.append(i)
    return toks, unread, counts


def arity_ok(spec, n):
    """A field's `values`: `3` exactly three, `3+` three or more (an opaque inner grammar), `2+3n` two plus whole
    triples (a counted list)."""
    m = re.fullmatch(r"(\d+)(?:\+(?:(\d+)n)?)?", str(spec))
    if not m:
        return False
    base = int(m.group(1))
    if "+" not in str(spec):
        return n == base
    if m.group(2) is None:
        return n >= base
    return n >= base and (n - base) % int(m.group(2)) == 0


def _squeeze(t):
    return re.sub(r"\s+", lambda m: " " if 0 < m.start() and m.end() < len(t) and
                  re.match(r"\w", t[m.start() - 1]) and re.match(r"\w", t[m.end()]) else "", t)


def canon(stmt):
    """A statement with every space outside its literals dropped unless it parts two identifiers: the form an exact
    `is` is compared in, so a reformatting moves nothing and any other edit unmatches it."""
    out, at = [], 0
    for m in _LIT.finditer(stmt):
        out += [_squeeze(stmt[at:m.start()]), m.group(0)]
        at = m.end()
    return "".join(out + [_squeeze(stmt[at:])])


def _alias(sinks):
    s = "|".join(re.escape(x) for x in sinks)
    return re.compile(r"(?<![\w&])&\s*(?:%s)\b(?!\s*[\[.(])|[\w>]\s*[&*]\s*\w+\s*(?:=|\{)\s*&?\s*(?:%s)\b(?!\s*[\[.(])"
                      r"|\bstd::ref\s*\(\s*(?:%s)\s*\)" % (s, s, s))


def extract(src, w, fields=None):
    """(tokens, findings) for one built `lines` writer: {token: count}, [(tag, msg)]. `fields`, {token: field}, adds the
    arity rule: a line a statement writes whole carries the field's declared `values`."""
    find, tokens = [], {}
    body, why = function_body(src, w["function"])
    if body is None:
        return tokens, [("structure", f"writer {w['id']}: {why}")]
    forms = w.get("forms", [])
    exact = [canon(norm(f["is"])) for f in forms]
    used = [0] * len(forms)
    alias = _alias(w["sinks"])
    for st in statements(body):
        if alias.search(st):
            find.append(("structure", f"writer {w['id']}: binds a reference or a pointer to a sink (`{st[:110]}`): a "
                                      "write through it is not read; write the sink by its own name"))
            continue
        e = emission(st, w["sinks"])
        if e is None:
            continue
        shape, text = e
        # A form names ONE statement exactly (canon), never a substring of one: `text += line` must not vouch for
        # `text += line2`, nor `text += '\n'` for `text += '\n' + tempo_line(s)`.
        matched = [i for i, f in enumerate(exact) if f == canon(st)]
        for i in matched:
            used[i] += 1
        token_forms = [forms[i]["token"] for i in matched if "token" in forms[i]]
        if shape == "opaque":
            if not matched:
                find.append(("structure", f"writer {w['id']}: writes a sink in a shape this check does not read "
                                          f"(`.insert(`, `.push_back(`, an indexed write, `<<`, ...): `{st[:110]}`; "
                                          "write it with += or .append, or declare a form"))
            continue
        toks, unread, counts = read_lines(text, w.get("words", 1))
        if matched:
            unread = []   # the statement is pinned verbatim: what it writes is the form's
        if unread:
            find.append(("structure", f"writer {w['id']}: unattributed emission (a line whose key is computed or "
                                      f"formatted, and no form names it): `{st[:110]}`"))
            continue
        got = toks + token_forms
        if not (got or matched or (shape == "append" and GAP not in text)):
            find.append(("structure", f"writer {w['id']}: unattributed emission `{st[:110]}` (no key-bearing "
                                      "literal and no declared form: declare it, or it saves a field nobody names)"))
            continue
        for key, n in counts:
            f = (fields or {}).get(key)
            if f is not None and "values" in f and not arity_ok(f["values"], n):
                find.append(("undeclared", f"writer {w['id']}: its `{key}` line carries {n} values, the field declares "
                                           f"{f['values']} (a value added to a line is a field nobody declared): "
                                           f"`{st[:110]}`"))
        for t in got:
            tokens[t] = tokens.get(t, 0) + 1
    for i, f in enumerate(forms):
        if not used[i]:
            find.append(("structure", f"writer {w['id']}: its form `{f['is']}` matches no statement exactly (the "
                                      "writer changed shape: re-read it and the declaration)"))
        elif used[i] != f.get("times", 1):
            # A form vouches for the statements it was declared for, not for a copy of them: a second id loop over
            # another table would write `<id>` lines the declaration never counted.
            find.append(("structure", f"writer {w['id']}: its form `{f['is']}` matches {used[i]} statements, declared "
                                      f"{f.get('times', 1)} (a copied statement is a new write: declare it)"))
    return tokens, find


def macro_findings(src, w):
    """A `#define` anywhere in a writer's source whose body names one of its sinks: a write through a macro never names
    the sink where it is used, so the statement reader cannot see it."""
    out = []
    for m in _PP.finditer(lexed(src)[0]):
        d = re.match(r"\s*#\s*define\s+(\w+)(.*)", m.group(0), re.S)
        if d and any(re.search(r"\b%s\b" % re.escape(x), d.group(2)) for x in w["sinks"]):
            out.append(("structure", f"writer {w['id']}: macro `{d.group(1)}` in {w['source']} names a sink: a write "
                                     "through a macro is not read; write the sink in the function"))
    return out


# ---------------------------------------------------------------- the world: every input, so plants can copy it

def read(path):
    p = ROOT / path
    return p.read_text(encoding="utf-8", errors="replace") if p.exists() else None


def git(tree, *args):
    return subprocess.run(["git", "-C", str(tree), *args], capture_output=True, text=True)


def sibling_manifests(mods):
    """{module key: (manifest dict or None, why)}: in-tree ones from the file; a sibling's at its pin, read with git show."""
    out = {}
    for m in mods["modules"]:
        if not m["tree"] or m.get("manifest_in_repo"):
            text = read(m["manifest"])
            out[m["key"]] = (json.loads(text), "in-tree") if text else (None, f"{m['manifest']} is missing")
            continue
        tree = pathlib.Path(os.environ.get(m["tree"]["var"]) or os.path.expanduser(m["tree"]["default"]))
        pin = (read(m["tree"]["pin"]) or "").split()
        if not tree.is_dir() or not pin:
            out[m["key"]] = (None, f"no tree at ${m['tree']['var']} (or its pin): its keys are not expanded")
            continue
        r = git(tree, "show", f"{pin[0]}:{m['manifest']}")
        out[m["key"]] = (json.loads(r.stdout), f"pin {pin[0][:10]}") if r.returncode == 0 else \
            (None, f"its manifest is not at pin {pin[0][:10]}")
    return out


def load_world():
    w = {"decl": json.loads(DECL.read_text(encoding="utf-8")),
         "lock": json.loads(LOCK.read_text(encoding="utf-8")) if LOCK.exists() else {"defaults": {}, "approvals": []},
         "files": {}}
    w["modules"] = json.loads(read(MODULES))
    w["manifests"] = sibling_manifests(w["modules"])
    r = subprocess.run(["git", "-C", str(ROOT), "show", f"origin/main:{LOCK.relative_to(ROOT)}"],
                       capture_output=True, text=True)
    w["origin_lock"] = json.loads(r.stdout) if r.returncode == 0 else None
    return w


def file_text(w, path):
    if path not in w["files"]:
        w["files"][path] = read(path)
    return w["files"][path]


def with_file(w, path, text):
    """A copy of the world with one file's text replaced (the plants' edit)."""
    file_text(w, path)
    c = dict(w)
    c["files"] = dict(w["files"])
    c["files"][path] = text
    return c


def with_decl(w, fn):
    c = dict(w)
    c["decl"] = copy.deepcopy(w["decl"])
    fn(c["decl"])
    return c


def with_lock(w, fn):
    c = dict(w)
    c["lock"] = copy.deepcopy(w["lock"])
    fn(c["lock"])
    return c


# ---------------------------------------------------------------- the families' members

@functools.lru_cache(maxsize=16)
def _spec_rows(text):
    return read_rows(text)[0]


def spec_rows(w):
    return _spec_rows(file_text(w, SPEC))


def d2_rows(w):
    """kRows of morph_core.cpp: [(key, default)]."""
    return _d2_rows(file_text(w, MORPH_CORE))


@functools.lru_cache(maxsize=16)
def _d2_rows(src):
    m = re.search(r"kRows\[kSettings\]\s*=\s*\{(.*?)\n\};", lexed(src)[0], re.S)
    if not m:
        return None
    return [(k, float(d)) for k, d in re.findall(r'row\("([^"]+)",\s*[-+0-9.eE]+,\s*[-+0-9.eE]+,\s*([-+0-9.eE]+)', m.group(1))]


def d2_table_keys(w):
    t = file_text(w, SPEC)
    i = t.index("\n### D.2 ")
    j = t.index("\n### ", i + 1)
    return [k for k in re.findall(r"^\| `([^`]+)` \|", t[i:j], re.M)]


def module_keys(w):
    """{(module, address): (class, default)} over the slot table's manifests, plus the slot-supplied io pair
    (slot_table.cpp, RS-4.6 and RS-4.7: Device class, default 0, when a module does not own both io keys). A flip key
    with fewer than two values is a constant the table keeps out (ADR-412), so no save writes it. And the HOLEs."""
    keys, holes = {}, []
    for key, (man, why) in w["manifests"].items():
        if man is None:
            holes.append(f"module `{key}`: {why}")
            continue
        addrs = set()
        for p in man["params"]:
            n = len(p.get("values", [])) or int(p.get("steps", 0) or 0)
            if p.get("class") == "flip" and n < 2:
                continue
            keys[(man["module"], p["address"])] = (p.get("class"), p.get("default"))
            addrs.add(p["address"])
        if not {"io.inGain", "io.outGain"} <= addrs:
            for a in ("io.inGain", "io.outGain"):
                keys[(man["module"], a)] = ("device", 0)
    return keys, holes


# ---------------------------------------------------------------- the rules

def resolvers(w):
    return _resolvers(file_text(w, "DECISIONS.md"), file_text(w, "ROADMAP.md"), file_text(w, SPEC),
                      file_text(w, CONTRACT) or "", file_text(w, WAVETABLE) or "")


@functools.lru_cache(maxsize=16)
def _resolvers(dec, road, spec, contract, wavetable):
    heads = set(re.findall(r"^## ((?:ADR|GUI)-\d+)\b", dec, re.M))
    rows = set(re.findall(r"^\| ((?:B|GB)\d+) \|", road, re.M))

    @functools.lru_cache(maxsize=None)
    def ok(ref):
        if re.fullmatch(r"(?:ADR|GUI)-\d+", ref):
            return ref in heads
        if re.fullmatch(r"G?B\d+", ref):
            return ref in rows
        if re.fullmatch(r"\d+(?:\.\d+)+", ref):
            return re.search(r"^#+ %s " % re.escape(ref), spec, re.M) is not None
        pat = r"(?<![\w.-])%s(?![\w])" % re.escape(ref)
        if ref.startswith("RS-"):
            return re.search(pat, contract) is not None
        if ref.startswith("WT-"):
            return re.search(r"^\| %s \|" % re.escape(ref), wavetable, re.M) is not None
        return re.search(pat, spec) is not None
    return ok


@functools.lru_cache(maxsize=64)
def _adr_text(dec, adr):
    m = re.search(r"^## %s\b.*?(?=^## |\Z)" % re.escape(adr), dec, re.M | re.S)
    return m.group(0) if m else ""


def adr_names(w, adr, lock_key):
    """Does `adr`'s section of DECISIONS.md name the member `lock_key` locks? (the key after its prefix, or a base's
    file name), so an approval cannot borrow any ADR that happens to exist."""
    member = lock_key.split("#")[0].rsplit("/", 1)[-1] if lock_key.startswith("base:") else lock_key.rsplit(":", 1)[-1]
    return member in _adr_text(file_text(w, "DECISIONS.md"), adr)


def vocab_ok(vocab, kind, value):
    allowed = vocab[kind]
    if value in allowed:
        return True
    return any(k.endswith(":<base>") and value.startswith(k[:-6]) and value[len(k) - 6:] in vocab.get("diff_base", {})
               or k.endswith(":<reason>") and value.startswith(k[:-8]) and len(value) > len(k) - 8
               for k in allowed)


def attribute_findings(w, ok):
    d, out = w["decl"], []
    voc = d["vocabulary"]
    writers = {x["id"]: x for x in d["writers"]}
    for x in d["writers"]:
        for a in ("id", "owner", "status", "extractor"):
            if not x.get(a):
                out.append(("attributes", f"writer {x.get('id')}: no `{a}`"))
        if x.get("owner") not in voc["owner"]:
            out.append(("attributes", f"writer {x['id']}: owner `{x.get('owner')}` is not in the vocabulary"))
        if x.get("status") not in voc["writer_status"]:
            out.append(("attributes", f"writer {x['id']}: status `{x.get('status')}` is not in the vocabulary"))
        if x.get("extractor") not in voc["extractor"]:
            out.append(("attributes", f"writer {x['id']}: extractor `{x.get('extractor')}` is not in the vocabulary"))
        if x.get("status") == "built" and x.get("source") and file_text(w, x["source"]) is None:
            out.append(("attributes", f"writer {x['id']}: its source {x['source']} does not exist"))
        for r in x.get("rests_on", []):
            if not ok(r):
                out.append(("attributes", f"writer {x['id']}: rests_on `{r}` resolves to nothing"))
    for f in d["fields"]:
        name = f"field {f.get('writer')}/{f.get('token')}"
        if f.get("writer") not in writers:
            out.append(("attributes", f"{name}: its writer is not declared"))
        if not f.get("owner") or f["owner"] not in voc["owner"]:
            out.append(("attributes", f"{name}: owner `{f.get('owner')}` is not in the vocabulary"))
        if f.get("scope") not in voc["scope"]:
            out.append(("attributes", f"{name}: scope `{f.get('scope')}` is not in the vocabulary"))
        load = f.get("load") or {}
        for leg in ("host", "patch", "absent"):
            if load.get(leg) not in voc["load_" + leg]:
                out.append(("attributes", f"{name}: load.{leg} `{load.get(leg)}` is not in the vocabulary"))
        if not f.get("migration") or not vocab_ok(voc, "migration", f["migration"]):
            out.append(("attributes", f"{name}: migration `{f.get('migration')}` is missing or not in the vocabulary"))
        if f.get("status") not in voc["status"]:
            out.append(("attributes", f"{name}: status `{f.get('status')}` is not in the vocabulary"))
        if not f.get("rests_on"):
            out.append(("attributes", f"{name}: rests on nothing"))
        for r in f.get("rests_on", []):
            if not ok(r):
                out.append(("attributes", f"{name}: rests_on `{r}` resolves to nothing"))
        if f.get("status") == "built" and not f.get("evidence"):
            out.append(("attributes", f"{name}: a built field names no evidence"))
        for e in f.get("evidence", []):
            path, _, has = e.partition("::")
            text = file_text(w, path)
            if text is None or has not in text:
                out.append(("attributes", f"{name}: evidence `{e}` does not resolve (file or text gone)"))
        if f.get("family") and f["family"] not in d["families"]:
            out.append(("attributes", f"{name}: family `{f['family']}` is not declared"))
    for k, refs in voc["owner"].items():
        for r in refs:
            if not ok(r):
                out.append(("attributes", f"owner `{k}`: its clause `{r}` resolves to nothing"))
    return out


def static_findings(w):
    """(tokens per writer, findings) for structure, undeclared, unwritten."""
    d, out = w["decl"], []
    writers = {x["id"]: x for x in d["writers"]}
    fields = {}
    for f in d["fields"]:
        fields.setdefault(f["writer"], {})[f["token"]] = f
    emitted = {}
    never = {f["token"] for f in d["fields"] if f["status"] == "never-saved"}
    for x in d["writers"]:
        if x["status"] != "built" or x["extractor"] != "lines":
            continue
        src = file_text(w, x["source"])
        if src is None:
            out.append(("structure", f"writer {x['id']}: its source {x['source']} is missing"))
            continue
        toks, find = extract(src, x, fields.get(x["id"], {}))
        out += find + macro_findings(src, x)
        emitted[x["id"]] = toks
        for f in x.get("forms", []):
            if "delegate" in f and f["delegate"] not in writers:
                out.append(("structure", f"writer {x['id']}: delegates to `{f['delegate']}`, which is not declared"))
        for t in toks:
            f = fields.get(x["id"], {}).get(t)
            if f is None and t in never:
                out.append(("undeclared", f"writer {x['id']} emits `{t}`, which the declaration says is never saved"))
            elif f is None:
                out.append(("undeclared", f"writer {x['id']} emits `{t}`, which no field declares"))
            elif f["status"] == "never-saved":
                out.append(("undeclared", f"writer {x['id']} emits `{t}`, which the declaration says is never saved"))
            elif f["status"] != "built":
                out.append(("undeclared", f"writer {x['id']} emits `{t}`, declared `{f['status']}`: mark it built"))
        for f in x.get("forms", []):
            vf = fields.get(x["id"], {}).get(f.get("token"))
            if vf is None or "versions" not in vf:
                continue
            # The header's versions: each constant the pinned statement names must spell `<token> <n>` with n a
            # declared version, so a new version (kStateMagic8, or kStateMagic7 respelled) is a migration event here.
            got = set()
            for ident in sorted(set(re.findall(r"\b(k\w*?\d+)\b", f["is"]))):
                m = re.search(r"\b%s\s*=\s*\"%s (\d+)\"" % (re.escape(ident), re.escape(vf["token"])), lexed(src)[0])
                if m is None:
                    out.append(("undeclared", f"writer {x['id']}: `{ident}` in its header statement does not read as "
                                              f"`{vf['token']} <version>` in {x['source']}"))
                else:
                    got.add(int(m.group(1)))
            if got and got != set(vf["versions"]):
                out.append(("undeclared", f"writer {x['id']}: its header writes versions {sorted(got)}, the field "
                                          f"declares {vf['versions']} (a version change is a migration event, ADR-197)"))
        for t, f in fields.get(x["id"], {}).items():
            if f["status"] == "built" and t not in toks:
                out.append(("unwritten", f"field {x['id']}/{t} is declared built, but its writer emits no `{t}`"))
    # Every manifest key must have a class the slot table routes to a saved line.
    keys, _ = module_keys(w)
    routed = {c for f in d["fields"] if f.get("family", "").startswith("module-keys:")
              for c in f["family"].split(":", 1)[1].split("|")}
    for (mod, addr), (cls, _) in sorted(keys.items()):
        if cls not in routed:
            out.append(("undeclared", f"module `{mod}` key `{addr}` has class `{cls}`, which no fx field saves"))
    return emitted, out


def family_findings(w):
    d, out = w["decl"], []
    fam = {f["family"]: f for f in d["fields"] if f.get("family")}
    scope_of = d["families"]
    rows = spec_rows(w)
    f5 = fam.get("spec5-rows")
    if f5:
        cmap = scope_of["spec5-rows"]["class_scope"]
        overrides = f5.get("overrides", {})
        dkeys = set()
        for r in rows:
            if r["reserved"]:
                continue
            want = cmap.get(r["class_cell"])
            if want is None:
                out.append(("family", f"section 5 row `{r['key']}` has class cell `{r['class_cell']}`, which "
                                      "spec5-rows' class_scope does not map to a scope (declare how it is saved)"))
            elif want == "override":
                dkeys.add(r["key"])
                if r["key"] not in overrides:
                    out.append(("family", f"section 5 row `{r['key']}` ({r['class_cell']}) needs an override naming "
                                          "its scope and open question"))
            elif want != f5["scope"]:
                out.append(("family", f"section 5 row `{r['key']}`: class maps to `{want}`, field says `{f5['scope']}`"))
        for k, o in overrides.items():
            if k not in dkeys:
                out.append(("family", f"spec5-rows override `{k}` names no Device row that needs one"))
            if o.get("scope") not in d["vocabulary"]["scope"]:
                out.append(("family", f"spec5-rows override `{k}`: scope `{o.get('scope')}` is not in the vocabulary"))
    fd = fam.get("d2-rows")
    if fd:
        kr = d2_rows(w)
        if kr is None:
            out.append(("family", f"{MORPH_CORE}: kRows did not read (the table moved: re-read it here)"))
        else:
            want = [k for k in d2_table_keys(w) if k not in scope_of["d2-rows"]["elsewhere"]]
            have = [k for k, _ in kr]
            for k in have:
                if k not in want:
                    out.append(("family", f"kRows key `{k}` is not a setting of D.2's table"))
            for k in want:
                if k not in have:
                    out.append(("family", f"D.2's setting `{k}` is not in kRows (no save writes it)"))
            if fd["scope"] != scope_of["d2-rows"]["scope"]:
                out.append(("family", f"`morph setting`: scope `{fd['scope']}`, D.2 and RC-11.1 say "
                                      f"`{scope_of['d2-rows']['scope']}`"))
    for fname, rule in scope_of.items():
        if not fname.startswith("module-keys:"):
            continue
        f = fam.get(fname)
        if f is None:
            out.append(("family", f"no field declares family `{fname}`"))
            continue
        if f["token"] != rule["token"] or f["scope"] != rule["scope"]:
            out.append(("family", f"family `{fname}` must be `{rule['token']}` with scope `{rule['scope']}` "
                                  f"({rule['rests']}); declared `{f['token']}` with scope `{f['scope']}`"))
    return out


def tree_defaults(w):
    """({lock key: tree value}, holes)"""
    out = {}
    for r in spec_rows(w):
        out[f"spec5:{r['key']}"] = r["default_v"]
    for k, v in d2_rows(w) or []:
        out[f"d2:{k}"] = v
    keys, holes = module_keys(w)
    for (mod, addr), (_, dv) in keys.items():
        out[f"module:{mod}:{addr}"] = dv
    for base in w["decl"]["vocabulary"]["diff_base"].values():
        for src in base.get("lock", []):
            if src.startswith("file:"):
                text = file_text(w, src[5:])
                if text is not None:
                    out[f"base:{src[5:]}"] = hashlib.sha256(text.encode("utf-8")).hexdigest()
            elif src.startswith("json:"):
                path, _, key = src[5:].partition("#")
                text = file_text(w, path)
                if text is not None:
                    out[f"base:{path}#{key}"] = json.loads(text).get(key)
    return out, holes


def default_findings(w, ok):
    out = []
    tree, _ = tree_defaults(w)
    lock = w["lock"]
    locked = lock.get("defaults", {})
    approvals = {}
    for a in lock.get("approvals", []):
        adr = a.get("adr", "")
        if not (ok(adr) and adr.startswith("ADR-") and a.get("migration")):
            out.append(("defaults", f"approval for `{a.get('field')}` names `{adr}` and migration "
                                    f"`{a.get('migration')}`: an existing ADR and a migration are both required"))
            continue
        if not adr_names(w, adr, a.get("field", "")):
            out.append(("defaults", f"approval for `{a['field']}` names {adr}, whose text does not name the member it "
                                    "changes (an approval cannot borrow any ADR that exists)"))
            continue
        if a["migration"] == "pre-release":
            # ADR-418 r5 (the human, 2026-11-28): saves hold absolute values "so re-voicing the bank or changing a
            # default never changes a saved Set". While F2 stands, an approved change of a base moves every preview
            # save the human has in a Live Set, so no relaxation is read into the ruling here (question R4).
            out.append(("defaults", f"approval for `{a['field']}`: `pre-release` is no migration (ADR-418 r5: changing "
                                    "a default never changes a saved Set); name the migration that keeps saves"))
            continue
        if not (ok(a["migration"]) or (ROOT / a["migration"]).exists()):
            out.append(("defaults", f"approval for `{a['field']}`: migration `{a['migration']}` resolves to nothing"))
            continue
        approvals.setdefault(a["field"], []).append(a)
    missing = []
    for k, v in sorted(tree.items()):
        if k not in locked:
            missing.append(k)
            continue
        if locked[k] == v:
            continue
        if not [a for a in approvals.get(k, []) if a.get("to") == v]:
            out.append(("defaults", f"`{k}` changed {locked[k]!r} -> {v!r} with no approval (ADR-197: an ADR and a "
                                    "migration; --approve-default records one)"))
    if missing:
        out.append(("defaults", f"{len(missing)} tree defaults are not in the lock (first: {missing[0]}): "
                                "record them with --append in the same PR"))
    if w.get("origin_lock"):
        o = w["origin_lock"]
        for k, v in o.get("defaults", {}).items():
            if locked.get(k, object()) != v:
                out.append(("defaults", f"the lock is append-only: origin/main's `{k}` = {v!r} is gone or changed"))
        mine = [json.dumps(a, sort_keys=True) for a in lock.get("approvals", [])]
        for a in o.get("approvals", []):
            if json.dumps(a, sort_keys=True) not in mine:
                out.append(("defaults", f"the lock is append-only: origin/main's approval for `{a.get('field')}` "
                                        "is gone or changed"))
    return out


# A persistence surface: anything naming CLAP's state extension (its types and ids, the context one included, however
# declared or initialised), an output file stream (by any spelling: `using std::ofstream` drops the prefix), an fopen
# family call unless its mode is a literal read-only one (a mode held in a variable counts), open(2) for writing, a
# CLAP stream write, and the Cocoa and CoreFoundation writers. `#include <fstream>` is no surface: include lines go.
_SURFACE = re.compile(r"\bclap_plugin_state\w*|\bCLAP_EXT_STATE\w*|"
                      r"\b(?:w?ofstream|w?fstream|basic_o?fstream)\b|"
                      r"\bf(?:re|d)?open\s*\((?![^;]*\"rb?\"\s*\))|\bopen\s*\([^;]*\bO_(?:WRONLY|RDWR|CREAT)\b|"
                      r"\w+\s*->\s*write\s*\(|\bNSUserDefaults\b|\bwriteTo(?:File|URL)\s*:|\bcreateFileAtPath\s*:|"
                      r"\bfileHandleFor(?:Writing|Updating)|\bCFPreferencesSet")
_INCLUDE = re.compile(r"(?m)^[ \t]*#[ \t]*(?:include|import)\b[^\n]*")


@functools.lru_cache(maxsize=64)
def surfaces(text):
    """The normalised code lines of `text` (comments stripped) that hold a persistence surface."""
    code = _INCLUDE.sub("", lexed(text)[0])
    out = []
    for m in _SURFACE.finditer(code):
        a = code.rfind("\n", 0, m.start()) + 1
        b = code.find("\n", m.end())
        out.append(norm(code[a:b if b >= 0 else len(code)]))
    return out


def page_keys(w):
    """[(file, key)]: every page localStorage.setItem key, a constant's name resolved to its string."""
    out = []
    for path in PAGE_FILES:
        text = file_text(w, path) or ""
        for key in re.findall(r"localStorage\.setItem\(\s*([^,]+),", text):
            k = key.strip()
            const = re.search(r"\b%s\s*=\s*['\"]([^'\"]+)['\"]" % re.escape(k), text) if re.fullmatch(r"\w+", k) else None
            out.append((path, const.group(1) if const else k.strip("'\"")))
    return out


def _pattern(pat):
    """A census include pattern as a regex over repo-relative paths: `**/` any number of directories (none too), `*` and
    `?` never cross `/`. ONE matcher for the tree and for a plant's file, so the plants test the tree the gate reads."""
    out, i = [], 0
    while i < len(pat):
        if pat.startswith("**/", i):
            out.append(r"(?:[^/]+/)*")
            i += 3
        elif pat[i] == "*":
            out.append(r"[^/]*")
            i += 1
        elif pat[i] == "?":
            out.append(r"[^/]")
            i += 1
        elif pat[i] == "{":
            j = pat.index("}", i)
            out.append("(?:" + "|".join(re.escape(x) for x in pat[i + 1:j].split(",")) + ")")
            i = j + 1
        else:
            out.append(re.escape(pat[i]))
            i += 1
    return re.compile("".join(out) + r"\Z")


@functools.lru_cache(maxsize=1)
def _tree_files():
    """Every file git would track under the tree, tracked or new (ignored build output is not source). Outside a git
    checkout (a `git archive` export) every file on disk, so the census never silently reads nothing."""
    r = git(ROOT, "ls-files", "--cached", "--others", "--exclude-standard")
    if r.returncode == 0:
        return tuple(r.stdout.splitlines())
    return tuple(os.path.relpath(os.path.join(d, f), ROOT) for d, _, fs in os.walk(ROOT) for f in fs)


def census_files(w):
    pats = [_pattern(p) for p in w["decl"]["census"]["include"]]
    files = {p for p in set(_tree_files()) | set(w["files"]) if any(x.match(p) for x in pats)}
    return files - set(w["decl"]["census"]["exclude"])   # a dict: path -> why it is no shell (a test, render or probe)


def census_findings(w):
    d, out = w["decl"], []
    files = census_files(w)
    entries = [(x["id"], e) for x in d["writers"] for e in x.get("census", [])]
    hit = [0] * len(entries)
    for path in sorted(files):
        text = file_text(w, path)
        if text is None:
            continue
        for line in surfaces(text):
            mine = [i for i, (_, e) in enumerate(entries) if e["file"] == path and norm(e["has"]) in line]
            if not mine:
                out.append(("census", f"{path}: a persistence surface no writer declares: `{line[:110]}`"))
            for i in mine:
                hit[i] += 1
    for i, (wid, e) in enumerate(entries):
        if not hit[i]:
            out.append(("census", f"writer {wid}: census entry `{e['file']}` `{e['has']}` matches no surface"))
    return out


def clause_text(w, cid):
    return _clause_text(file_text(w, CONTRACT) or "" if cid.startswith("RS-") else file_text(w, SPEC), cid)


@functools.lru_cache(maxsize=1024)
def _clause_text(text, cid):
    i = text.find("\n### %s " % cid)
    if i >= 0:
        j = text.find("\n### ", i + 1)
        return text[i + 1:j if j >= 0 else len(text)]
    m = re.search(r"^(?:\| %s \||\s*- \*\*%s(?![\w.-])).*$" % (re.escape(cid), re.escape(cid)), text, re.M)
    return m.group(0) if m else None


def clause_pins(w):
    return {cid: (hashlib.sha256(t.encode("utf-8")).hexdigest()[:16] if (t := clause_text(w, cid)) else None)
            for cid in w["decl"]["clauses"]}


def clause_findings(w):
    out = []
    now = clause_pins(w)
    for cid, pin in w["decl"]["clauses"].items():
        if now[cid] is None:
            out.append(("clause-reading", f"clause {cid} is not found where the declaration reads it"))
        elif now[cid] != pin:
            out.append(("clause-reading", f"clause {cid} changed (pinned {pin}, now {now[cid]}): re-read the fields "
                                          "that rest on it, then --pin-clauses"))
    return out


# ---------------------------------------------------------------- the runtime leg: real saves, tokenised

def tokenise(text):
    """[(token, words)] of one preview chunk, in the declaration's names: the header's token is its line less the
    version, an engine-row line's is `<id>`, a morph line's its first two words, any other line's its first word.
    `words` is the whole line split at spaces, so a field's `values`, `id_at`, `address` and `names_module` read it."""
    lines = text.split("\n")
    head = lines[0].split(" ")
    toks = [(" ".join(head[:-1]), head)]
    for ln in lines[1:]:
        if not ln:
            continue
        words = ln.split(" ")
        if re.match(r"\d+ ", ln):
            toks.append(("<id>", words))
        elif ln.startswith("morph "):
            toks.append((" ".join(words[:2]), words))
        else:
            toks.append((words[0], words))
    return toks


def reach(w, wid):
    """`wid` and every writer it delegates to, transitively."""
    writers = {x["id"]: x for x in w["decl"]["writers"]}
    seen, todo = [], [wid]
    while todo:
        x = todo.pop()
        if x in seen or x not in writers:
            continue
        seen.append(x)
        todo += [f["delegate"] for f in writers[x].get("forms", []) if "delegate" in f]
    return seen


def runtime_findings(w, corpus, static, wid="preview.chunk"):
    """(findings, observed tokens, modules whose keys went unchecked) for corpus [(name, text, host ids or None)]:
    every token declared, built and static; its line carries the field's declared `values`; the header's version is a
    declared one; every engine-row id (the word `id_at` names) a host parameter of the build that saved it, where that
    build's table is known; every FX key's address (`address`) a key of the module its slot names (`names_module`), of
    a class the field's family saves, where that module's manifest is known (at its pin)."""
    out, seen, unchecked = [], set(), set()
    dec = {f["token"]: f for x in reach(w, wid) for f in w["decl"]["fields"] if f["writer"] == x}
    stat = set().union(*[set(static.get(x, {})) for x in reach(w, wid)])
    mkeys, _ = module_keys(w)
    known = {m["module"]: m["key"] for m in w["modules"]["modules"]}
    for name, text, ids in corpus:
        try:
            toks = tokenise(text)
        except (ValueError, IndexError) as e:
            out.append(("runtime", f"{name}: does not tokenise ({e})"))
            continue
        slots = {}
        for t, words in toks:
            seen.add(t)
            f = dec.get(t)
            line = " ".join(words)[:80]
            if f is None:
                out.append(("runtime", f"{name}: a real save holds `{t}`, which no field of {wid} declares"))
                continue
            if f["status"] not in ("built", "reader-only"):
                out.append(("runtime", f"{name}: a real save holds `{t}`, declared `{f['status']}`"))
            elif f["status"] == "built" and t not in stat:
                out.append(("runtime", f"{name}: a real save holds `{t}`, which the static reading of {wid} does not "
                                       "find (the static extractor is behind the writer)"))
            n = len(words) - len(t.split(" ")) if t != "<id>" else len(words) - 1
            if "values" in f and not arity_ok(f["values"], n):
                out.append(("runtime", f"{name}: a real save's `{t}` line carries {n} values, the field declares "
                                       f"{f['values']}: `{line}`"))
            if "versions" in f and not (words[-1].isdigit() and int(words[-1]) in f["versions"]):
                out.append(("runtime", f"{name}: a real save's header reads version `{words[-1]}`, the field declares "
                                       f"{f['versions']} (a version change is a migration event, ADR-197)"))
            if "id_at" in f and ids is not None:
                i = words[f["id_at"]] if len(words) > f["id_at"] else ""
                if not i.isdigit() or int(i) not in ids:
                    out.append(("runtime", f"{name}: a real save's `{t}` line holds engine-row id {i}, which no host "
                                           "parameter of the build that saved it has (a reserved row, F3 reversed, or "
                                           f"no row at all): `{line}`"))
            if "names_module" in f and len(words) > max(f["names_module"]):
                slots[words[f["names_module"][0]]] = words[f["names_module"][1]]
            if "address" in f and f.get("family", "").startswith("module-keys:") and len(words) > max(f["address"]):
                mod, addr = slots.get(words[f["address"][0]]), words[f["address"][1]]
                classes = f["family"].split(":", 1)[1].split("|")
                if mod not in known:
                    out.append(("runtime", f"{name}: a real save's `{t}` line names slot {words[f['address'][0]]}, "
                                           f"whose module `{mod}` the slot table does not know: `{line}`"))
                elif w["manifests"].get(known[mod], (None,))[0] is None:
                    unchecked.add(mod)
                elif mkeys.get((mod, addr), (None,))[0] not in classes:
                    out.append(("runtime", f"{name}: a real save's `{t}` line holds `{addr}`, which module `{mod}`'s "
                                           f"manifest at its pin has under no class {t} saves ({'|'.join(classes)}): "
                                           f"`{line}`"))
    return list(dict.fromkeys(out)), seen, unchecked


_DUMP = re.compile(r"chunk-(\d+)-(\d+)-(.+)\.txt$")
# A must-fail plant build is named with `plant` as one of its hyphen-separated words (build.sh: preview-plant-*,
# preview-rtsan-plant-*): a word, not a substring, so a real build named, say, `transplanted` is read.
_PLANT_BUILD = re.compile(r"(?:^|-)plant(?:-|$)")


def dump_corpus(path):
    """(corpus, plant chunks excluded, origins whose ids are not mapped). Each chunk file is named by the process and
    the build that saved it (state_dump.h); that build's host parameter table is params-<pid>-<origin>.tsv beside it.
    A file the pattern does not name reads as origin `?`: read, never mapped."""
    corpus, plants, unmapped = [], 0, set()
    for p in sorted(pathlib.Path(path).glob("chunk-*.txt")):
        m = _DUMP.match(p.name)
        origin = m.group(3) if m else "?"
        if _PLANT_BUILD.search(origin):   # a must-fail build's save: built to be wrong, never evidence about the writer
            plants += 1
            continue
        ids = None
        table = p.with_name(f"params-{m.group(1)}-{origin}.tsv") if m else None
        if origin == "bridge_test":
            pass   # synthetic ids by design: its tokens are read, its ids are not
        elif table is not None and table.exists():
            ids = {int(ln.split("\t")[0]) for ln in table.read_text(encoding="utf-8").splitlines() if ln}
        else:
            unmapped.add(origin)
        corpus.append((p.name, p.read_text(encoding="utf-8", errors="replace"), ids))
    return corpus, plants, unmapped


# ---------------------------------------------------------------- the REPORT leg: the clean room's IF-4 writer

def cleanroom_report(w):
    tree = pathlib.Path(os.environ.get(CLEANROOM["env"]) or os.path.expanduser(CLEANROOM["default"]))
    if not tree.is_dir():
        return None, f"HOLE: no clone at ${CLEANROOM['env']} or its default; the IF-4 members were not compared, NOT a pass"
    r = git(tree, "show", f"{CLEANROOM['ref']}:{CLEANROOM['path']}")
    if r.returncode != 0:
        return None, f"HOLE: {CLEANROOM['path']} is not at {CLEANROOM['ref']} (re-point this check); NOT a pass"
    sha = git(tree, "log", "-1", "--format=%h %cs", CLEANROOM["ref"]).stdout.strip()
    written = set(re.findall(r'\\"(\w+)\\":', r.stdout))
    declared = {f["token"] for f in w["decl"]["fields"] if f["writer"] == "engine.if4"}
    must = {f["token"] for f in w["decl"]["fields"]
            if f["writer"] == "engine.if4" and f["status"] == "unbuilt" and f.get("cleanroom", True)}
    diffs = [f"written, not declared: `{t}`" for t in sorted(written - declared)] + \
            [f"declared, not written: `{t}`" for t in sorted(must - written)]
    return diffs, f"cleanroom-engine {CLEANROOM['ref']} {sha}"


# ---------------------------------------------------------------- one run

def check(w, corpus=None):
    """(findings, emitted) for the world `w`; `corpus` adds the runtime leg over it."""
    ok = resolvers(w)
    emitted, out = static_findings(w)
    out += attribute_findings(w, ok)
    out += family_findings(w)
    out += default_findings(w, ok)
    out += census_findings(w)
    out += clause_findings(w)
    if corpus is not None:
        out += runtime_findings(w, corpus, emitted)[0]
    return out, emitted


def plants(w, control):
    """Each planted fault must ADD a finding under its own tag to `control` (the real tree's findings, the control for
    every rule), so a red real tree can neither make a plant look fired nor a twin look broken. Each twin, built to
    read zero, must add nothing."""
    bad, n = [], 0
    control = set(control)
    ROW = "tools/engine-preview/bridge_core.cpp"
    FX = "tools/rack/chunk.cpp"
    PP = "tools/engine-preview/preview_plugin.cpp"
    GUI = "tools/engine-preview/preview_gui.mm"

    def added(world, corpus=None):
        got, _ = check(world, corpus)
        return [x for x in got if x not in control]

    def expect(name, tag, world, need=None, corpus=None):
        nonlocal n
        n += 1
        if world is None:
            return   # its anchor or declaration is gone: already reported as vacuous
        try:
            got = added(world, corpus)
        except Exception as e:   # a plant that breaks the reader tests nothing
            bad.append(f"{name}: the check raised {type(e).__name__}: {e}")
            return
        if not any(t == tag and (need is None or need in m) for t, m in got):
            bad.append(f"{name}: expected [{tag}]{' with ' + repr(need) if need else ''}, added "
                       f"{sorted({t for t, _ in got}) or 'nothing'}")

    def zero(name, world, corpus=None):
        nonlocal n
        n += 1
        if world is None:
            return
        got = added(world, corpus)
        if got:
            bad.append(f"{name} must add nothing to the real tree's reading, added: "
                       + "; ".join(f"[{t}] {m[:90]}" for t, m in got[:3]))

    def edit(path, old, new):
        """The file with `old` replaced by `new`, `old` found with whitespace ignored (a reformatting moves no plant)."""
        text = file_text(w, path)
        pat = r"\s*".join(re.escape(p) for p in re.findall(r"\w+|\S", old))
        m = re.search(pat, text) if text is not None else None
        if not m:
            bad.append(f"plant anchor {old!r} is gone from {path}, whitespace ignored (the plant would test nothing)")
            return None
        return with_file(w, path, text[:m.start()] + new + text[m.end():])

    def appended(path, extra):
        return with_file(w, path, (file_text(w, path) or "") + extra)

    def decl(name, fn):
        """A copy of the declaration with `fn` applied; None, reported as vacuous, when a field it names is gone."""
        try:
            return with_decl(w, fn)
        except LookupError as e:
            bad.append(f"{name}: the plant would test nothing: {e}")
            return None

    def field(d, writer, token):
        f = next((f for f in d["fields"] if f["writer"] == writer and f["token"] == token), None)
        if f is None:
            raise LookupError(f"the declaration has no field {writer}/{token}")
        return f

    WRITE = "  morph::write_lines(s.morph, text);"
    # structure [R5]
    expect("write_state appends a non-literal (`text += kExtra;`)", "structure",
           edit(ROW, WRITE, "  text += kExtra;\n" + WRITE), "kExtra")
    expect("write_state loses the statement a form names", "structure", edit(ROW, "    put_num(text, v);",
                                                                             "    text += num_of(v);"), "put_num")
    expect("write_state appends a non-literal through .append", "structure",
           edit(ROW, WRITE, "  text.append(extra);\n" + WRITE), "text.append(extra)")
    expect("write_state writes through .insert", "structure",
           edit(ROW, WRITE, "  text.insert(text.size(), \"tempo 120\\n\");\n" + WRITE), "does not read")
    expect("write_state writes through .push_back", "structure",
           edit(ROW, WRITE, "  text.push_back('t');\n" + WRITE), "does not read")
    expect("state_save adds a line after write_state returns", "structure",
           edit(PP, "const std::string text = preview::bridge::write_state(saved);",
                "const std::string text = preview::bridge::write_state(saved) + \"tempo 120\\n\";"), "tempo 120")
    # A form names one statement exactly: each of these hides a line behind a form's text as a substring (round 2).
    FXEND = '  text += "fx.end\\nprefs 1\\nprefs.end\\n";'
    expect("write_fx appends a second buffer, `text += line2` (the form is `text += line`)", "structure",
           edit(FX, FXEND, "  std::string line2 = tempo_line(fx);\n  text += line2;\n" + FXEND), "line2")
    expect("write_state continues a line with a computed line (the form is `text += '\\n'`)", "structure",
           edit(ROW, "    text += '\\n';", "    text += '\\n' + tempo_line(s);"), "tempo_line")
    expect("write_state's id statement carries a computed key", "structure",
           edit(ROW, "    text += std::to_string(id) + ' ';", "    text += std::to_string(id) + ' ' + extra_key(s) + ' ';"),
           "extra_key")
    expect("write_state's put_num statement also appends a constant", "structure",
           edit(ROW, "    put_num(text, v);", "    put_num(text, v), text += kTempoLine;"), "kTempoLine")
    expect("write_lines appends a computed line next to a form's own call", "structure",
           edit(MORPH_CORE, "void write_lines(const State& s, std::string& text) {",
                "void write_lines(const State& s, std::string& text) {\n  text += kTilt + num(s.x);"), "kTilt")
    expect("write_state writes a second id loop over another table, in the forms' own statements", "structure",
           edit(ROW, WRITE, "  for (const auto& [id, v] : kExtra) {\n    text += std::to_string(id) + ' ';\n"
                            "    put_num(text, v);\n    text += '\\n';\n  }\n" + WRITE), "matches 2 statements")
    expect("write_state writes through a reference to its sink", "structure",
           edit(ROW, WRITE, '  std::string& out = text;\n  out += "tempo 1\\n";\n' + WRITE), "reference or a pointer")
    expect("write_state writes through a macro naming its sink", "structure",
           edit(ROW, "std::string write_state(const SavedState& s) {",
                '#define PUT(k, v) text += k " " v "\\n"\nstd::string write_state(const SavedState& s) {'), "PUT")
    # undeclared [R1]: a new field in every shape the reader reads, in a first and in a later literal
    expect("write_state writes a `tempo` line", "undeclared",
           edit(ROW, WRITE, "  text += \"tempo \" + std::to_string(s.preset) + '\\n';\n" + WRITE), "`tempo`")
    expect("write_state appends `tempo` with .append", "undeclared",
           edit(ROW, WRITE, "  text.append(\"tempo 120\\n\");\n" + WRITE), "`tempo`")
    expect("write_state's preset line carries a second line in a later literal", "undeclared",
           edit(ROW, 'text += "preset " + std::to_string(s.preset) + "\\n";',
                'text += "preset " + std::to_string(s.preset) + "\\ntempo 120\\n";'), "`tempo`")
    expect("write_lines writes `morph spin`", "undeclared",
           edit(MORPH_CORE, "void write_lines(const State& s, std::string& text) {",
                "void write_lines(const State& s, std::string& text) {\n  text += \"morph spin 1\\n\";"), "`morph spin`")
    expect("write_lines appends `morph spin` with .append", "undeclared",
           edit(MORPH_CORE, "void write_lines(const State& s, std::string& text) {",
                "void write_lines(const State& s, std::string& text) {\n  text.append(\"morph spin 1\\n\");"),
           "`morph spin`")
    expect("write_fx writes `fx.wire`", "undeclared",
           edit(FX, '  text += "fx.end\\nprefs 1\\nprefs.end\\n";',
                '  text += "fx.wire 1 2\\n";\n  text += "fx.end\\nprefs 1\\nprefs.end\\n";'), "`fx.wire`")
    expect("write_fx writes `fx.wire` in an adjacent literal", "undeclared",
           edit(FX, '  text += "fx 1\\n";', '  text += "fx 1\\n" "fx.wire 1 2\\n";'), "`fx.wire`")
    expect("write_fx formats a `fx.wire` line", "undeclared",
           edit(FX, '  text += "fx.end\\nprefs 1\\nprefs.end\\n";',
                '  std::snprintf(line, sizeof line, "fx.wire %d %d\\n", 1, 2);\n  text += line;\n'
                '  text += "fx.end\\nprefs 1\\nprefs.end\\n";'), "`fx.wire`")
    expect("write_state's preset line starts a line with an octal newline escape", "undeclared",
           edit(ROW, 'text += "preset " + std::to_string(s.preset) + "\\n";',
                'text += "preset " + std::to_string(s.preset) + "\\012tempo 120\\n";'), "`tempo`")
    # A value added to an existing line is a field too: each line a statement writes whole carries its `values`.
    expect("write_state's preset line gains a second value", "undeclared",
           edit(ROW, 'text += "preset " + std::to_string(s.preset) + "\\n";',
                'text += "preset " + std::to_string(s.preset) + \' \' + std::to_string(s.tempo) + "\\n";'), "2 values")
    expect("write_fx's fx.slot format gains a value", "undeclared",
           edit(FX, '"fx.slot %d %s %s %s\\n"', '"fx.slot %d %s %s %s %d\\n"'), "5 values")
    expect("the header constant respelled to a version the field does not declare", "undeclared",
           edit(ROW, 'kStateMagic7 = "horde-engine-preview 7"', 'kStateMagic7 = "horde-engine-preview 8"'), "versions")
    pt = copy.deepcopy(w["manifests"]["passthrough"][0]) if w["manifests"].get("passthrough", (None,))[0] else None
    if pt:
        pt["params"].append(dict(pt["params"][0], address="pass.global", **{"class": "global"}))
        c = dict(w)
        c["manifests"] = dict(w["manifests"], passthrough=(pt, "plant"))
        expect("a manifest key of class `global`", "undeclared", c, "pass.global")
    else:
        bad.append("the passthrough manifest is missing (the manifest plant would test nothing)")
    expect("a field declared never saved that write_fx emits (`prefs`)", "undeclared",
           decl("prefs never saved", lambda d: field(d, "rack.fx", "prefs").update(status="never-saved")), "never saved")
    zero("the same `fx` line written with .append (a declared token in a new shape)",
         edit(FX, '  text += "fx 1\\n";', '  text.append("fx 1\\n");'))
    # unwritten [R2], and its must-read-zero twin
    tilt = {"writer": "preview.morph", "token": "morph tilt", "owner": "morph", "scope": "patch",
            "load": {"host": "apply-clamped", "patch": "n/a", "absent": "default"}, "migration": "absolute",
            "status": "built", "rests_on": ["RC-11.1"], "evidence": [f"{MORPH_CORE}::write_lines"]}
    expect("a built `morph tilt` no writer emits", "unwritten", with_decl(w, lambda d: d["fields"].append(dict(tilt))),
           "morph tilt")
    zero("the same `morph tilt` declared unbuilt", with_decl(w, lambda d: d["fields"].append(dict(tilt, status="unbuilt"))))
    # attributes [R3]
    for name, fn, need in (
            ("an owner left blank", lambda d: field(d, "preview.chunk", "preset").update(owner=""), "owner"),
            ("scope `global`", lambda d: field(d, "preview.chunk", "preset").update(scope="global"), "scope"),
            ("load.host `whatever`", lambda d: field(d, "preview.chunk", "preset")["load"].update(host="whatever"),
             "load.host"),
            ("a migration missing", lambda d: field(d, "preview.chunk", "preset").pop("migration"), "migration"),
            ("rests_on ADR-9999", lambda d: field(d, "preview.chunk", "preset")["rests_on"].append("ADR-9999"),
             "ADR-9999"),
            ("an evidence text gone", lambda d: field(d, "preview.chunk", "preset")["evidence"].append(
                f"{ROW}::no such text in this file"), "evidence"),
            ("status `maybe`", lambda d: field(d, "preview.chunk", "preset").update(status="maybe"), "status")):
        expect(name, "attributes", decl(name, fn), need)
    # family [R7]
    expect("fx.device declared per corner", "family",
           decl("fx.device per corner", lambda d: field(d, "rack.fx", "fx.device").update(scope="patch-per-corner")),
           "fx.device")
    spec = file_text(w, SPEC)
    expect("a section-5 class cell spec5-rows does not map", "family",
           with_file(w, SPEC, edit_cell(spec, "voice.gravity", "class", "M, global")), "voice.gravity")
    expect("a Device row with no override", "family",
           with_file(w, SPEC, edit_cell(spec, "voice.gravity", "class", "D")), "voice.gravity")
    expect("kRows gains a key D.2 does not have", "family",
           edit(MORPH_CORE, '    row("morph.glide", 0, 5, 0.008, Law::Pow),',
                '    row("morph.glide", 0, 5, 0.008, Law::Pow),\n    row("morph.spin", 0, 1, 0, Law::Lin),'), "morph.spin")
    # defaults [R4]
    x = edit(MORPH_CORE, 'row("morph.temperature", 0.02, 4, 1, Law::Log)', 'row("morph.temperature", 0.02, 4, 2, Law::Log)')
    expect("kRows temperature 1 -> 2", "defaults", x, "d2:morph.temperature")
    if x:
        def approved(adr, migration="ADR-9998"):
            return with_lock(x, lambda l: l.setdefault("approvals", []).append(
                {"field": "d2:morph.temperature", "to": 2.0, "adr": adr, "migration": migration}))
        expect("the same with an approval naming ADR-9999", "defaults", approved("ADR-9999"), "ADR-9999")
        expect("the same approved under ADR-429, which does not name morph.temperature", "defaults",
               approved("ADR-429"), "does not name")
        dec = file_text(w, "DECISIONS.md")
        named = dec + "\n## ADR-9998 — plant: morph.temperature's default 1 -> 2, its migration\n"
        zero("the same approved under an ADR that names morph.temperature, with a migration",
             with_file(approved("ADR-9998"), "DECISIONS.md", named))
        expect("the same approved with `pre-release` for its migration (ADR-418 r5)", "defaults",
               with_file(approved("ADR-9998", "pre-release"), "DECISIONS.md", named), "pre-release")
    expect("a section-5 default changed", "defaults",
           with_file(w, SPEC, edit_cell(spec, "voice.gravity", "default", "0.5")), "spec5:voice.gravity")
    if pt:
        pg = copy.deepcopy(w["manifests"]["passthrough"][0])
        pg["params"][0]["default"] = 1
        c = dict(w)
        c["manifests"] = dict(w["manifests"], passthrough=(pg, "plant"))
        expect("a manifest default pass.gain 0 -> 1", "defaults", c, "pass.gain")
    bank = "tools/engine-preview/demo_bank.json"
    expect("a diff-base bank file changed", "defaults", appended(bank, " "), bank)
    # Append-only, against the lock itself standing in for origin/main's (so it runs before the lock is on main too).
    k0 = next(iter(w["lock"]["defaults"]))
    c = with_lock(w, lambda l: l["defaults"].pop(k0, None))
    c["origin_lock"] = w["lock"]
    expect("the lock drops an entry origin/main has", "defaults", c, "append-only")
    # census [R6]: every surface shape, appended so no anchor can move
    expect("a second clap_plugin_state_t in preview_plugin.cpp", "census",
           appended(PP, "\nconst clap_plugin_state_t kState2 = {state_save, state_load};\n"), "kState2")
    expect("a second clap_plugin_state_t, brace-initialised", "census",
           appended(PP, "\nconst clap_plugin_state_t kState3{state_save, state_load};\n"), "kState3")
    expect("an std::ofstream to a patch file", "census",
           appended(PP, "\nvoid plant() { std::ofstream patch_file(\"patch.horde\"); }\n"), "patch_file")
    expect("an std::fstream opened for output", "census",
           appended(PP, "\nvoid plant() { std::fstream pf(\"patch.horde\", std::ios::out); }\n"), "pf(")
    expect("NSUserDefaults in the window's source", "census",
           appended(GUI, "\nstatic void plant() { [[NSUserDefaults standardUserDefaults] setObject:@\"x\" "
                         "forKey:@\"horde.patch\"]; }\n"), "NSUserDefaults")
    for name, path, extra, need in (
            ("the state extension's struct without _t", PP,
             "\nstatic const clap_plugin_state kState4 = {state_save, state_load};\n", "kState4"),
            ("the state extension's table through auto", PP,
             "\nstatic const auto kState5 = clap_plugin_state_t{state_save, state_load};\n", "kState5"),
            ("CLAP's state-context extension, a second host save path", PP,
             "\nstatic const clap_plugin_state_context_t kCtx = {ctx_save, ctx_load};\n", "kCtx"),
            ("an ofstream through a using-declaration", PP,
             "\nusing std::ofstream;\nvoid plant() { ofstream pf2(\"patch.horde\"); }\n", "pf2"),
            ("an fopen whose mode is a variable", PP,
             "\nvoid plant() { const char* mode = \"w\"; FILE* pf3 = fopen(\"patch.horde\", mode); }\n", "pf3"),
            ("NSFileManager createFileAtPath in the window's source", GUI,
             "\nstatic void plant() { [[NSFileManager defaultManager] createFileAtPath:@\"p\" contents:d "
             "attributes:nil]; }\n", "createFileAtPath")):
        expect(name, "census", appended(path, extra), need)
    # A new file in a subdirectory, or a header the first globs never named, is in the census: one matcher for both.
    for path in ("tools/rack/sub/plant_save.cpp", "tools/rack/plant.hpp", "tools/engine-preview/sub/plant.c"):
        expect(f"a new {path} opening a file for writing", "census",
               with_file(w, path, "void plant() { FILE* pf4 = fopen(\"patch.horde\", \"wb\"); }\n"), path)
    # clause-reading [R9]
    expect("one word of MO-31 changed", "clause-reading",
           edit(SPEC, "| MO-31 | **The patch's `fx` member**", "| MO-31 | **The patch's `fx` record**"), "MO-31")
    # runtime [R8], and a well-formed save that must read zero
    # 4864 is osc 1's Stream row: reserved (the engine's manifest.h, osc(0, kOscStream)), so no host parameter has it.
    good = ("horde-engine-preview 7\npreset 0\n3 0.5\nmorph setting morph.glide 0.1\nmorph corner 2 3 0.0625\n"
            "morph lock 3 0 0 0\nfx 1\nfx.slot 1 passthrough 1 -\nfx.on 1 0 1\nfx.key 1 0 pass.gain 0 0\n"
            "fx.device 1 io.inGain 0 0\nfx.end\nprefs 1\nprefs.end\n")
    for name, old, new, need in (
            ("a preview save holding `tempo 120`", "preset 0\n", "preset 0\ntempo 120\n", "`tempo`"),
            ("a preview save holding an id no host parameter has", "3 0.5\n", "3 0.5\n999999 0.5\n", "id 999999"),
            ("a reserved id on a morph corner line", "morph corner 2 3 0.0625\n", "morph corner 2 4864 0.5\n", "id 4864"),
            ("a reserved id on a morph lock line", "morph lock 3 0 0 0\n", "morph lock 4864 0 0 0\n", "id 4864"),
            ("a preset line carrying a second value", "preset 0\n", "preset 0 120\n", "2 values"),
            ("a header at a version the field does not declare", "preview 7\n", "preview 9\n", "version `9`"),
            ("an fx.device address no manifest has", "io.inGain", "nosuch.key", "nosuch.key"),
            ("an fx.key address of the device class", "fx.key 1 0 pass.gain", "fx.key 1 0 io.inGain", "io.inGain"),
            ("an fx slot naming a module the slot table does not know", "1 passthrough", "1 nosuch", "nosuch")):
        expect(name, "runtime", w, need, corpus=[("plant.txt", good.replace(old, new), {3})])
    expect("a real save holding a field declared unbuilt", "runtime",
           decl("prefs unbuilt", lambda d: field(d, "rack.fx", "prefs").update(status="unbuilt")), "declared `unbuilt`",
           corpus=[("plant.txt", good, {3})])
    expect("a real save holding a built field the static reading no longer finds", "runtime",
           edit(ROW, 'text += "preset " + std::to_string(s.preset) + "\\n";', ""), "static reading",
           corpus=[("plant.txt", good, {3})])
    zero("a well-formed save holding only declared tokens, known ids and manifest keys", w,
         corpus=[("zero.txt", good, {3})])
    return bad, n


# ---------------------------------------------------------------- the lock's writers

def append(w):
    tree, holes = tree_defaults(w)
    lock = w["lock"]
    lock.setdefault("defaults", {})
    new = {k: v for k, v in tree.items() if k not in lock["defaults"]}
    lock["defaults"].update(new)
    LOCK.write_text(json.dumps(lock, indent=1, sort_keys=False) + "\n", encoding="utf-8")
    print(f"state_contract_check: --append recorded {len(new)} defaults; {len(holes)} module trees absent "
          "(their keys are not recorded: run where the trees are)")


def approve(w, field, adr, migration):
    if migration == "pre-release":
        sys.exit("state_contract_check: `pre-release` is no migration (ADR-418 r5; question R4): name the migration")
    tree, _ = tree_defaults(w)
    if field not in tree:
        sys.exit(f"state_contract_check: no tree default `{field}`")
    if not adr_names(w, adr, field):
        sys.exit(f"state_contract_check: {adr}'s text does not name `{field}`'s member: an approval needs the ADR "
                 "that rules this change")
    w["lock"].setdefault("approvals", []).append({"field": field, "from": w["lock"]["defaults"].get(field),
                                                  "to": tree[field], "adr": adr, "migration": migration})
    LOCK.write_text(json.dumps(w["lock"], indent=1) + "\n", encoding="utf-8")
    print(f"state_contract_check: approved `{field}` -> {tree[field]!r} under {adr}, migration {migration}")


# ---------------------------------------------------------------- the run

def main(argv):
    w = load_world()
    if argv[:1] == ["--pin-clauses"]:
        print(json.dumps(clause_pins(w), indent=1))
        return 0
    if argv[:1] == ["--append"]:
        append(w)
        return 0
    if argv[:1] == ["--approve-default"] and len(argv) == 4:
        approve(w, *argv[1:])
        return 0
    runtime_dir = argv[1] if argv[:1] == ["--runtime"] and len(argv) == 2 else None
    if argv and runtime_dir is None:
        print(__doc__.split("Usage:")[1], file=sys.stderr)
        return 2

    found, emitted = check(w)
    corpus, n_plant_chunks, unmapped = dump_corpus(runtime_dir) if runtime_dir else ([], 0, set())
    preview_seen, unchecked = None, set()
    if corpus:
        f2, preview_seen, unchecked = runtime_findings(w, corpus, emitted)
        found += f2
    bad, n_plants = plants(w, found)
    d = w["decl"]
    P = "state_contract_check:"

    for q in d["questions"]:
        print(f"{P} NOTE [{q['id']}] {q['text']}")
    for f in d["fields"]:
        if f.get("open"):
            print(f"{P} NOTE [open] {f['writer']}/{f['token']}: {f['open']}")
    for nline in d["notes"]:
        print(f"{P} NOTE {nline}")
    built = [f for f in d["fields"] if f["status"] == "built"]
    tested = [f for f in built if any(re.search(r"(_test|smoke|_check)\.(cpp|py)::", e) for e in f.get("evidence", []))]
    print(f"{P} NOTE load behaviour is not gated: the `load` attribute is read against the vocabulary only; "
          f"{len(tested)} of {len(built)} built fields name a test in their evidence, the rest point at code (the round "
          "trips bridge_test, smoke and rack_test exercise the preview's load paths, not field by field)")
    # Known gaps, not questions: IF-14 (a) and ADR-418 r5 already rule saves absolute, so these print as HOLEs (ADR-197:
    # a visible gap), not as NOTEs awaiting a ruling.
    diffs = [f for f in d["fields"] if f["migration"].startswith("diff:")]
    print(f"{P} HOLE F2: {len(diffs)} saved fields are written as differences from a base "
          f"({', '.join(sorted({f['migration'] for f in diffs}))}); IF-14 (a) and ADR-418 r5 rule absolute values "
          "(stage B, B719): until then a base change moves every preview save, and the defaults lock holds the bases")
    unlocked = [k for k, b in d["vocabulary"]["diff_base"].items() if not b.get("lock")]
    print(f"{P} HOLE diff bases fixed by code constants, held by no lock: {', '.join(unlocked)}")
    keys = [k for _, k in page_keys(w)]
    looks = [k for k in keys if re.search(r"patch|preset|state", k, re.I)]
    print(f"{P} NOTE page localStorage: {len(keys)} setItem sites ({', '.join(keys)}), machine storage, never in a save "
          f"(GN-44, ADR-147; the GUI session's file, ADR-336): printed, not gated until Q4 is ruled; "
          f"{len(looks)} whose name holds patch, preset or state" + (f" ({', '.join(looks)})" if looks else ""))

    by = {}
    for f in d["fields"]:
        if f["status"] in ("unbuilt", "known-hole"):
            by.setdefault((f["status"], f["writer"]), []).append(f["token"])
    for (st, wid), toks in sorted(by.items()):
        print(f"{P} HOLE {st} ({wid}): {len(toks)} fields: {', '.join(toks)}")
    if w.get("origin_lock") is None:
        print(f"{P} NOTE the defaults lock is not on origin/main yet: append-only is checked against it from the next "
              "PR on (its plant runs every run)")
    _, mholes = tree_defaults(w)
    for h in mholes:
        print(f"{P} HOLE module keys: {h}; NOT a pass for them")
    runtime_ran = False
    if runtime_dir is None:
        print(f"{P} HOLE runtime: not run in fast (./verify full reads the preview's real saves); NOT a pass")
    elif not corpus:
        print(f"{P} HOLE runtime: {runtime_dir} holds no chunk of a non-plant build (did rack_check's part C run?); "
              "NOT a pass")
        print(f"KIT-GATE skipped: state_contract_check runtime: no real save to read ({n_plant_chunks} plant-build "
              "chunks excluded)")
    else:
        runtime_ran = True
        dec = {f["token"]: f for x in reach(w, "preview.chunk") for f in d["fields"] if f["writer"] == x}
        never = sorted(t for t, f in dec.items() if f["status"] == "built" and t not in preview_seen)
        print(f"{P} runtime (preview): {len(corpus)} real chunks read, {n_plant_chunks} plant-build chunks excluded"
              + (f"; HOLE: {len(never)} built fields no save exercised: {', '.join(never)}" if never else ""))
        for origin in sorted(unmapped):
            print(f"{P} HOLE runtime ids: no host parameter table for `{origin}`: its engine-row ids were not mapped")
        for mod in sorted(unchecked):
            print(f"{P} HOLE runtime fx keys: module `{mod}`'s manifest is not at its pin here: its saved addresses were "
                  "not checked")
        if unmapped or unchecked:
            # A rule that went silent is not a pass: the receipt says skipped (TEST-STANDARD's "Did not run").
            runtime_ran = False
            print(f"KIT-GATE skipped: state_contract_check runtime: {len(unmapped)} builds' ids and {len(unchecked)} "
                  "modules' keys not mapped")
    diffs_cr, label = cleanroom_report(w)
    if diffs_cr is None:
        print(f"{P} cleanroom {label}")
    else:
        for m in diffs_cr:
            print(f"{P} REPORT [cleanroom] {m}")
        print(f"{P} {label}: REPORT cleanroom {len(diffs_cr)} differences between its IF-4 writer and the members "
              "declared here (bad: any; never in the exit code, ADR-247)")
    sys.stdout.flush()

    for tag, msg in found:
        print(f"{P} [{tag}] {msg}", file=sys.stderr)
    if bad:
        print(f"{P} RED, a must-fail plant or a must-read-zero twin misbehaved:\n  " + "\n  ".join(bad), file=sys.stderr)
    if found or bad:
        tags = sorted({t for t, _ in found})
        print(f"{P} RED, {len(found)} findings [{', '.join(tags)}]; {n_plants - len(bad)} of {n_plants} plants and twins "
              "behaved", file=sys.stderr)
        return 1
    tree, _ = tree_defaults(w)
    summary = (f"{len(d['writers'])} writers ({sum(1 for x in d['writers'] if x['status'] == 'built')} built), "
               f"{len(d['fields'])} declared fields ({len(built)} built), {sum(len(t) for t in emitted.values())} "
               f"emitted tokens attributed and declared, {len(tree)} defaults held by the lock, {len(d['clauses'])} "
               f"clauses pinned; {n_plants} plants fired and twins read zero under their own tags ({len(TAGS)} rules)")
    if runtime_ran:
        print(f"{P} GREEN, {summary}; runtime: {len(corpus)} real saves read with zero findings")
    elif runtime_dir is None:
        print(f"{P} GREEN (static rules), {summary}; runtime: HOLE in fast, ./verify full reads the real saves")
    elif corpus:
        print(f"{P} PARTIAL, static rules green: {summary}; runtime: {len(corpus)} real saves read with zero findings, "
              "but a rule above went unmapped (HOLE lines), NOT a pass")
    else:
        print(f"{P} PARTIAL, static rules green: {summary}; runtime NOT RUN (no real save), NOT a pass")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
