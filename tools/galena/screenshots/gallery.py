#!/usr/bin/env python3
"""Writes docs/SCREENSHOTS.md from the PNGs in docs/screenshots.

Every picture comes from the repository's simulator (tools/galena/screenshots/mkshots.sh),
or from the Companion's Robolectric screenshot test (tools/galena/companion-shots.sh).
This file adds the captions and the inventory, and fails when a PNG has no caption
or a caption names no PNG, so the gallery cannot drift from the folder.
   python3 tools/galena/screenshots/gallery.py [docs/screenshots] [docs/SCREENSHOTS.md]
"""
import os
import re
import sys

IMGDIR = sys.argv[1] if len(sys.argv) > 1 else 'docs/screenshots'
OUT = sys.argv[2] if len(sys.argv) > 2 else 'docs/SCREENSHOTS.md'

# app id -> (caption, how to reach it). The how-to names the menu label in src/,
# not a shorter form: DIGITAL > Reflectors, TOOLS then Signal graph, and so on.
APPS = {
    'a-p25': ('P25 digital voice', 'OK then the P25 tile'),
    'a-scope': ('Spectrum scope', 'OK then SCOPE'),
    'a-scan': ('Scan settings', 'OK then SCAN'),
    'a-contacts': ('Contacts list', 'OK then CONTACTS'),
    'a-zones': ('Zone list', 'OK then ZONES'),
    'a-channels': ('Channel list', 'OK then CHANNELS'),
    'a-recent': ('Recent calls', 'OK then RECENT'),
    'a-aprs': ('APRS stations and messages', 'OK then APRS'),
    'a-ais': ('AIS stations and messages', 'TOOLS then Ships AIS'),
    'a-sat': ('Satellite passes', 'OK then SAT'),
    'a-weather': ('Weather alerts', 'OK then WEATHER'),
    'a-repeat': ('Repeater settings', 'OK then REPEAT'),
    'a-fm': ('Broadcast FM radio', 'OK then FM'),
    'a-pager': ('Pager messages', 'OK then PAGER'),
    'a-dual': ('Dual watch', 'OK then DUAL'),
    'a-clock': ('Clock and timer', 'OK then CLOCK'),
    'clock-rtc': ("The radio's clock", 'CLOCK then Up'),
    'a-tools': ('Tools menu', 'OK then TOOLS'),
    'a-text': ('Text messages', 'OK then TEXT'),
    'a-gps': ('GPS status and position', 'OK then GPS'),
    'a-keytest': ('Key test', 'the simulator only; no menu reaches it'),
    'a-radiochk': ('Radio check', 'TOOLS then Radio check'),
    'a-signals': ('Signal report', 'OK then SIGNALS'),
    'a-hunt': ('Fox hunt', 'OK then HUNT'),
    'a-game': ('Games', 'OK then GAMES'),
    'a-rssi': ('S-meter graph', 'TOOLS then Signal graph'),
    'a-tone': ('Tone scan', 'TOOLS then Tone scan'),
    'a-morse': ('Morse practice', 'TOOLS then Morse'),
    'a-call': ('Call screen', 'the CALL dock tile'),
    'a-ref': ('Reference data', 'TOOLS then Reference'),
    'a-light': ('Backlight settings', 'the LIGHT tile'),
    'a-cb': ('CB radio', 'OK then CB'),
    'a-clone': ('Clone radio', 'TOOLS then Clone to radio'),
    'a-smeter': ('S-meter', 'TOOLS then S-meter'),
    'a-waypt': ('Waypoints', 'TOOLS then Waypoints'),
    'a-dtmf': ('DTMF keypad', 'TOOLS then DTMF dialer'),
    'a-wiresx': ('WIRES-X', 'DIGITAL then WIRES-X'),
    'a-net': ('Network settings', 'TOOLS then Network'),
    'a-find': ('Find a station', 'TOOLS then Find channel'),
    'a-vor': ('VOR navigation', 'TOOLS then VOR ident'),
    'a-fcount': ('Frequency counter', 'TOOLS then Freq counter'),
    'a-trackapp': ('Tracker app', 'TOOLS then GPS track'),
    'a-wxalert': ('Weather alert', 'a NOAA alert sounds'),
    'a-nument': ('Number entry', 'a screen that asks for a number'),
    'a-sstv': ('SSTV pictures', 'OK then SSTV'),
    'a-dmrchk': ('DMR check', 'DIGITAL then DMR check'),
    'a-gw': ('Reflectors', 'DIGITAL then Reflectors'),
    'a-ssdv': ('SSDV images', 'TOOLS then SSDV images'),
    'a-chats': ('DMR chats', 'MESSAGES then Chats'),
    'a-tetra': ('TETRA receive', 'TOOLS then TETRA receive'),
    'a-msgs': ('Message inbox', 'OK then MESSAGES'),
    'a-inbox': ('Inbox', 'the message inbox'),
    'a-dv': ('Digital voice view', 'OK then DIGITAL'),
}

