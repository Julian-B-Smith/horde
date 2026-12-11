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
source (comments stripped, string and char literals respected), and its body is split into statements at depth-0 `;`,
`{` and `}`. A statement WRITES a sink when it appends to it (`+=`, `.append(`), assigns it, returns a concatenation of
it, formats into it (snprintf), or passes it to a function. Any other member call on a sink (`.insert(`, `.push_back(`,
`.assign(`, `.replace(`, ...), an indexed write or a `<<` is a shape this check does not read: red unless a form names
it. What a write appends is RENDERED: every string and char literal's text in order (adjacent literals joined), every
other expression a gap; snprintf renders its format with each conversion a gap. Each line the rendered text starts
gives a token, its leading words (`words`), cut at a space, `=` or a gap. A line whose key-bearing text starts with a
gap or a conversion (a computed key) is red unless a token form names the statement's own line. So a field added in
any of those shapes, in any literal of a statement, is read; the plants below write fields in each shape, so they do
not share the reader's assumption (LIBRARY: detector-shares-assumption). A declared form (`has` substring) attributes a
statement to a token, a continuation of the previous line, or a delegate writer, and every form must still match a
statement, so a writer that changes shape is re-read here, never believed.

WHAT EACH TAG GATES (BLOCK; the rule's MODULARITY section-5 number in brackets):
  structure  [R5] a declared writer's function is found exactly once; every write in it is attributed; every declared
             form matches a statement; every delegate is a declared writer.
  undeclared [R1] every token a built writer emits is a declared field of that writer (or a delegate), built; a token
             declared never-saved, or unbuilt, that a writer emits is red; every module manifest key has a class the
             slot table routes to a saved line (morph and flip to fx.key, device to fx.device).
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
             text names the changed member, and a migration (`pre-release` accepted while the lock's first_release is
             null: the R4 reading, printed); a tree default the lock lacks is red until --append records it; the lock
             is append-only against origin/main.
  census     [R6] every persistence surface in the preview's and the rack's sources (a clap_plugin_state_t table however
             initialised, std::ofstream or std::fstream, an fopen or open for writing, a stream->write, NSUserDefaults,
             writeToFile: or writeToURL:, CFPreferencesSet) is a declared census entry of a writer or a non-state
             writer, and every declared entry still matches one; a page localStorage key that looks like patch state is
             red (Q4).
  clause-reading [R9] the sha256 of each clause the declaration rests on equals the pinned one, so a spec edit makes the
             lead re-read the declaration (param_contract_check's pa4-reading pattern). --pin-clauses prints new pins.
  runtime    [R8] real saves, tokenised: their tokens are declared, built, and among the static extraction's, and each
             engine-row id is a host parameter of the build that saved it (a reserved row is none: F3 reversed). Only
             with --runtime <dir> (./verify full): every chunk the preview's bridge_test and smoke wrote there
             (HORDE_STATE_DUMP_DIR, tools/engine-preview/state_dump.h), each named by the build that saved it, with
             that build's host parameter table. A must-fail plant build's saves are excluded and counted; bridge_test's
             ids are synthetic, so only its tokens are read. No chunk: the run prints `KIT-GATE skipped:` and PARTIAL,
             never GREEN. A built field no save exercised prints a HOLE line, never red.
  cleanroom  REPORT, never in the exit code (ADR-247: horde reads, never writes): the clean-room engine's IF-4 writer
             (engine2/core/state/document.cpp at origin/main, in $HORDE_ENGINE2_REPO, the repo rack_check and
             build.sh read) against the IF-4 members declared here. An absent clone is a HOLE.

NOT GATED, printed every run: the open questions (Q1 scope vocabulary, Q2 engine Device rows, Q4 page storage, the R4
reading) and every field's `open` as NOTE lines; load behaviour as code behaviour; RC-11.1 completeness (known-hole fields
print as HOLE); the diff bases fixed by code constants.

MUST-FAIL PLANTS AND MUST-READ-ZERO CONTROLS, every run, on in-memory copies (they test this file, which is horde's):
one or more plants per rule, each of which must add a finding under its own tag and with its own reason to what the real
tree reads; the real tree is every rule's control, and twins built to read zero (a declared token in a new statement
shape, an unbuilt `unwritten` field, an approval whose ADR names its member, a well-formed save) must add nothing to it.
A plant whose anchor text is gone (compared with whitespace ignored) is red and named as vacuous, as in
param_contract_check (whether it should print a HOLE instead is the lead's ruling, TEST-STANDARD's "Did not run").

Usage:
  python3 tools/state_contract_check.py                       gate; exit 0 green, 1 red
  python3 tools/state_contract_check.py --runtime <dir>       also tokenise every chunk file in <dir>
  python3 tools/state_contract_check.py --append              record tree defaults the lock lacks (never changes one)
  python3 tools/state_contract_check.py --approve-default <field> <ADR-n> <migration|pre-release>
  python3 tools/state_contract_check.py --pin-clauses         print the clause pins to paste into state_fields.json
"""
import copy
import fnmatch
import functools
import glob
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


def statements(body):
    """Depth-0 pieces of `body` split at `;`, `{` and `}` (a for-header's `;` and a lambda's braces stay inside parens)."""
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


def read_lines(text, words):
    """(tokens, unread): each line of the rendered `text` gives its key; `unread` holds the index of each line that has
    key-bearing text but starts with no key (0 is the line the statement continues or starts)."""
    toks, unread = [], []
    for i, seg in enumerate(text.split("\\n")):
        if not seg:
            continue
        key = line_key(seg, words)
        if key is not None:
            toks.append(key)
        elif not value_only(seg.replace(GAP, "")):
            unread.append(i)
    return toks, unread


def extract(src, w):
    """(tokens, findings) for one built `lines` writer: {token: count}, [(tag, msg)]."""
    find, tokens = [], {}
    body, why = function_body(src, w["function"])
    if body is None:
        return tokens, [("structure", f"writer {w['id']}: {why}")]
    forms = w.get("forms", [])
    used = [0] * len(forms)
    for st in statements(body):
        e = emission(st, w["sinks"])
        if e is None:
            continue
        shape, text = e
        matched = [i for i, f in enumerate(forms) if norm(f["has"]) in st]
        for i in matched:
            used[i] += 1
        token_forms = [forms[i]["token"] for i in matched if "token" in forms[i]]
        if shape == "opaque":
            if not matched:
                find.append(("structure", f"writer {w['id']}: writes a sink in a shape this check does not read "
                                          f"(`.insert(`, `.push_back(`, an indexed write, `<<`, ...): `{st[:110]}`; "
                                          "write it with += or .append, or declare a form"))
            continue
        toks, unread = read_lines(text, w.get("words", 1))
        if token_forms:
            unread = [i for i in unread if i != 0]   # a token form names the key of the statement's own line
        if unread:
            find.append(("structure", f"writer {w['id']}: unattributed emission (a line whose key is computed or "
                                      f"formatted, and no form names it): `{st[:110]}`"))
            continue
        got = toks + token_forms
        if not (got or matched or (shape == "append" and GAP not in text)):
            find.append(("structure", f"writer {w['id']}: unattributed emission `{st[:110]}` (no key-bearing "
                                      "literal and no declared form: declare it, or it saves a field nobody names)"))
            continue
        for t in got:
            tokens[t] = tokens.get(t, 0) + 1
    for i, f in enumerate(forms):
        if not used[i]:
            find.append(("structure", f"writer {w['id']}: its form `{f['has']}` matches no statement (the writer "
                                      "changed shape: re-read it and the declaration)"))
    return tokens, find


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
        if not m["tree"]:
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
        toks, find = extract(src, x)
        out += find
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
    released = lock.get("first_release") is not None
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
        if a["migration"] == "pre-release" and released:
            out.append(("defaults", f"approval for `{a['field']}`: `pre-release` after the first release "
                                    f"({lock['first_release']}) is no migration"))
            continue
        if a["migration"] != "pre-release" and not (ok(a["migration"]) or (ROOT / a["migration"]).exists()):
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


_SURFACE = re.compile(r"clap_plugin_state_t\s+\w+\s*[={]|std::(?:ofstream|fstream)\b|"
                      r"\bfopen\s*\([^;]*\"(?:[wa][b+]*|rb?\+b?)\"|\bopen\s*\([^;]*\bO_(?:WRONLY|RDWR|CREAT)\b|"
                      r"stream->write\s*\(|\bNSUserDefaults\b|\bwriteTo(?:File|URL)\s*:|\bCFPreferencesSet")


@functools.lru_cache(maxsize=64)
def surfaces(text):
    """The normalised code lines of `text` (comments stripped) that hold a persistence surface."""
    code = lexed(text)[0]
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


def census_findings(w):
    d, out = w["decl"], []
    c = d["census"]
    files = set()
    for pat in c["include"]:
        files |= {os.path.relpath(p, ROOT) for p in glob.glob(str(ROOT / pat), recursive=True)}
    files |= {p for p in w["files"] if any(fnmatch.fnmatch(p, pat) for pat in c["include"])}   # a plant's file
    files -= set(c["exclude"])   # a dict: path -> why it is no shell (a test, render or probe executable)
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
    for path, name in page_keys(w):
        if re.search(r"patch|preset|state", name, re.I):
            out.append(("census", f"{path}: localStorage key `{name}` looks like patch state; no save of the "
                                  "machine's page storage may hold it (Q4, GN-44, ADR-147)"))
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
    """[(token, engine-row id or None)] of one preview chunk, in the declaration's names."""
    lines = text.split("\n")
    toks = [(lines[0].rsplit(" ", 1)[0], None)]
    for ln in lines[1:]:
        if not ln:
            continue
        m = re.match(r"(\d+) ", ln)
        if m:
            toks.append(("<id>", int(m.group(1))))
        elif ln.startswith("morph "):
            toks.append((" ".join(ln.split(" ")[:2]), None))
        else:
            toks.append((ln.split(" ")[0], None))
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
    """(findings, observed tokens) for corpus [(name, text, host ids or None)]: every token declared, built and static;
    every engine-row id a host parameter of the build that saved it, where that build's table is known."""
    out, seen = [], set()
    dec = {f["token"]: f for x in reach(w, wid) for f in w["decl"]["fields"] if f["writer"] == x}
    stat = set().union(*[set(static.get(x, {})) for x in reach(w, wid)])
    for name, text, ids in corpus:
        try:
            toks = tokenise(text)
        except (ValueError, IndexError) as e:
            out.append(("runtime", f"{name}: does not tokenise ({e})"))
            continue
        for t, i in toks:
            seen.add(t)
            f = dec.get(t)
            if f is None:
                out.append(("runtime", f"{name}: a real save holds `{t}`, which no field of {wid} declares"))
            elif f["status"] not in ("built", "reader-only"):
                out.append(("runtime", f"{name}: a real save holds `{t}`, declared `{f['status']}`"))
            elif f["status"] == "built" and t not in stat:
                out.append(("runtime", f"{name}: a real save holds `{t}`, which the static reading of {wid} does not "
                                       "find (the static extractor is behind the writer)"))
            if i is not None and ids is not None and i not in ids:
                out.append(("runtime", f"{name}: a real save holds engine-row id {i}, which no host parameter of the "
                                       "build that saved it has (a reserved row, F3 reversed, or no row at all)"))
    return list(dict.fromkeys(out)), seen


_DUMP = re.compile(r"chunk-(\d+)-(\d+)-(.+)\.txt$")


def dump_corpus(path):
    """(corpus, plant chunks excluded, origins whose ids are not mapped). Each chunk file is named by the process and
    the build that saved it (state_dump.h); that build's host parameter table is params-<pid>-<origin>.tsv beside it."""
    corpus, plants, unmapped = [], 0, set()
    for p in sorted(pathlib.Path(path).glob("chunk-*.txt")):
        m = _DUMP.match(p.name)
        origin = m.group(3) if m else "?"
        if "plant" in origin:   # a must-fail build's save: built to be wrong, never evidence about the writer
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
        def approved(adr):
            return with_lock(x, lambda l: l.setdefault("approvals", []).append(
                {"field": "d2:morph.temperature", "to": 2.0, "adr": adr, "migration": "pre-release"}))
        expect("the same with an approval naming ADR-9999", "defaults", approved("ADR-9999"), "ADR-9999")
        expect("the same approved under ADR-429, which does not name morph.temperature", "defaults",
               approved("ADR-429"), "does not name")
        dec = file_text(w, "DECISIONS.md")
        zero("the same approved under an ADR that names morph.temperature",
             with_file(approved("ADR-9998"), "DECISIONS.md",
                       dec + "\n## ADR-9998 — plant: morph.temperature's default 1 -> 2, pre-release\n"))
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
    page = PAGE_FILES[0]
    expect("a page localStorage key holding the patch", "census",
           appended(page, "\nlocalStorage.setItem('horde.patch', s);\n"), "horde.patch")
    # clause-reading [R9]
    expect("one word of MO-31 changed", "clause-reading",
           edit(SPEC, "| MO-31 | **The patch's `fx` member**", "| MO-31 | **The patch's `fx` record**"), "MO-31")
    # runtime [R8], and a well-formed save that must read zero
    good = "horde-engine-preview 7\npreset 0\n3 0.5\nmorph setting morph.glide 0.1\nfx 1\nfx.end\nprefs 1\nprefs.end\n"
    expect("a preview save holding `tempo 120`", "runtime", w, "`tempo`",
           corpus=[("plant.txt", good.replace("preset 0\n", "preset 0\ntempo 120\n"), {3})])
    expect("a preview save holding an id no host parameter has", "runtime", w, "id 999999",
           corpus=[("plant.txt", good.replace("3 0.5\n", "3 0.5\n999999 0.5\n"), {3})])
    zero("a well-formed save holding only declared tokens and known ids", w, corpus=[("zero.txt", good, {3})])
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
    preview_seen = None
    if corpus:
        f2, preview_seen = runtime_findings(w, corpus, emitted)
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
    diffs = [f for f in d["fields"] if f["migration"].startswith("diff:")]
    print(f"{P} NOTE {len(diffs)} saved fields are written as differences from a base "
          f"({', '.join(sorted({f['migration'] for f in diffs}))}); IF-14 (a) wants absolute values (stage B, B719): "
          "until then the defaults lock below holds every base")
    unlocked = [k for k, b in d["vocabulary"]["diff_base"].items() if not b.get("lock")]
    print(f"{P} NOTE diff bases fixed by code constants, not locked: {', '.join(unlocked)}")
    keys = [k for _, k in page_keys(w)]
    print(f"{P} NOTE page localStorage: {len(keys)} setItem sites ({', '.join(keys)}), machine storage, never in a save "
          "(GN-44, ADR-147; the GUI session's, ADR-336): printed, not gated, but a patch-state key is red (Q4)")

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
    else:
        print(f"{P} PARTIAL, static rules green: {summary}; runtime NOT RUN (no real save), NOT a pass")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
