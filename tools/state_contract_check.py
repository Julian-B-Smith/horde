#!/usr/bin/env python3
"""state_contract_check -- every field a save writes is declared: owner, scope, load behaviour, default-change migration.

WIRED: ./verify fast (static rules, the legacy corpus); ./verify full adds --runtime (the preview's real saves).

WHY. MODULARITY.md section 5 (ADR-429 M1, B745): "Every field a patch or the host state saves is declared with its owner;
its scope; its behaviour on load (ADR-418: hosts save the working sound itself); its migration when a default changes
(ADR-197: every default change carries a migration). A field no declaration names is a failure." Save, state and
migration is TEST-STANDARD section 2's severe class, so every rule here is BLOCK. Load behaviour as CODE behaviour is held
by the round trips that already exist (state_check, statefix_check, bridge_test, smoke, rack_test, the AU and VST3
restore-order checks); this check holds the DECLARATION and that it matches what the writers emit.

THE DECLARATION. tools/state_fields.json: a closed vocabulary, every writer of saved state (and the non-state writers the
census meets), and every field, keyed by (writer, token). A field's `family` names an expansion rule over a table that is
already mechanical (SPEC-ENGINE section 5 through gen_gui3_controls.read_spec; preview morph_core.cpp's kRows; the slot
table's module manifests; the legacy shell's kParams, kGlobalIds and kEngineBlocks), never a hand list of members.
THE DEFAULTS LOCK. tools/state_defaults.lock.json: every default and every diff base a saved field depends on, plus
append-only approvals (--approve-default). Modelled on tools/param_id_lock.json.

HOW THE WRITERS ARE READ (static, no build). Each built writer's function is found by its declared signature in its
source (comments stripped, string and char literals respected), and its body is split into statements at depth-0 `;`,
`{` and `}`. An EMISSION is a statement that appends to, initialises, or passes as an argument one of the writer's
declared sinks (or returns a concatenation of one). Each emission must be attributed: a token read from its first
key-bearing string literal (`lines`: the leading words before a space, `=` or newline, each line of a multi-line literal;
`json`: every `\\"member\\":` in its literals), or a declared form (`has` substring -> a family token, a continuation of
the previous line, or a delegate writer), or a pure append of value-only literals (`"]"`, `'\\n'`). Anything else is red
(structure). Every declared form must still match a statement, so a writer that changes shape is re-read here, never
believed.

WHAT EACH TAG GATES (BLOCK; the rule's MODULARITY section-5 number in brackets):
  structure  [R5] a declared writer's function is found exactly once; every emission in it is attributed; every declared
             form matches a statement; every delegate is a declared writer.
  undeclared [R1] every token a built writer emits (static) is a declared field of that writer (or a delegate), built;
             a token declared never-saved, or unbuilt, that a writer emits is red; every module manifest key has a class
             the slot table routes to a saved line (morph and flip to fx.key, device to fx.device).
  unwritten  [R2] every declared field of status built is emitted by its writer (static). An `unbuilt` field prints a
             HOLE and is not red.
  attributes [R3] each writer and field has every attribute from the closed vocabulary; every rests_on resolves (a
             `## ADR-n` or `## GUI-n` heading in DECISIONS.md, a `| Bn |` row in ROADMAP.md, a clause id in SPEC-ENGINE
             or the rack-slot contract); every evidence `path::text` names a file holding that text.
  family     [R7] each family's members agree with the column they derive from: section 5's class cell -> scope (M and S,
             and "D, saved with the patch", are patch; any other D row needs an override naming its scope and open
             question); kRows' keys are D.2's settings (morph.x and morph.y travel as `morph position`); module keys of
             class device are declared under fx.device, patch-once, and morph and flip keys under fx.key, per corner
             (RS-4.5); every override names a real member.
  defaults   [R4] every tree default and diff base equals the lock, or carries an approval naming an existing ADR and a
             migration (`pre-release` accepted while the lock's first_release is null: TEST-STANDARD section 4 item 6,
             ADR-426; ADR-186's pre-release period); a field whose migration is `frozen` admits no approval at all; a
             tree default the lock lacks is red until --append records it; the lock is append-only against origin/main.
  census     [R6] every persistence surface in the shell and store sources (a clap_plugin_state_t table, std::ofstream,
             an fopen for writing, a stream->write) is a declared census entry of a writer or a non-state writer, and
             every declared entry still matches one; a page localStorage key that looks like patch state is red (Q4).
  clause-reading [R9] the sha256 of each clause the declaration rests on equals the pinned one, so a spec edit makes the
             lead re-read the declaration (param_contract_check's pa4-reading pattern). --pin-clauses prints new pins.
  runtime    [R8] real saves, tokenised: their tokens are declared, built, and among the static extraction's. In fast:
             the legacy corpus (tests/state_fixtures/chunk-*.txt, the legacy shell's host chunks, and
             docs/presets/factory/**/*.json, its preset JSON). With --runtime <dir> (./verify full): every chunk the
             preview's bridge_test and smoke wrote there (HORDE_STATE_DUMP_DIR, tools/engine-preview/state_dump.h).
             A built field no save exercised prints a HOLE line, never red; an absent corpus prints a HOLE.
  cleanroom  REPORT, never in the exit code (ADR-247: horde reads, never writes): the clean-room engine's IF-4 writer
             (engine2/core/state/document.cpp at origin/main, $HORDE_CLEANROOM_ENGINE_DIR) against the IF-4 members
             declared here. An absent clone is a HOLE.

NOT GATED, printed every run: the four open questions (Q1 scope vocabulary, Q2 engine Device rows, Q3 the legacy shell,
Q4 page storage) as NOTE lines; load behaviour as code behaviour (held by the round trips each field's evidence names);
RC-11.1 completeness (known-hole fields print as HOLE); the opaque inner grammars; the diff bases fixed by code constants.

MUST-FAIL PLANTS AND MUST-READ-ZERO CONTROLS, every run, on in-memory copies (they test this file, which is horde's):
one or more plants per rule, each of which must come back red under its own tag with its own reason; the real tree is the
control for every rule and must read zero findings; an `unbuilt` twin of the `unwritten` plant must read zero.

Usage:
  python3 tools/state_contract_check.py                       gate; exit 0 green, 1 red
  python3 tools/state_contract_check.py --runtime <dir>       also tokenise every chunk file in <dir>
  python3 tools/state_contract_check.py --append              record tree defaults the lock lacks (never changes one)
  python3 tools/state_contract_check.py --approve-default <field> <ADR-n> <migration|pre-release>
  python3 tools/state_contract_check.py --pin-clauses         print the clause pins to paste into state_fields.json
"""
import copy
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
import gen_gui3_controls as g3                         # after the path insert: the one reader of section 5
from param_contract_check import read_rows, edit_cell   # section 5 with its raw class cells