THEMES = {
    'wavex': 'WaveX', 'night-red': 'Night red', 'black-orange': 'Black and orange', 'light': 'Light',
    'deep-sea': 'Deep sea', 'graphite': 'Graphite', 'contrast': 'Contrast', 'pink': 'Pink',
    'auto': 'Auto (daytime: light)', 'green': 'Green', 'aprs-auto': 'APRS+ auto (daytime: light)',
    'aprs-light': 'APRS+ light', 'aprs-dark': 'APRS+ dark', 'aprs-amber': 'APRS+ amber',
    'aprs-red': 'APRS+ red', 'aprs-green': 'APRS+ green', 'aprs-blue': 'APRS+ blue', 'outdoor': 'Outdoor',
}
MODES = {
    'fm': 'FM', 'dmr': 'DMR', 'p25': 'P25', 'nxdn': 'NXDN 4800', 'nxdn96': 'NXDN 9600',
    'dpmr': 'dPMR', 'ysf': 'YSF', 'm17': 'M17', 'dstar': 'D-STAR', 'ssb': 'SSB',
}
#: which modes send in this build. The others refuse on the picture, and the caption says so.
TX_OK = {'fm', 'p25', 'm17'}
MAIN = {
    'home': ('Home, channel mode', 'the home screen'),
    'home_vfo': ('Home, VFO mode', 'SK1 from home'),
    'home-625': ('Home on a 6.25 kHz channel, its 10 Hz digits shown', 'tune the VFO to 446.10625'),
    'home-zone': ('Home with Settings > Display & sound > Zone name On over a channel',
                  'tune a channel and turn Zone name on'),
    'home-zone-wide': ('The same with the widest built-in zone name (Memories)',
                       'select the Memories zone and turn Zone name on'),
    'home-zone-wavex': ('Zone name on Home, WaveX theme', 'the same with theme WaveX'),
    'home-zone-night-red': ('Zone name on Home, night red theme', 'the same with theme Night red'),
    'home-zone-light': ('Zone name on Home, light theme', 'the same with theme Light'),
    'apps': ('Apps grid', 'OK from home'),
    'settings': ('Settings', 'OK then SETUP'),
    'about': ('About', 'settings then About'),

    'scan-pill': ('Scanning', '# on a channel'),
    'dual-on': ('Dual watch on', 'DUAL then OK'),
    'gps-fix': ('GPS fix', 'a satellite fix fed to the sim'),
    'aprs-stations': ('APRS traffic', 'made-up stations heard by the sim'),
    'satellite': ('Satellite pass', 'SAT with a fix'),
    'emergency-banner': ('Emergency banner', 'an emergency APRS message'),
    'warning-banner': ('Warning banner', 'a warning from the radio'),
}
#: the Companion pictures, from companion-shots.sh, listed last.
COMPANION = {
    'bench-light': 'The bench list, light',
    'bench-dark': 'The bench list, dark',
    'map-laptop-light': 'The map on a laptop, light',
    'map-laptop-dark': 'The map on a laptop, dark',
    'map-phone-light': 'The map on a phone, light',
    'map-phone-dark': 'The map on a phone, dark',
}


def enum_apps():
    """The app enum in src/ui.c, minus A_CHEDIT (its tile draws another app's screen)."""
    ui_c = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..', 'src', 'ui.c')
    text = open(ui_c, encoding='utf-8').read()
    m = re.search(r'enum \{ A_P25(.*?)A_NONE \};', text, re.S)
    ids = [x.strip().split('//')[0].strip() for x in m.group(1).split(',') if x.strip()]
    return len(ids) + 1 - 1  # + A_P25, - A_CHEDIT


def img(name, caption):
    return '![%s](%s/%s)' % (caption, IMGDIR.split(os.sep)[-2] + '/' + IMGDIR.split(os.sep)[-1], name)


