#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Inline a page's ES module imports into one plain <script>, so it runs from file://.

A browser refuses `import` on a file:// page, and the offline package ships pages alone, so each shipped page has to
be one file with no `import` and nothing beside it. This walks the static import graph, renames every top-level
binding to a unique name, and rewrites each module's re-exports as an assignment to the name the page asked for.
The sources in tools/ and shared/ stay as they are; only the built pages are flattened.
"""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent


def resolve(spec: str, page_dir: Path) -> Path:
    for cand in ((page_dir / spec), (ROOT / "shared" / spec)):
        if cand.is_file():
            return cand.resolve()
    raise SystemExit(f"inline_pages: cannot resolve {spec!r} from {page_dir}")


DECL = re.compile(r'^(\s*)(export\s+)?(const|let|var|function|class)\s+([A-Za-z_$][\w$]*)')
IMPORT = re.compile(r'^\s*import\s*\{([^}]*)\}\s*from\s*"([^"]+)"\s*;?')


class Module:
    def __init__(self, path):
        self.path = path
        self.body = []          # lines, with declarations renamed
        self.exports = {}       # exported name -> local binding name
        self.counter = 0

    def fresh(self, base):
        self.counter += 1
        return f"__{base}_{self.counter}"

    def load(self, seen=None):
        """Walk this module's static imports first, then rewrite this module's own text."""
        seen = set(seen or [])
        key = str(self.path)
        if key in seen:
            return
        seen.add(key)
        # imported name -> (module, binding that defines it)
        imported = {}
        lines = self.path.read_text(encoding="utf-8").split("\n")
        kept = []
        for line in lines:
            m = IMPORT.match(line)
            if m:
                names = [n.strip() for n in m.group(1).split(",") if n.strip()]
                dep = Module(resolve(m.group(2), self.path.parent))
                dep.load(seen)
                for n in names:
                    imported[n] = dep.exports.get(n, dep.exports.get(n))
                continue
            kept.append(line)
        local = {}
        for line in kept:
            s = line.strip()
            if s.startswith("// SPDX"):
                continue        # the sources keep their licence headers; a shipped page is not a second copy
            m = DECL.match(line)
            if m and not re.match(r"\s*(if|for|while|switch|catch)\b", line):
                name = m.group(4)
                if m.group(2):          # exported declaration
                    binding = self.fresh(name)
                    line = f"{m.group(1)}{m.group(3)} {binding}{line[m.end():]}"
                    self.exports[name] = binding
                    local[name] = binding
                else:
                    local[name] = name
            elif re.match(r'\s*export\s*\{', line):
                # re-export list: emitted after the body, once every source binding is known
                continue
            self.body.append(self._rewrite(line, local))
        for line in kept:
            m = re.match(r'\s*export\s*\{([^}]*)\}\s*;?', line)
            if not m:
                continue
            for part in m.group(1).split(","):
                part = part.strip()
                if not part:
                    continue
                if " as " in part:
                    src, out = [x.strip() for x in part.split(" as ")]
                else:
                    src = out = part
                target = imported.get(src) or local.get(src)
                if target:
                    self.exports[out] = target
        self.imported = imported

    def _rewrite(self, line, local):
        """Rename bare references to this module's own bindings; dotted and property uses are left alone."""
        def sub(m):
            return local.get(m.group(0), m.group(0))
        return re.sub(r'(?<![\w$.])([A-Za-z_$][\w$]*)(?![\w$])', sub, line)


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
        names = [n.strip() for n in imps.group(1).split(",") if n.strip()]
        dep = Module(resolve(imps.group(2), page_dir))
        dep.load()
        aliases = []
        for n in names:
            binding = dep.exports.get(n)
            if not binding:
                raise SystemExit(f"inline_pages: {dep.path} does not export {n}")
            aliases.append(f"var {n} = {binding};")
        rest = IMPORT.sub("", body, count=1)
        out.append(html[pos:m.start()])
        out.append("<script>\n" + "\n".join(dep.body) + "\n" + "\n".join(aliases) + "\n" + rest + "\n</script>")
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
        fixed = inline(p.read_text(encoding="utf-8"), p.resolve())
        print(f"{p}: {'inlined' if fixed != p.read_text(encoding='utf-8') else 'unchanged'}")