DECL = ROOT / "tools/state_fields.json"
LOCK = ROOT / "tools/state_defaults.lock.json"
SPEC = "specs/SPEC-ENGINE.md"
CONTRACT = "docs/proposals/rack-slot-contract.md"
MODULES = "tools/rack/modules.json"
GOLDENS = "tools/engine-preview/fixtures/migration-goldens.json"
MORPH_CORE = "tools/engine-preview/morph_core.cpp"
LEGACY = "src/hypersaw_clap.cpp"
SWARMFX = "src/swarmfx_clap.cpp"
PAGE_FILES = ("docs/design/gui3.html", "docs/design-system/master/components/bundle.js")   # read only (ADR-336)
CLEANROOM = {"env": "HORDE_CLEANROOM_ENGINE_DIR", "default": "~/Documents/Claude/cleanroom-engine",
             "ref": "origin/main", "path": "engine2/core/state/document.cpp"}
TAGS = ("structure", "undeclared", "unwritten", "attributes", "family", "defaults", "census", "clause-reading", "runtime")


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
_CHR = re.compile(r"'(?:\\.|[^'\\])+'")


def literals(stmt):
    return [m.group(0)[1:-1] for m in _STR.finditer(stmt)]


def value_only(lit):
    """A literal that carries no key: only value formatting and JSON punctuation after formats and escapes go."""
    rest = re.sub(r"\\.", "", _SPEC_FMT.sub("", lit))
    return re.fullmatch(r"[\s,\[\]{}]*", rest) is not None


def is_emission(stmt, sinks):
    for x in sinks:
        if re.search(r"(?<![\w.>])%s\s*\+=" % x, stmt) or re.search(r"(?<![\w.>:])%s\s*=(?!=)" % x, stmt) \
                or re.search(r"[(,]\s*%s\s*[,)]" % x, stmt) or re.match(r"return\b.*\b%s\b\s*\+" % x, stmt):
            return True
    return False


def pure_literal_append(stmt, sinks):
    lit = r'(?:"(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])+\')'
    return any(re.fullmatch(r"%s \+= %s(?: \+ %s)*" % (x, lit, lit), stmt) for x in sinks)


def line_tokens(lit, words):
    """`lines` extractor: each line of the literal gives its leading `words` identifiers, cut at '=' or a space."""
    out = []
    for ln in lit.split("\\n"):
        if not ln:
            continue
        head = re.match(r"([A-Za-z_][\w.\-]*)((?: [A-Za-z_][\w.\-]*)*)", ln)
        if not head or "%" in ln.split("=")[0].split(" ")[0]:
            return None                                      # a formatted key: a form must attribute it
        ws = (head.group(1) + head.group(2)).split(" ")[:words]
        out.append(" ".join(ws).split("=")[0])
    return out