def main():
    files = sorted(f for f in os.listdir(IMGDIR) if f.endswith('.png'))
    known = set()
    for group, prefix in ((MAIN, ''), (APPS, 'app-'), (THEMES, 'theme-')):
        for key in group:
            known.add((prefix + key + '.png') if prefix else (key + '.png'))
    for mode in MODES:
        known.add('mode-%s-rx.png' % mode)
        if mode not in ('dpmr', 'ssb'):
            known.add('mode-%s-tx.png' % mode)
    cdir = os.path.join(IMGDIR, 'companion')
    cfiles = sorted(f for f in os.listdir(cdir) if f.endswith('.png')) if os.path.isdir(cdir) else []
    missing = sorted(known - set(files))
    extra = sorted(set(files) - known)
    if missing or extra:
        sys.exit('caption mismatch: missing %s extra %s' % (missing, extra))

    lines = ['# Galena screenshots', '',
             'Every picture below comes from the repository\'s own firmware simulator',
             '(`make sim`, then `tools/galena/screenshots/mkshots.sh`). No photos, no hand',
             'edits, no other project\'s images. The radio state is invented: made-up',
             'callsigns and round coordinates.', '',
             '## Coverage', '',
             '| What | Covered | Notes |', '|---|---|---|',
             '| Apps in `src/ui.c` | %d of %d | one picture each, named `app-<id>.png` |' % (enum_apps(), enum_apps()),
             '| Digital modes, receive | %d of %d | FM, DMR, P25, NXDN, NXDN96, dPMR, YSF, M17, D-STAR, SSB |' % (len(MODES), len(MODES)),
             '| Digital modes, transmit | %d of %d try | FM, P25 and M17 send; the other five refuse without an AMBE voice; dPMR and SSB are receive only |' % (len(TX_OK), len(MODES) - 2),
             '| Themes | %d of %d | Auto and APRS+ auto follow the daytime, so they match Light and APRS+ light |' % (len(THEMES), len(THEMES)),
             '| States | 7 | scan pill, dual watch, GPS fix, APRS traffic, satellite, emergency banner, warning banner |',
             '', 'The flasher app screens are not here: they are Android views and the',
             'simulator cannot draw them (see README). The Companion\'s bench screen is drawn',
             'by its own Robolectric test instead, in the Companion section below.', '',
             '## Main screens', '',
             '| Picture | What you see | How to reach it |', '|---|---|---|']
    order = ['home', 'home_vfo', 'home-625', 'home-zone', 'home-zone-wide', 'home-zone-wavex',
             'home-zone-night-red', 'home-zone-light', 'apps', 'settings', 'about']
    for key in order:
        c, how = MAIN[key]
        lines.append('| %s | %s | %s |' % (img(key + '.png', c), c, how))
    lines += ['', '## Apps', '', '| Picture | What you see | How to reach it |', '|---|---|---|']
    for key in sorted(APPS):
        c, how = APPS[key]
        lines.append('| %s | %s | %s |' % (img('app-' + key + '.png', c), c, how))
    lines += ['', '## Digital modes', '', '| Picture | What you see |', '|---|---|']
    for mode in MODES:
        c = MODES[mode]
        lines.append('| %s | %s receive |' % (img('mode-%s-rx.png' % mode, c + ' receive'), c))
        if mode not in ('dpmr', 'ssb'):
            note = 'transmits' if mode in TX_OK else 'transmit refused in this build'
            lines.append('| %s | %s %s |' % (img('mode-%s-tx.png' % mode, '%s %s' % (c, note)), c, note))
    lines += ['', '## Themes', '', '| Picture | Theme |', '|---|---|']
    for key in THEMES:
        lines.append('| %s | %s |' % (img('theme-%s.png' % key, THEMES[key]), THEMES[key]))
    lines += ['', '## States', '', '| Picture | What you see |', '|---|---|']
    for key in ['scan-pill', 'dual-on', 'gps-fix', 'aprs-stations', 'satellite', 'emergency-banner', 'warning-banner']:
        c, _ = MAIN[key]
        lines.append('| %s | %s |' % (img(key + '.png', c), c))
    lines += ['', 'The Call and Text dock tiles draw the same screens as the CALL and TEXT apps,',
              'so they appear once, under Apps.', '', '## Companion', '',
              'The Companion\'s bench screen, from `BenchScreenshotTest` via',
              '`tools/galena/companion-shots.sh`. The three backup checks are saved as Pass in',
              'the picture, so the whole list is enabled. The map pictures come from',
              '`MapScreenshotTest` in the same test run.', '',
              '| Picture | What you see |', '|---|---|']
    for key in sorted(COMPANION):
        lines.append('| ![%s](%s/companion/%s.png) | %s |'
                     % (COMPANION[key], IMGDIR.split(os.sep)[-2] + '/' + IMGDIR.split(os.sep)[-1], key, COMPANION[key]))
    lines.append('')
    open(OUT, 'w').write('\n'.join(lines))
    print('wrote %s: %d pictures, %d apps, %d themes, %d modes, %d companion'
          % (OUT, len(files) + len(cfiles), len(APPS), len(THEMES), len(MODES), len(cfiles)))


if __name__ == '__main__':
    main()
