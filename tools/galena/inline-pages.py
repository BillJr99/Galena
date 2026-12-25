#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Inline a page's ES module imports into one plain <script>, so it runs from file://.

A browser refuses `import` on a file:// page, and the offline package ships pages alone, so each shipped page has to
be one file with no `import` and nothing beside it.

Each source module keeps its own top-level names: nothing is renamed, so a default parameter, a shadowing `const`
and a property access all survive exactly as written. Only the boundaries change. A module's `import` line becomes
an alias of the name the dependency exported, and its `export` declarations become plain declarations, since a
`<script>` has no module scope to export from. Modules are emitted once, in dependency order, then the page's own
script with its imports resolved the same way.

The sources in tools/ and shared/ stay as they are; only the built pages are flattened.
"""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent


def resolve(spec: str, page_dir: Path) -> Path:
    # A page is inlined in place, and the build copies it away from tools/, so its ./galena/*.mjs import no longer
    # sits beside it. The sources are the ground truth: tools/ holds the wrapper module, shared/ what it reaches.
    here = ROOT / "tools"
    for cand in ((page_dir / spec), (here / spec), (ROOT / "shared" / spec)):
        if cand.is_file():
            return cand.resolve()
    raise SystemExit(f"inline_pages: cannot resolve {spec!r} from {page_dir}")


IMPORT = re.compile(r'^[ \t]*import\s*\{([^}]*)\}\s*from\s*"([^"]+)"\s*;?', re.M)
EXPORT_LIST = re.compile(r'^\s*export\s*\{([^}]*)\}\s*;?')
# `export const|let|var|function|class NAME`: drop only the `export ` keyword, keeping the declaration.
EXPORT_DECL = re.compile(r'^(\s*)export\s+(?=(?:async\s+)?(?:const|let|var|function|class)\s+[A-Za-z_$])')
EXPORT_NAME = re.compile(r'^export\s+(?:async\s+)?(?:const|let|var|function|class)\s+([A-Za-z_$][\w$]*)', re.M)


class Module:
    """One source module as it appears in the flattened script: imports aliased, exports made plain."""

    def __init__(self, path):
        self.path = path
        self.lines = []
        self.exported = set()
        self.notice = []        # the source's SPDX line, kept above its inlined code

    def load(self, order, seen=None):
        seen = set(seen or [])
        key = str(self.path)
        if key in seen:
            return
        seen.add(key)
        text = self.path.read_text(encoding="utf-8")
        for line in text.split("\n"):
            if line.strip().startswith("// SPDX"):
                self.notice.append(line.strip())    # shared/ is MIT: its notice travels with every copy
                continue
            m = IMPORT.match(line)
            if m:
                names = [n.strip() for n in m.group(1).split(",") if n.strip()]
                dep = Module(resolve(m.group(2), self.path.parent))
                dep.load(order, seen)
                missing = [n for n in names if n not in dep.exported]
                if missing:
                    raise SystemExit(f"inline_pages: {dep.path} does not export {missing}")
                self.lines.append(f"// inlined from {self.path.name}: {', '.join(names)}")
                continue
            if EXPORT_LIST.match(line):
                continue            # an `export { ... }` list is only a boundary; the names are already declared
            self.lines.append(EXPORT_DECL.sub(r"\1", line))
        for name in EXPORT_NAME.findall(text):
            self.exported.add(name)
        for line in text.split("\n"):
            m = EXPORT_LIST.match(line)
            if not m:
                continue
            for part in m.group(1).split(","):
                part = part.strip()
                if not part:
                    continue
                src, _, out = part.partition(" as ")
                self.exported.add((out.strip() or src.strip()))
        order.append(self)


def inline(html: str, page_path: Path) -> str:
    page_dir = page_path.parent
    out, pos = [], 0
    for m in re.finditer(r'<script type="module">\s*(.*?)</script>', html, re.S):
        body = m.group(1)
        imps = IMPORT.search(body)
        if not imps:
            out.append(html[pos:m.end()])
            pos = m.end()
            continue
        # A page may import more than one module. Each pulls in what it reaches; a module is emitted once, because
        # Module.load walks its own imports first and skips one already seen. Every imported name must exist.
        order = []
        for dep_spec in IMPORT.findall(body):
            names = [n.strip() for n in dep_spec[0].split(",") if n.strip()]
            dep = Module(resolve(dep_spec[1], page_dir))
            dep.load(order)
            missing = [n for n in names if n not in dep.exported]
            if missing:
                raise SystemExit(f"inline_pages: {dep.path} does not export {missing}")
        flat = []
        for mod in order:
            flat.extend(mod.notice)
            flat.extend(mod.lines)
        # The page's own script: its import lines go away; the names it imported are already declared above.
        rest = IMPORT.sub("", body)
        out.append(html[pos:m.start()])
        out.append("<script>\n" + "\n".join(flat) + "\n" + rest + "\n</script>")
        pos = m.end()
    out.append(html[pos:])
    result = "".join(out)
    leftover = re.findall(r'^\s*import\s+\{[^}]*\}\s*from\s*"[^"]+"', result, re.M)
    if leftover:
        raise SystemExit(f"inline_pages: unresolved import in {page_path}: {leftover}")
    return result


if __name__ == "__main__":
    for arg in sys.argv[1:]:
        p = Path(arg)
        original = p.read_text(encoding="utf-8")
        fixed = inline(original, p.resolve())
        if fixed != original:
            p.write_text(fixed, encoding="utf-8")
        print(f"{p}: {'inlined' if fixed != original else 'unchanged'}")