def json_tokens(lits):
    out = []
    for lit in lits:
        for name in re.findall(r'\\"([^"\\]*)\\":', lit):
            if "%" in name:
                return None
            out.append(name)
    return out


def extract(src, w):
    """(tokens, findings) for one built writer: {token: count}, [(tag, msg)]."""
    find = []
    tokens = {}
    if w["extractor"] == "literals":
        body, why = function_body(src, w["function"])
        if body is None:
            return tokens, [("structure", f"writer {w['id']}: {why}")]
        for lit in literals(body):
            tokens[lit] = tokens.get(lit, 0) + 1
        return tokens, find
    body, why = function_body(src, w["function"])
    if body is None:
        return tokens, [("structure", f"writer {w['id']}: {why}")]
    forms = w.get("forms", [])
    used = [0] * len(forms)
    for st in statements(body):
        if not is_emission(st, w["sinks"]):
            continue
        got, by_form, by_token_form = [], False, False
        for i, f in enumerate(forms):
            if norm(f["has"]) in st:
                used[i] += 1
                by_form = True
                if "token" in f:
                    got.append(f["token"])
                    by_token_form = True
        lits = literals(st)
        keyed = [l for l in lits if not value_only(l)]
        read = None
        if keyed:
            read = line_tokens(keyed[0], w.get("words", 1)) if w["extractor"] == "lines" else json_tokens(keyed)
            if read is None and not by_token_form:
                find.append(("structure", f"writer {w['id']}: unattributed emission (a formatted key no form "
                                          f"names): `{st[:110]}`"))
                continue
            got += read or []
        attributed = bool(got) or by_form or (pure_literal_append(st, w["sinks"]) and not keyed)
        if not attributed:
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
    corpus = []
    for p in sorted(glob.glob(str(ROOT / "tests/state_fixtures/chunk-*.txt"))):
        corpus.append(("legacy.chunk", os.path.relpath(p, ROOT), pathlib.Path(p).read_text(encoding="utf-8")))
    for p in sorted(glob.glob(str(ROOT / "docs/presets/factory/**/*.json"), recursive=True)):
        text = pathlib.Path(p).read_text(encoding="utf-8")
        kind = "legacy.corner-json" if '"cornerPreset"' in text else "legacy.json"   # a corner preset, cornerJson's
        corpus.append((kind, os.path.relpath(p, ROOT), text))
    w["legacy_corpus"] = corpus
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


def legacy_tables(w, path=LEGACY):
    """{'kparams': [(id, coreKey, default)], 'globals': set, 'nosc': n, 'blocks': [(prefix, [(id, coreKey, default)])]}"""
    return _legacy_tables(file_text(w, path))


@functools.lru_cache(maxsize=16)
def _legacy_tables(src):
    code = lexed(src)[0]
    row = re.compile(r'\{\s*(\d+)\s*,\s*"([^"]*)"\s*,\s*"[^"]*"\s*,\s*[-+0-9.eE]+\s*,\s*[-+0-9.eE]+\s*,\s*([-+0-9.eE]+)\s*,')

    def rows(name):
        m = re.search(r"%s\[\]\s*=\s*\{(.*?)\n\};" % re.escape(name), code, re.S)
        return [(int(i), k, float(d)) for i, k, d in row.findall(m.group(1))] if m else []
    g = re.search(r"constexpr clap_id kGlobalIds\[\]\s*=\s*\{(.*?)\};", code, re.S)
    nosc = re.search(r"\bkNumOsc\s*=\s*(\d+)", code)
    blocks = []
    b = re.search(r"constexpr EngineBlock kEngineBlocks\[\]\s*=\s*\{(.*?)\n\};", code, re.S)
    for defs, prefix in re.findall(r"\{\s*\w+\s*,\s*\w+\s*,\s*(\w+)\s*,\s*\w+\s*,\s*\"[^\"]*\"\s*,\s*\"([^\"]*)\"\s*\}",
                                   b.group(1) if b else ""):
        blocks.append((prefix, rows(f"static constexpr ParamDef {defs}")))
    return {"kparams": rows("static const ParamDef kParams"),
            "globals": {int(x) for x in re.findall(r"\b\d+\b", g.group(1))} if g else set(),
            "nosc": int(nosc.group(1)) if nosc else 0, "blocks": blocks}


def swarmfx_ids(w):
    code = lexed(file_text(w, SWARMFX))[0]
    m = re.search(r"static const ParamDef kParams\[\]\s*=\s*\{(.*?)\n\};", code, re.S)
    return [int(i) for i in re.findall(r"\{\s*(\d+)\s*,\s*\"", m.group(1))] if m else []


# ---------------------------------------------------------------- the rules

def resolvers(w):
    return _resolvers(file_text(w, "DECISIONS.md"), file_text(w, "ROADMAP.md"), file_text(w, SPEC),
                      file_text(w, CONTRACT) or "")


