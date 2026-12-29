#!/usr/bin/env python3
"""product_identity_check -- horde, its engine preview and the legacy plug-in are three plug-ins (ADR-439 ruling 3).

WIRED: ./verify fast

A host tells plug-ins apart by CLAP id, by VST3 class id (hashed from the CLAP id), by AU type, manufacturer and subtype,
and by file name. Two that share one replace each other, silently, in every project saved with either. So, statically,
from tools/engine-preview/product_identity.h, its CMakeLists.txt and src/plugin_identity.h with the main CMakeLists.txt:
  - the preview's and horde's identities equal the frozen table here: changing one orphans saved projects;
  - no two of the plug-ins share an id, a file name, an AU code pair, a log folder or a preset folder;
  - no two show the same name in a host's list, but for the pairs in SAME_NAME, which are said on every run;
  - the header and CMake agree on the id, and HORDE_PRODUCT defaults to OFF.
Self-calibrating: planted faults must read red. The built bundles are tools/short_check.py's,
which holds them to the same frozen table.
"""
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
HEADER, CMAKE = "tools/engine-preview/product_identity.h", "tools/engine-preview/CMakeLists.txt"
LEGACY_HEADER, LEGACY_CMAKE = "src/plugin_identity.h", "CMakeLists.txt"
FROZEN = {
    "preview": {"clapId": "com.mindlathe.horde-engine-preview", "displayName": "horde ENGINE PREVIEW", "logFolder": "horde-engine-preview",
                "presetFolder": "Mindlathe/horde-engine-preview", "file": "horde-engine-preview", "bundle": "com.mindlathe.horde-engine-preview", "au": "LfTk HsEp"},
    "horde": {"clapId": "com.mindlathe.horde", "displayName": "horde", "logFolder": "horde", "presetFolder": "Mindlathe/horde",
              "file": "mindlathe-horde", "bundle": "com.mindlathe.horde", "au": "Mndl Hord"},
}
# horde and the legacy plug-in both show as "horde" (and both makers as "Mindlathe"), so with both installed a host lists
# two alike. No saved project confuses them: the ids differ. Which one changes its shown name is the human's to say.
SAME_NAME = {("horde", "horde")}   # (which plug-in, the name it shares with the legacy one)


def read(root=ROOT):
    return {p: (root / p).read_text(encoding="utf-8") for p in (HEADER, CMAKE, LEGACY_HEADER, LEGACY_CMAKE)}


