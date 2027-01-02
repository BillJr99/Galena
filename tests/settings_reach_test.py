# SPDX-License-Identifier: GPL-3.0-or-later
"""Every named Settings row is in a Settings group, and every app is reachable.

A row with a name that is in no `grp_rows` group is a setting the radio cannot
reach, and an app id that no menu, tile or named event opens is a dead screen.
Both are failures. The exceptions are listed below with the reason.

Run from the repository root: python3 -I tests/settings_reach_test.py
"""
import glob
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = os.path.join(ROOT, 'src')


def read(path):
    with open(path, encoding='utf-8') as fh:
        return fh.read()


ui = read(os.path.join(SRC, 'ui.c'))
extras = read(os.path.join(SRC, 'extras.inc'))
inbox = read(os.path.join(SRC, 'inbox.inc'))
all_src = '\n'.join(read(p) for p in sorted(
    glob.glob(os.path.join(SRC, '*.c')) + glob.glob(os.path.join(SRC, '*.inc'))))

# ---- Settings rows and their groups ----------------------------------------
enum = re.search(r'enum \{ (SET_MODE.*?)NSET \};', ui, re.S).group(1)
set_ids = [x.strip().split('//')[0].strip() for x in enum.split(',') if x.strip()]
set_ids = [i for i in set_ids if i.startswith('SET_')]
named = dict(re.findall(r'\[(SET_[A-Z0-9_]+)\] = \{ "((?:[^"\\]|\\.)*)"', ui))

# grp_rows, taking the branch this build compiles (WAVEX_VOX is out of it).
block = re.search(r'static const int8_t grp_rows\[\]\[19\] = \{(.*?)\n\};', ui, re.S).group(1)
active = []
skip = False
for line in block.split('\n'):
    s = line.strip()
    if s.startswith('#ifdef WAVEX_VOX'):
        skip = True
    elif s.startswith('#else') and skip:
        skip = False
    elif s.startswith('#'):
        continue
    elif not skip:
        active.append(line)
groups = re.findall(r'\{ ([^{}]*?) \}', '\n'.join(active))
first_page = groups[:9]  # the nine groups the Settings home lists
group_of = {}
first_of = {}
for gi, group in enumerate(groups):
    for s in re.findall(r'(SET_[A-Z0-9_]+)', group):
        group_of.setdefault(s, []).append(gi)
        if gi < 9:
            first_of.setdefault(s, []).append(gi)

# A named row the radio cannot reach, with the reason it is allowed to be absent.
SET_EXCEPTIONS = {
    'SET_ABOUT': 'the About screen is Tools > About WaveX; the Settings About group is empty',
    'SET_VOX': 'VOX is out of this build (the #ifdef WAVEX_VOX branch is not compiled)',
}
# A named row shown in two first-page groups on purpose.
SET_DUPLICATE_EXCEPTIONS = {
    'SET_TZ': 'Time zone is listed in both Display & sound and Zones & region, as the guide says',
}

problems = []
for sid in set_ids:
    if sid not in named:
        problems.append('%s has no settings[] row' % sid)
        continue
    where = group_of.get(sid, [])
    if not where:
        if sid not in SET_EXCEPTIONS:
            problems.append('%s "%s" is in no Settings group' % (sid, named[sid]))
    elif len(first_of.get(sid, [])) > 1 and sid not in SET_DUPLICATE_EXCEPTIONS:
        problems.append('%s "%s" is in two first-page groups: %s'
                        % (sid, named[sid], first_of[sid]))

# ---- App reachability ------------------------------------------------------
app_enum = re.search(r'enum \{ A_P25(.*?)A_NONE \};', ui, re.S).group(1)
app_ids = ['A_P25'] + [x.strip().split('//')[0].strip() for x in app_enum.split(',') if x.strip()]
app_ids = [i for i in app_ids if i.startswith('A_')]

reach = set()
for blk in re.findall(r'static const app_t (?:apps|dock)\[\] = \{(.*?)\};', ui, re.S):
    reach |= set(re.findall(r'\b(A_[A-Z0-9_]+)\b', blk))
reach |= set(re.findall(r'\b(A_[A-Z0-9_]+)\b',
                        re.search(r'dv_apps\[4\] = \{(.*?)\};', extras, re.S).group(1)))
reach |= set(re.findall(r'\b(A_[A-Z0-9_]+)\b',
                        re.search(r'msg_apps\[NMSGAPPS\] = \{(.*?)\};', inbox, re.S).group(1)))
reach |= set(re.findall(r'open_app\((A_[A-Z0-9_]+)\)', all_src))
reach |= set(re.findall(r'app_id = (A_[A-Z0-9_]+)', all_src))
# The Tools rows: the T_* enum and its open_app switch.
tenum = re.search(r'enum \{ (T_[A-Z0-9_]+.*?)NTOOL \};', extras, re.S).group(1)
for t in [x.strip().split('//')[0].strip() for x in tenum.split(',') if x.strip()]:
    if not t.startswith('T_'):
        continue
    m = re.search(r'case ' + t + r':\s*open_app\((A_[A-Z0-9_]+)\)', all_src)
    if m:
        reach.add(m.group(1))

# Every app is reachable; none is listed as an exception.
APP_EXCEPTIONS = {}

for aid in app_ids:
    if aid not in reach and aid not in APP_EXCEPTIONS:
        problems.append('%s is opened from no menu, tile or named event' % aid)

if problems:
    print('settings/app reachability failures:')
    for p in problems:
        print(' -', p)
    sys.exit(1)
print('settings reachability: %d named rows, %d apps, all reachable'
      % (len(named), len(app_ids)))