@functools.lru_cache(maxsize=16)
def _resolvers(dec, road, spec, contract):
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
        return re.search(pat, spec) is not None
    return ok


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
        if x["status"] != "built" or x["extractor"] in ("opaque", "census-only"):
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
    lt = legacy_tables(w)
    for fname, members in (("legacy-kparams", {k for _, k, _ in lt["kparams"]}),
                           ("legacy-twins", {k for i, k, _ in lt["kparams"] if i not in lt["globals"]}),
                           ("legacy-engine-blocks", {p + k for p, rs in lt["blocks"] for _, k, _ in rs})):
        f = fam.get(fname)
        if f is None:
            continue
        if not members:
            out.append(("family", f"family `{fname}` expands to nothing (the legacy table moved: re-read it here)"))
        for k in f.get("overrides", {}):
            if k not in members:
                out.append(("family", f"`{fname}` override `{k}` names no member"))
    return out


def tree_defaults(w):
    """({lock key: tree value}, holes, {lock key: frozen?})"""
    out, frozen, holes = {}, {}, []
    for r in spec_rows(w):
        out[f"spec5:{r['key']}"] = r["default_v"]
    kr = d2_rows(w) or []
    for k, v in kr:
        out[f"d2:{k}"] = v
    keys, holes = module_keys(w)
    for (mod, addr), (_, dv) in keys.items():
        out[f"module:{mod}:{addr}"] = dv
    lt = legacy_tables(w)
    for _, k, dv in lt["kparams"]:
        out[f"legacy:{k}"] = dv
        frozen[f"legacy:{k}"] = True
    for p, rs in lt["blocks"]:
        for _, k, dv in rs:
            out[f"legacy:{p}{k}"] = dv
            frozen[f"legacy:{p}{k}"] = True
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
    return out, holes, frozen


def default_findings(w, ok):
    out = []
    tree, _, frozen = tree_defaults(w)
    lock = w["lock"]
    locked = lock.get("defaults", {})
    released = lock.get("first_release") is not None
    approvals = {}
    for a in lock.get("approvals", []):
        good = ok(a.get("adr", "")) and a.get("adr", "").startswith("ADR-") and a.get("migration")
        if not good:
            out.append(("defaults", f"approval for `{a.get('field')}` names `{a.get('adr')}` and migration "
                                    f"`{a.get('migration')}`: an existing ADR and a migration are both required"))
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
        good = [a for a in approvals.get(k, []) if a.get("to") == v]
        if frozen.get(k):
            out.append(("defaults", f"`{k}` is frozen (ADR-186): {locked[k]!r} -> {v!r}; a frozen default admits no "
                                    "approval"))
        elif not good:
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


_SURFACE = re.compile(r"clap_plugin_state_t\s+\w+\s*=|std::ofstream\b|\bfopen\s*\([^;]*\"[wa]b?\+?\"|stream->write\s*\(")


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


def census_findings(w):
    d, out = w["decl"], []
    c = d["census"]
    files = set()
    for pat in c["include"]:
        files |= {os.path.relpath(p, ROOT) for p in glob.glob(str(ROOT / pat), recursive=True)}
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
    for path in PAGE_FILES:
        text = file_text(w, path) or ""
        for key in re.findall(r"localStorage\.setItem\(\s*([^,]+),", text):
            k = key.strip()
            const = re.search(r"\b%s\s*=\s*['\"]([^'\"]+)['\"]" % re.escape(k), text) if re.fullmatch(r"\w+", k) else None
            name = const.group(1) if const else k.strip("'\"")
            if re.search(r"patch|preset|state", name, re.I):
                out.append(("census", f"{path}: localStorage key `{name}` looks like patch state; no save of the "
                                      "machine's page storage may hold it (Q4, GN-44, ADR-147)"))
    return out


def page_note(w):
    keys = []
    for path in PAGE_FILES:
        text = file_text(w, path) or ""
        for key in re.findall(r"localStorage\.setItem\(\s*([^,]+),", text):
            k = key.strip()
            const = re.search(r"\b%s\s*=\s*['\"]([^'\"]+)['\"]" % re.escape(k), text) if re.fullmatch(r"\w+", k) else None
            keys.append(const.group(1) if const else k)
    return keys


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

def legacy_normaliser(w):
    lt = legacy_tables(w)
    core = {k for _, k, _ in lt["kparams"]}
    twins = {k for i, k, _ in lt["kparams"] if i not in lt["globals"]}
    blocks = {p + k for p, rs in lt["blocks"] for _, k, _ in rs}

    def tok(key):
        if key in ("ens",):
            return key
        if re.fullmatch(r"o\d+\.ens", key):
            return "o<k>.ens"
        if key in core:
            return "<coreKey>"
        m = re.fullmatch(r"o\d+\.(.+)", key)
        if m and m.group(1) in twins:
            return "o<k>.<coreKey>"
        if key in blocks:
            return "<prefix><coreKey>"
        return key
    return tok