def judge(files):
    fails, ids = [], {}
    for which, name in (("preview", "kPreview"), ("horde", "kHorde")):
        m = re.findall(r"constexpr Identity " + name + r'\s*=\s*\{"([^"]*)",\s*"([^"]*)",\s*"[^"]*",\s*"([^"]*)",\s*"([^"]*)"\};', files[HEADER])
        if len(m) != 1:
            return [f"{HEADER}: expected one {name}, found {len(m)}"]
        ids[which] = dict(zip(("clapId", "displayName", "logFolder", "presetFolder"), m[0]))
    if not re.search(r"#ifdef HORDE_PRODUCT\s+kHorde;\s+#else\s+kPreview;\s+#endif", files[HEADER]):
        fails.append(f"{HEADER}: kIdentity isn't kHorde under HORDE_PRODUCT and kPreview otherwise")
    if re.findall(r'option\(HORDE_PRODUCT "[^"]*" (\w+)\)', files[CMAKE]) != ["OFF"]:
        fails.append(f"{CMAKE}: option(HORDE_PRODUCT) must be there once, OFF")
    block = re.search(r"# ---- identity block.*?\nif\(HORDE_PRODUCT\)(.*?)\nelse\(\)(.*?)\nendif\(\)", files[CMAKE], re.S)
    if not block:
        return fails + [f"{CMAKE}: no identity block"]
    for which, body in (("horde", block[1]), ("preview", block[2])):
        v = dict(re.findall(r'set\(PREVIEW_(\w+) "([^"]*)"\)', body))
        ids[which].update(file=v.get("OUTPUT_NAME"), bundle=v.get("BUNDLE_ID"), au=f"{v.get('AU_MANUFACTURER')} {v.get('AU_SUBTYPE')}")
        if v.get("DISPLAY_NAME") != ids[which]["displayName"]:
            fails.append(f"{which}: CMake's display name isn't the header's")
        if ids[which]["bundle"] != ids[which]["clapId"]:
            fails.append(f"{which}: the bundle identifier isn't the CLAP id")
        if any(len(c) != 4 for c in ids[which]["au"].split()):
            fails.append(f"{which}: an AU code isn't four characters")
    if "add_compile_definitions(HORDE_PRODUCT)" not in block[1]:
        fails.append(f"{CMAKE}: HORDE_PRODUCT isn't passed to the compiler")
    for which, frozen in FROZEN.items():
        fails += [f"{which}: {k} is {ids[which].get(k)!r}, frozen as {v!r}" for k, v in frozen.items() if ids[which].get(k) != v]
    # The legacy plug-in and its test twin, as src/plugin_identity.h and the main build declare them.
    legacy = {"displayName": set(re.findall(r'Identity k(?:Real|Test) = \{"[^"]*",\s*"([^"]*)"', files[LEGACY_HEADER])),
              "clapId": set(re.findall(r'"(com\.[\w.-]+)"', files[LEGACY_HEADER])),
              "file": set(re.findall(r'set\(HORDE_OUTPUT_NAME\s+"([^"]*)"\)', files[LEGACY_CMAKE])),
              "au": {f"LfTk {c}" for c in re.findall(r'set\(HORDE_AUV2_SUBTYPE_CODE\s+"([^"]*)"\)', files[LEGACY_CMAKE])},
              "bundle": set(re.findall(r'set\(HORDE_BUNDLE_IDENTIFIER\s+"([^"]*)"\)', files[LEGACY_CMAKE]))}
    for field, taken in legacy.items():
        if len(taken) < 2:
            fails.append(f"the legacy plug-in's {field} wasn't found: this check has gone blind")
    shared = {(w, ids[w]["displayName"]) for w in ids if ids[w]["displayName"].lower() in {n.lower() for n in legacy["displayName"]}}
    fails += [f"{w} no longer shows as {n!r} like the legacy plug-in: delete it from SAME_NAME" for w, n in SAME_NAME - shared]
    for field in ("clapId", "displayName", "file", "au", "bundle", "logFolder", "presetFolder"):
        # Case folded: the disk doesn't tell Horde from horde.
        seen = {t.lower() for t in legacy.get(field, ())}
        for which in ids:
            value = str(ids[which][field]).lower()
            if value in seen and not (field == "displayName" and (which, ids[which][field]) in SAME_NAME):
                fails.append(f"{which}: {field} {value!r} is already another plug-in's")
            seen.add(value)
    return fails


def main():
    files = read()
    fails = judge(files)
    for f in fails:
        print(f"product_identity_check: FAIL: {f}")
    plants = [(HEADER, '"com.mindlathe.horde", "horde"', '"com.lifted-truck.hypersaw", "horde"'), (CMAKE, '"mindlathe-horde"', '"Horde"'),
              (CMAKE, 'AU_SUBTYPE "Hord"', 'AU_SUBTYPE "HsEp"'), (CMAKE, 'instead of the engine preview" OFF', 'instead of the engine preview" ON'),
              (HEADER, 'Mindlathe/horde"}', 'Mindlathe/horde-engine-preview"}'), (CMAKE, "  add_compile_definitions(HORDE_PRODUCT)\n", ""),
              (HEADER, '"com.mindlathe.horde-engine-preview", "horde', '"com.mindlathe.preview", "horde'),
              (LEGACY_HEADER, '"horde TEST"', '"horde ENGINE PREVIEW"'), (LEGACY_HEADER, '"com.lifted-truck.hypersaw", "horde"', '"com.lifted-truck.hypersaw", "horde classic"')]
    for path, old, new in plants:
        if files[path].count(old) != 1 or not judge({**files, path: files[path].replace(old, new)}):
            print(f"product_identity_check: FAIL: the planted fault {new.strip()!r} in {path} didn't read red")
            fails.append("plant")
    if not fails:
        print(f"product_identity_check: ok: horde, the preview and the legacy plug-in share no id, code, file or folder; {len(plants)} planted faults red. "
              + "; ".join(f"SAME NAME in a host's list: {w} and the legacy plug-in both show as {n!r}, the human's to change" for w, n in sorted(SAME_NAME)))
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
