# -*- coding: utf-8 -*-
import io, re, sys, glob, os

base = os.path.join(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))), "src", "openboardview")
# Re-extract literal keys fresh
keys = []
def add(k):
    if k not in keys:
        keys.append(k)
strlit = r'"(?:[^"\\]|\\.)*"'
tr_re = re.compile(r'Tr\(\s*((?:' + strlit + r'\s*)+)\)', re.S)
call_re_tpl = r'%s\(\s*("(?:[^"\\]|\\.)*")'
for path in glob.glob(os.path.join(base, "**", "*.cpp"), recursive=True) + glob.glob(os.path.join(base, "**", "*.h"), recursive=True):
    if any(x in path for x in ["\\FileFormats\\", "\\Crypto\\", "\\imgui", "\\PDFBridge\\", "\\Renderers\\", "\\I18n.cpp"]):
        continue
    text = io.open(path, "r", encoding="utf-8", errors="replace").read()
    for m in tr_re.finditer(text):
        parts = re.findall(strlit, m.group(1), re.S)
        add("".join(p[1:-1] for p in parts))
    for fname in ["RightAlignedText", "MenuItemWithCheckbox", "ColorPreferencesItem"]:
        for m in re.finditer(call_re_tpl % fname, text):
            add(m.group(1)[1:-1])
kb = io.open(os.path.join(base, "UI", "Keyboard", "KeyBindings.cpp"), "r", encoding="utf-8").read()
desc_block = kb[kb.index("KeyBindings::descriptions"):]
desc_block = desc_block[:desc_block.index("};")]
for m in re.finditer(r'\{"([^"]*)",\s*"([^"]*)"\}', desc_block):
    if m.group(2): add(m.group(2))
for m in re.finditer(r'keybindings\["([^"]+)"\]', kb):
    add(m.group(1))
for extra in ["ASC", "DESC"]:
    add(extra)

# Parse table entries (raw C++ literal contents)
tbl_text = io.open(os.path.join(base, "I18n.cpp"), "r", encoding="utf-8").read()
start = tbl_text.index("kSpanishTranslations[] = {")
end = tbl_text.index("};", start)
tbl = tbl_text[start:end]
entries = re.findall(r'^\s*\{"((?:[^"\\]|\\.)*)",\s*"((?:[^"\\]|\\.)*)"\},', tbl, re.M)
seen = {}
dups = []
for en, es in entries:
    if en in seen: dups.append(en)
    seen[en] = es
print("keys used:", len(keys), "table entries:", len(entries), "duplicates:", len(dups))
for d in dups: print("DUP:", d)
missing = [k for k in keys if k not in seen]
for k in missing: print("MISSING:", k)
unused = [k for k in seen if k not in keys]
for k in unused: print("UNUSED:", k)
sys.exit(1 if (missing or dups) else 0)