def tokenise(w, kind, text):
    """The tokens one real save holds, in the declaration's names."""
    toks = []
    if kind == "legacy.chunk":
        tok = legacy_normaliser(w)
        lines = text.split("\n")
        toks.append(lines[0].split(" ")[0])
        for ln in lines[1:]:
            if ln:
                toks.append(tok(ln.split("=", 1)[0]))
    elif kind in ("legacy.json", "legacy.corner-json"):
        tok = legacy_normaliser(w)
        doc = json.loads(text)
        for k, v in doc.items():
            toks.append(k)
            if k == "params" and isinstance(v, dict):
                toks += [tok(p) for p in v]
    elif kind == "preview":
        lines = text.split("\n")
        toks.append(lines[0].rsplit(" ", 1)[0])
        for ln in lines[1:]:
            if not ln:
                continue
            if re.match(r"\d+ ", ln):
                toks.append("<id>")
            elif ln.startswith("morph "):
                toks.append(" ".join(ln.split(" ")[:2]))
            else:
                toks.append(ln.split(" ")[0])
    return toks


def declared_tokens(w, wid):
    d = w["decl"]
    writers = {x["id"]: x for x in d["writers"]}
    seen, todo, out = set(), [wid], {}
    while todo:
        x = todo.pop()
        if x in seen or x not in writers:
            continue
        seen.add(x)
        for f in d["fields"]:
            if f["writer"] == x:
                out[f["token"]] = f
        todo += [f["delegate"] for f in writers[x].get("forms", []) if "delegate" in f]
    return out


def runtime_findings(w, corpus, static):
    """(findings, observed {writer: set}) for corpus [(kind, name, text)]: every token declared, built and static."""
    out, seen = [], {}
    kinds = {"legacy.chunk": "legacy.chunk", "legacy.json": "legacy.json", "legacy.corner-json": "legacy.corner-json",
             "preview": "preview.chunk"}
    for kind, name, text in corpus:
        wid = kinds[kind]
        dec = declared_tokens(w, wid)
        stat = set()
        for x in [wid] + [f["delegate"] for f in {y["id"]: y for y in w["decl"]["writers"]}[wid].get("forms", [])
                          if "delegate" in f]:
            stat |= set(static.get(x, {}))
            for f in {y["id"]: y for y in w["decl"]["writers"]}.get(x, {}).get("forms", []):
                if "delegate" in f:
                    stat |= set(static.get(f["delegate"], {}))
        try:
            toks = tokenise(w, kind, text)
        except (ValueError, IndexError) as e:
            out.append(("runtime", f"{name}: does not tokenise ({e})"))
            continue
        for t in toks:
            seen.setdefault(wid, set()).add(t)
            f = dec.get(t)
            if f is None:
                out.append(("runtime", f"{name}: a real save holds `{t}`, which no field of {wid} declares"))
            elif f["status"] not in ("built", "reader-only"):
                out.append(("runtime", f"{name}: a real save holds `{t}`, declared `{f['status']}`"))
            elif f["status"] == "built" and t not in stat:
                out.append(("runtime", f"{name}: a real save holds `{t}`, which the static reading of {wid} does not "
                                       "find (the static extractor is behind the writer)"))
    # one finding per (file, token) is plenty
    uniq = list(dict.fromkeys(out))
    return uniq, seen


def dump_corpus(path):
    out = []
    for p in sorted(pathlib.Path(path).glob("*.txt")):
        out.append(("preview", p.name, p.read_text(encoding="utf-8", errors="replace")))
    return out


# ---------------------------------------------------------------- the REPORT leg: the clean room's IF-4 writer

def cleanroom_report(w):
    tree = pathlib.Path(os.environ.get(CLEANROOM["env"]) or os.path.expanduser(CLEANROOM["default"]))
    if not tree.is_dir():
        return None, f"HOLE: no clone at {tree} (set ${CLEANROOM['env']}); the IF-4 members were not compared, NOT a pass"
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


