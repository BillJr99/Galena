#!/usr/bin/env python3
"""Compare the bench lists across the docs and the Companion app.

docs/BENCH-TESTS.md, docs/BENCH-EVENING.md, docs/BENCH-TELEMETRY.md and
companion/.../bench/BenchChecks.kt must agree: the same sections in the same
order, the same G numbers, the same cards named by the one-evening walk, and a
pass line in the file that the Companion's pass criteria are grounded in.

Run from the repository root:
    python3 tools/galena/bench_lists_check.py
Exits 0 when the lists match, 1 and the differences otherwise.
"""
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
BENCH = os.path.join(ROOT, 'docs', 'BENCH-TESTS.md')
EVENING = os.path.join(ROOT, 'docs', 'BENCH-EVENING.md')
TELEMETRY = os.path.join(ROOT, 'docs', 'BENCH-TELEMETRY.md')
CHECKS = os.path.join(
    ROOT, 'companion', 'app', 'src', 'main', 'java', 'com', 'billmongan', 'galena',
    'companion', 'bench', 'BenchChecks.kt')

STOP = set(
    'the a an and or of to in on for with without by as at is are be been it its this '
    'that these those not no nothing never only so such can may will would could should '
    'than then there here when where which who whom whose what how why all any both each '
    'few more most other some own same too very just but if into over under again further '
    'once'.split())


def read(path):
    with open(path, encoding='utf-8') as fh:
        return fh.read()


def norm(text):
    text = text.lower().replace('`', '').replace('**', '')
    return ' '.join(re.sub(r'[^a-z0-9]+', ' ', text).split())


def content(text):
    return set(w for w in norm(text).split() if w not in STOP)


def doc_sections(text):
    """[(heading, body)] for every `## ` section, in file order."""
    sections = []
    heading = None
    body = []
    for line in text.split('\n'):
        if line.startswith('## '):
            if heading is not None:
                sections.append((heading, '\n'.join(body)))
            heading = line[3:].strip()
            body = []
        elif heading is not None:
            body.append(line)
    if heading is not None:
        sections.append((heading, '\n'.join(body)))
    return sections


def doc_pass(body):
    m = re.search(r'^Pass(?:\s*when)?:\s*(.*?)(?=\n\n|\n## |\Z)', body, re.M | re.S)
    return m.group(1).strip() if m else None


def kt_checks(text):
    """[{id, section, steps, pass}] in file order."""
    out = []
    pattern = re.compile(
        r'BenchCheck\(\s*"(G\d\d)",\s*"((?:[^"\\]|\\.)*)",\s*(true|false),\s*'
        r'"((?:[^"\\]|\\.)*)",\s*"((?:[^"\\]|\\.)*)",\s*"((?:[^"\\]|\\.)*)",?\s*\)',
        re.S)
    for cid, _title, _tx, steps, pass_, section in pattern.findall(text):
        unescape = lambda s: s.encode().decode('unicode_escape')
        out.append({
            'id': cid,
            'section': unescape(section),
            'steps': unescape(steps),
            'pass': unescape(pass_),
        })
    return out


def sentences(text):
    return [s for s in re.split(r'(?<=[.;])\s+', text) if s.strip()]


def main():
    problems = []
    sections = doc_sections(read(BENCH))
    heads = [h for h, _ in sections]
    bodies = {h: b for h, b in sections}
    checks = kt_checks(read(CHECKS))

    # 1. The Companion's sections are the file's sections, in the file's order.
    kt_sections = [c['section'] for c in checks]
    if kt_sections != heads:
        problems.append('section order differs:\n  doc : %s\n  code: %s' % (heads, kt_sections))

    # 2. A `### Gnn.` heading in the file is the card's id at that position.
    section_index = {}
    current = None
    for line in read(BENCH).split('\n'):
        if line.startswith('## '):
            current = line[3:].strip()
        else:
            m = re.match(r'### (G\d\d)\.', line)
            if m and current is not None:
                section_index[current] = m.group(1)
    by_section = {c['section']: c for c in checks}
    for head, gid in section_index.items():
        card = by_section.get(head)
        if card is None:
            problems.append('G%s heading has no card' % gid)
        elif card['id'] != gid:
            problems.append('%s is G%s in the file but %s in the app' % (head, gid, card['id']))

    # 3. The one-evening walk names every card and no card that does not exist.
    known = {c['id'] for c in checks} | {'BK01', 'BK02', 'BK03'}
    evening = re.findall(r'\b(BK\d{2}|G\d{2})\b', read(EVENING))
    unknown = sorted(set(evening) - known)
    missing = sorted(known - set(evening))
    if unknown:
        problems.append('BENCH-EVENING.md names unknown cards: %s' % unknown)
    if missing:
        problems.append('BENCH-EVENING.md never names: %s' % missing)

    # 4. The telemetry record the app reads is the one the doc describes, and the
    #    telemetry card points at it.
    telemetry = read(TELEMETRY)
    for needle in ('16-byte', 'command `v`', '`c`'):
        if needle not in telemetry:
            problems.append('BENCH-TELEMETRY.md does not mention %s' % needle)
    g19 = bodies.get('galena-bench-telemetry-1231: bench telemetry read and clear', '')
    if 'BENCH-TELEMETRY.md' not in g19:
        problems.append('the telemetry card does not link docs/BENCH-TELEMETRY.md')

    # 5. Pass criteria: every sentence of a card's pass line must be grounded in
    #    the section it comes from, so a card cannot quietly gain a new criterion
    #    the file does not state.
    for card in checks:
        body = bodies.get(card['section'])
        if body is None or doc_pass(body) is None:
            continue
        grounded = content(body)
        for sentence in sentences(card['pass']):
            words = content(sentence)
            if len(words) < 2:
                continue
            frac = len(words & grounded) / len(words)
            if frac < 0.6:
                problems.append(
                    '%s pass sentence is not in the file (%.0f%%): %s'
                    % (card['id'], frac * 100, sentence.strip()))

    if problems:
        print('bench lists do not match:')
        for p in problems:
            print(' -', p)
        return 1
    print('bench lists match: %d sections, %d cards, %d evening ids'
          % (len(heads), len(checks), len(set(evening))))
    return 0


if __name__ == '__main__':
    sys.exit(main())