def plants(w):
    """Each planted fault must come back red with its own tag; the real tree is every rule's must-read-zero control."""
    bad, n = [], 0
    ROW = "tools/engine-preview/bridge_core.cpp"
    FX = "tools/rack/chunk.cpp"
    PP = "tools/engine-preview/preview_plugin.cpp"

    def expect(name, tag, world, need=None, corpus=None):
        nonlocal n
        n += 1
        try:
            got, _ = check(world, corpus)
        except Exception as e:   # a plant that breaks the reader tests nothing
            bad.append(f"{name}: the check raised {type(e).__name__}: {e}")
            return
        if not any(t == tag and (need is None or need in m) for t, m in got):
            bad.append(f"{name}: expected [{tag}]{' with ' + repr(need) if need else ''}, got "
                       f"{sorted({t for t, _ in got}) or 'GREEN'}")

    def edit(path, old, new):
        text = file_text(w, path)
        if text is None or old not in text:
            bad.append(f"plant anchor {old!r} is gone from {path} (the plant would test nothing)")
            return None
        return with_file(w, path, text.replace(old, new, 1))

    def field(d, writer, token):
        return next(f for f in d["fields"] if f["writer"] == writer and f["token"] == token)

    # structure [R5]
    x = edit(ROW, "  morph::write_lines(s.morph, text);", "  text += kExtra;\n  morph::write_lines(s.morph, text);")
    if x:
        expect("write_state appends a non-literal (`text += kExtra;`)", "structure", x, "kExtra")
    x = edit(ROW, "    put_num(text, v);", "    text += num_of(v);")
    if x:
        expect("write_state loses the statement a form names", "structure", x, "put_num")
    # undeclared [R1]
    x = edit(ROW, "  morph::write_lines(s.morph, text);",
             "  text += \"tempo \" + std::to_string(s.preset) + '\\n';\n  morph::write_lines(s.morph, text);")
    if x:
        expect("write_state writes a `tempo` line", "undeclared", x, "`tempo`")
    x = edit(MORPH_CORE, "void write_lines(const State& s, std::string& text) {",
             "void write_lines(const State& s, std::string& text) {\n  text += \"morph spin 1\\n\";")
    if x:
        expect("write_lines writes `morph spin`", "undeclared", x, "`morph spin`")
    x = edit(FX, '  text += "fx.end\\nprefs 1\\nprefs.end\\n";', '  text += "fx.wire 1 2\\n";\n  text += "fx.end\\nprefs 1\\nprefs.end\\n";')
    if x:
        expect("write_fx writes `fx.wire`", "undeclared", x, "`fx.wire`")
    x = edit(LEGACY, '  blob += "morph=" + self(p)->morphJson() + "\\n";',
             '  blob += "theme=dark\\n";\n  blob += "morph=" + self(p)->morphJson() + "\\n";')
    if x:
        expect("the legacy state_save writes `theme=`", "undeclared", x, "`theme`")
    x = edit(LEGACY, '    if (!intent.empty()) tail += ",\\"intent\\":\\"" + intent + "\\"";',
             '    if (!intent.empty()) tail += ",\\"intent\\":\\"" + intent + "\\"";\n    tail += ",\\"theme\\":1";')
    if x:
        expect("the legacy stateJson writes a `theme` member", "undeclared", x, "`theme`")
    pt = copy.deepcopy(w["manifests"]["passthrough"][0]) if w["manifests"].get("passthrough", (None,))[0] else None
    if pt:
        pt["params"].append(dict(pt["params"][0], address="pass.global", **{"class": "global"}))
        c = dict(w)
        c["manifests"] = dict(w["manifests"], passthrough=(pt, "plant"))
        expect("a manifest key of class `global`", "undeclared", c, "pass.global")
    else:
        bad.append("the passthrough manifest is missing (the manifest plant would test nothing)")
    expect("a field declared never saved that write_fx emits (`prefs`)", "undeclared",
           with_decl(w, lambda d: field(d, "rack.fx", "prefs").update(status="never-saved")), "never saved")
    # unwritten [R2], and its must-read-zero twin
    tilt = {"writer": "preview.morph", "token": "morph tilt", "owner": "morph", "scope": "patch",
            "load": {"host": "apply-clamped", "patch": "n/a", "absent": "default"}, "migration": "absolute",
            "status": "built", "rests_on": ["RC-11.1"], "evidence": [f"{MORPH_CORE}::write_lines"]}
    expect("a built `morph tilt` no writer emits", "unwritten", with_decl(w, lambda d: d["fields"].append(dict(tilt))),
           "morph tilt")
    n += 1
    got, _ = check(with_decl(w, lambda d: d["fields"].append(dict(tilt, status="unbuilt"))))
    if got:
        bad.append(f"the same `morph tilt` declared unbuilt must read zero, got {sorted({t for t, _ in got})}")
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
        expect(name, "attributes", with_decl(w, fn), need)
    # family [R7]
    expect("fx.device declared per corner", "family",
           with_decl(w, lambda d: field(d, "rack.fx", "fx.device").update(scope="patch-per-corner")), "fx.device")
    spec = file_text(w, SPEC)
    expect("a section-5 class cell spec5-rows does not map", "family",
           with_file(w, SPEC, edit_cell(spec, "voice.gravity", "class", "M, global")), "voice.gravity")
    expect("a Device row with no override", "family",
           with_file(w, SPEC, edit_cell(spec, "voice.gravity", "class", "D")), "voice.gravity")
    x = edit(MORPH_CORE, '    row("morph.glide", 0, 5, 0.008, Law::Pow),',
             '    row("morph.glide", 0, 5, 0.008, Law::Pow),\n    row("morph.spin", 0, 1, 0, Law::Lin),')
    if x:
        expect("kRows gains a key D.2 does not have", "family", x, "morph.spin")
    # defaults [R4]
    x = edit(MORPH_CORE, 'row("morph.temperature", 0.02, 4, 1, Law::Log)', 'row("morph.temperature", 0.02, 4, 2, Law::Log)')
    if x:
        expect("kRows temperature 1 -> 2", "defaults", x, "d2:morph.temperature")
        expect("the same with an approval naming ADR-9999", "defaults",
               with_lock(x, lambda l: l.setdefault("approvals", []).append(
                   {"field": "d2:morph.temperature", "to": 2.0, "adr": "ADR-9999", "migration": "pre-release"})),
               "ADR-9999")
        n += 1
        got, _ = check(with_lock(x, lambda l: l.setdefault("approvals", []).append(
            {"field": "d2:morph.temperature", "to": 2.0, "adr": "ADR-429", "migration": "pre-release"})))
        if [m for t, m in got if t == "defaults" and "morph.temperature" in m]:
            bad.append("an approved change (ADR-429, pre-release) must read zero on its field")
    expect("a section-5 default changed", "defaults",
           with_file(w, SPEC, edit_cell(spec, "voice.gravity", "default", "0.5")), "spec5:voice.gravity")
    if pt:
        pg = copy.deepcopy(w["manifests"]["passthrough"][0])
        pg["params"][0]["default"] = 1
        c = dict(w)
        c["manifests"] = dict(w["manifests"], passthrough=(pg, "plant"))
        expect("a manifest default pass.gain 0 -> 1", "defaults", c, "pass.gain")
    bank = "tools/engine-preview/demo_bank.json"
    expect("a diff-base bank file changed", "defaults", with_file(w, bank, (file_text(w, bank) or "") + " "), bank)
    x = edit(LEGACY, '{3, "seed", "Seed", 0, 999999, 1234, true, nullptr}', '{3, "seed", "Seed", 0, 999999, 1235, true, nullptr}')
    if x:
        expect("a frozen legacy default changed, with an approval", "defaults",
               with_lock(x, lambda l: l.setdefault("approvals", []).append(
                   {"field": "legacy:seed", "to": 1235.0, "adr": "ADR-429", "migration": "pre-release"})), "frozen")
    # Append-only, against the lock itself standing in for origin/main's (so it runs before the lock is on main too).
    k0 = next(iter(w["lock"]["defaults"]))
    c = with_lock(w, lambda l: l["defaults"].pop(k0, None))
    c["origin_lock"] = w["lock"]
    expect("the lock drops an entry origin/main has", "defaults", c, "append-only")
    # census [R6]
    x = edit(PP, "const clap_plugin_state_t kState = {state_save, state_load};",
             "const clap_plugin_state_t kState = {state_save, state_load};\nconst clap_plugin_state_t kState2 = {state_save, state_load};")
    if x:
        expect("a second clap_plugin_state_t in preview_plugin.cpp", "census", x, "kState2")
    x = edit(PP, "void write_stats(Plugin& s) {", "void write_stats(Plugin& s) {\n  std::ofstream patch_file(\"patch.horde\");")
    if x:
        expect("an std::ofstream to a patch file", "census", x, "patch_file")
    page = PAGE_FILES[0]
    expect("a page localStorage key holding the patch", "census",
           with_file(w, page, (file_text(w, page) or "") + "\nlocalStorage.setItem('horde.patch', s);\n"), "horde.patch")
    # clause-reading [R9]
    x = edit(SPEC, "| MO-31 | **The patch's `fx` member**", "| MO-31 | **The patch's `fx` record**")
    if x:
        expect("one word of MO-31 changed", "clause-reading", x, "MO-31")
    # runtime [R8]
    expect("a preview save holding `tempo 120`", "runtime", w, "`tempo`",
           corpus=[("preview", "plant.txt", "horde-engine-preview 7\npreset 0\ntempo 120\nfx 1\nfx.end\nprefs 1\nprefs.end\n")])
    expect("a legacy chunk holding `theme=dark`", "runtime", w, "`theme`",
           corpus=[("legacy.chunk", "plant.txt", "hypersaw-state 2\nengine_revision=2\ntheme=dark\n")])
    return bad, n


# ---------------------------------------------------------------- the lock's writers

def append(w):
    tree, holes, _ = tree_defaults(w)
    lock = w["lock"]
    lock.setdefault("defaults", {})
    new = {k: v for k, v in tree.items() if k not in lock["defaults"]}
    lock["defaults"].update(new)
    LOCK.write_text(json.dumps(lock, indent=1, sort_keys=False) + "\n", encoding="utf-8")
    print(f"state_contract_check: --append recorded {len(new)} defaults; {len(holes)} module trees absent "
          "(their keys are not recorded: run where the trees are)")


def approve(w, field, adr, migration):
    tree, _, frozen = tree_defaults(w)
    if field not in tree:
        sys.exit(f"state_contract_check: no tree default `{field}`")
    if frozen.get(field):
        sys.exit(f"state_contract_check: `{field}` is frozen (ADR-186): it admits no approval")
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
    legacy_found, legacy_seen = runtime_findings(w, w["legacy_corpus"], emitted)
    found += legacy_found
    preview_seen = None
    if runtime_dir:
        corpus = dump_corpus(runtime_dir)
        if corpus:
            f2, preview_seen = runtime_findings(w, corpus, emitted)
            found += f2
    bad, n_plants = plants(w)
    d = w["decl"]
    P = "state_contract_check:"

    for q in d["questions"]:
        print(f"{P} NOTE [{q['id']}] {q['text']}")
    for nline in d["notes"]:
        print(f"{P} NOTE {nline}")
    diffs = [f for f in d["fields"] if f["migration"].startswith("diff:")]
    print(f"{P} NOTE {len(diffs)} saved fields are written as differences from a base "
          f"({', '.join(sorted({f['migration'] for f in diffs}))}); IF-14 (a) wants absolute values (stage B, B719): "
          "until then the defaults lock below holds every base")
    unlocked = [k for k, b in d["vocabulary"]["diff_base"].items() if not b.get("lock")]
    print(f"{P} NOTE diff bases fixed by code constants, not locked: {', '.join(unlocked)}")
    keys = page_note(w)
    print(f"{P} NOTE page localStorage: {len(keys)} setItem sites ({', '.join(keys)}), machine storage, never in a save "
          "(GN-44, ADR-147; the GUI session's, ADR-336): printed, not gated, but a patch-state key is red (Q4)")

    holes = []
    for f in d["fields"]:
        if f["status"] in ("unbuilt", "known-hole"):
            holes.append(f)
    by = {}
    for f in holes:
        by.setdefault((f["status"], f["writer"]), []).append(f["token"])
    for (st, wid), toks in sorted(by.items()):
        print(f"{P} HOLE {st} ({wid}): {len(toks)} fields: {', '.join(toks)}")
    if w.get("origin_lock") is None:
        print(f"{P} NOTE the defaults lock is not on origin/main yet: append-only is checked against it from the next "
              "PR on (its plant runs every run)")
    _, mholes, _ = tree_defaults(w)
    for h in mholes:
        print(f"{P} HOLE module keys: {h}; NOT a pass for them")
    for wid in ("legacy.chunk", "legacy.json", "legacy.corner-json"):
        seen = legacy_seen.get(wid, set())
        dec = declared_tokens(w, wid)
        never = sorted(t for t, f in dec.items() if f["status"] == "built" and t not in seen)
        if never:
            print(f"{P} HOLE runtime ({wid}, the legacy corpus): {len(never)} built fields no corpus save exercises: "
                  f"{', '.join(never)}")
    if runtime_dir is None:
        print(f"{P} HOLE runtime (preview): no --runtime corpus in this run (./verify full supplies it); the preview's "
              "real saves were not read, NOT a pass")
    elif preview_seen is None:
        print(f"{P} HOLE runtime (preview): {runtime_dir} holds no chunk (did bridge_test and smoke run?); NOT a pass")
    else:
        dec = declared_tokens(w, "preview.chunk")
        never = sorted(t for t, f in dec.items() if f["status"] == "built" and t not in preview_seen.get("preview.chunk", set()))
        print(f"{P} runtime (preview): {len(dump_corpus(runtime_dir))} real chunks read"
              + (f"; HOLE: {len(never)} built fields no save exercised: {', '.join(never)}" if never else ""))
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
        print(f"{P} RED, a must-fail plant did not fail:\n  " + "\n  ".join(bad), file=sys.stderr)
    if found or bad:
        tags = sorted({t for t, _ in found})
        print(f"{P} RED, {len(found)} findings [{', '.join(tags)}]; {n_plants - len(bad)} of {n_plants} must-fail "
              "plants fired", file=sys.stderr)
        return 1
    built = sum(1 for f in d["fields"] if f["status"] == "built")
    tree, _, _ = tree_defaults(w)
    print(f"{P} GREEN, {len(d['writers'])} writers ({sum(1 for x in d['writers'] if x['status'] == 'built')} built), "
          f"{len(d['fields'])} declared fields ({built} built), {sum(len(t) for t in emitted.values())} emitted tokens "
          f"attributed and declared, {len(tree)} defaults held by the lock, {len(d['clauses'])} clauses pinned, "
          f"{len(w['legacy_corpus'])} legacy saves read with zero undeclared tokens; {n_plants} must-fail plants fired "
          f"under their own tags ({len(TAGS)} rules)")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
