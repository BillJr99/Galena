# Galena screenshots

Every picture below comes from the repository's own firmware simulator
(`make sim`, then `tools/galena/screenshots/mkshots.sh`). No photos, no hand
edits, no other project's images. The radio state is invented: made-up
callsigns and round coordinates.

## Coverage

| What | Covered | Notes |
|---|---|---|
| Apps in `src/ui.c` | 52 of 52 | one picture each, named `app-<id>.png` |
| Digital modes, receive | 10 of 10 | FM, DMR, P25, NXDN, NXDN96, dPMR, YSF, M17, D-STAR, SSB |
| Digital modes, transmit | 3 of 8 try | FM, P25 and M17 send; the other five refuse without an AMBE voice; dPMR and SSB are receive only |
| Themes | 18 of 18 | Auto and APRS+ auto follow the daytime, so they match Light and APRS+ light |
| States | 7 | scan pill, dual watch, GPS fix, APRS traffic, satellite, emergency banner, warning banner |

The flasher app screens are not here: they are Android views and the
simulator cannot draw them (see README). The Companion's bench screen is drawn
by its own Robolectric test instead, in the Companion section below.

## Main screens

| Picture | What you see | How to reach it |
|---|---|---|
| ![Home, channel mode](docs/screenshots/home.png) | Home, channel mode | the home screen |
| ![Home, VFO mode](docs/screenshots/home_vfo.png) | Home, VFO mode | SK1 from home |
| ![Home on a 6.25 kHz channel, its 10 Hz digits shown](docs/screenshots/home-625.png) | Home on a 6.25 kHz channel, its 10 Hz digits shown | tune the VFO to 446.10625 |
| ![Home with Settings > Display & sound > Zone name On over a channel](docs/screenshots/home-zone.png) | Home with Settings > Display & sound > Zone name On over a channel | tune a channel and turn Zone name on |
| ![The same with the widest built-in zone name (Memories)](docs/screenshots/home-zone-wide.png) | The same with the widest built-in zone name (Memories) | select the Memories zone and turn Zone name on |
| ![Zone name on Home, WaveX theme](docs/screenshots/home-zone-wavex.png) | Zone name on Home, WaveX theme | the same with theme WaveX |
| ![Zone name on Home, night red theme](docs/screenshots/home-zone-night-red.png) | Zone name on Home, night red theme | the same with theme Night red |
| ![Zone name on Home, light theme](docs/screenshots/home-zone-light.png) | Zone name on Home, light theme | the same with theme Light |
| ![Apps grid](docs/screenshots/apps.png) | Apps grid | OK from home |
| ![Settings](docs/screenshots/settings.png) | Settings | OK then SETUP |
| ![About](docs/screenshots/about.png) | About | settings then About |

## Apps

| Picture | What you see | How to reach it |
|---|---|---|
| ![AIS stations and messages](docs/screenshots/app-a-ais.png) | AIS stations and messages | TOOLS then Ships AIS |
| ![APRS stations and messages](docs/screenshots/app-a-aprs.png) | APRS stations and messages | OK then APRS |
| ![Call screen](docs/screenshots/app-a-call.png) | Call screen | the CALL dock tile |
| ![CB radio](docs/screenshots/app-a-cb.png) | CB radio | OK then CB |
| ![Channel list](docs/screenshots/app-a-channels.png) | Channel list | OK then CHANNELS |
| ![DMR chats](docs/screenshots/app-a-chats.png) | DMR chats | MESSAGES then Chats |
| ![Clock and timer](docs/screenshots/app-a-clock.png) | Clock and timer | OK then CLOCK |
| ![Clone radio](docs/screenshots/app-a-clone.png) | Clone radio | TOOLS then Clone to radio |
| ![Contacts list](docs/screenshots/app-a-contacts.png) | Contacts list | OK then CONTACTS |
| ![DMR check](docs/screenshots/app-a-dmrchk.png) | DMR check | DIGITAL then DMR check |
| ![DTMF keypad](docs/screenshots/app-a-dtmf.png) | DTMF keypad | TOOLS then DTMF dialer |
| ![Dual watch](docs/screenshots/app-a-dual.png) | Dual watch | OK then DUAL |
| ![Digital voice view](docs/screenshots/app-a-dv.png) | Digital voice view | OK then DIGITAL |
| ![Frequency counter](docs/screenshots/app-a-fcount.png) | Frequency counter | TOOLS then Freq counter |
| ![Find a station](docs/screenshots/app-a-find.png) | Find a station | TOOLS then Find channel |
| ![Broadcast FM radio](docs/screenshots/app-a-fm.png) | Broadcast FM radio | OK then FM |
| ![Games](docs/screenshots/app-a-game.png) | Games | OK then GAMES |
| ![GPS status and position](docs/screenshots/app-a-gps.png) | GPS status and position | OK then GPS |
| ![Reflectors](docs/screenshots/app-a-gw.png) | Reflectors | DIGITAL then Reflectors |
| ![Fox hunt](docs/screenshots/app-a-hunt.png) | Fox hunt | OK then HUNT |
| ![Inbox](docs/screenshots/app-a-inbox.png) | Inbox | the message inbox |
| ![Key test](docs/screenshots/app-a-keytest.png) | Key test | the simulator only; no menu reaches it |
| ![Backlight settings](docs/screenshots/app-a-light.png) | Backlight settings | the LIGHT tile |
| ![Morse practice](docs/screenshots/app-a-morse.png) | Morse practice | TOOLS then Morse |
| ![Message inbox](docs/screenshots/app-a-msgs.png) | Message inbox | OK then MESSAGES |
| ![Network settings](docs/screenshots/app-a-net.png) | Network settings | TOOLS then Network |
| ![Number entry](docs/screenshots/app-a-nument.png) | Number entry | a screen that asks for a number |
| ![P25 digital voice](docs/screenshots/app-a-p25.png) | P25 digital voice | OK then the P25 tile |
| ![Pager messages](docs/screenshots/app-a-pager.png) | Pager messages | OK then PAGER |
| ![Radio check](docs/screenshots/app-a-radiochk.png) | Radio check | TOOLS then Radio check |
| ![Recent calls](docs/screenshots/app-a-recent.png) | Recent calls | OK then RECENT |
| ![Reference data](docs/screenshots/app-a-ref.png) | Reference data | TOOLS then Reference |
| ![Repeater settings](docs/screenshots/app-a-repeat.png) | Repeater settings | OK then REPEAT |
| ![S-meter graph](docs/screenshots/app-a-rssi.png) | S-meter graph | TOOLS then Signal graph |
| ![Satellite passes](docs/screenshots/app-a-sat.png) | Satellite passes | OK then SAT |
| ![Scan settings](docs/screenshots/app-a-scan.png) | Scan settings | OK then SCAN |
| ![Spectrum scope](docs/screenshots/app-a-scope.png) | Spectrum scope | OK then SCOPE |
| ![Signal report](docs/screenshots/app-a-signals.png) | Signal report | OK then SIGNALS |
| ![S-meter](docs/screenshots/app-a-smeter.png) | S-meter | TOOLS then S-meter |
| ![SSDV images](docs/screenshots/app-a-ssdv.png) | SSDV images | TOOLS then SSDV images |
| ![SSTV pictures](docs/screenshots/app-a-sstv.png) | SSTV pictures | OK then SSTV |
| ![TETRA receive](docs/screenshots/app-a-tetra.png) | TETRA receive | TOOLS then TETRA receive |
| ![Text messages](docs/screenshots/app-a-text.png) | Text messages | OK then TEXT |
| ![Tone scan](docs/screenshots/app-a-tone.png) | Tone scan | TOOLS then Tone scan |
| ![Tools menu](docs/screenshots/app-a-tools.png) | Tools menu | OK then TOOLS |
| ![Tracker app](docs/screenshots/app-a-trackapp.png) | Tracker app | TOOLS then GPS track |
| ![VOR navigation](docs/screenshots/app-a-vor.png) | VOR navigation | TOOLS then VOR ident |
| ![Waypoints](docs/screenshots/app-a-waypt.png) | Waypoints | TOOLS then Waypoints |
| ![Weather alerts](docs/screenshots/app-a-weather.png) | Weather alerts | OK then WEATHER |
| ![WIRES-X](docs/screenshots/app-a-wiresx.png) | WIRES-X | DIGITAL then WIRES-X |
| ![Weather alert](docs/screenshots/app-a-wxalert.png) | Weather alert | a NOAA alert sounds |
| ![Zone list](docs/screenshots/app-a-zones.png) | Zone list | OK then ZONES |
| ![The radio's clock](docs/screenshots/app-clock-rtc.png) | The radio's clock | CLOCK then Up |

## Digital modes

| Picture | What you see |
|---|---|
| ![FM receive](docs/screenshots/mode-fm-rx.png) | FM receive |
| ![FM transmits](docs/screenshots/mode-fm-tx.png) | FM transmits |
| ![DMR receive](docs/screenshots/mode-dmr-rx.png) | DMR receive |
| ![DMR transmit refused in this build](docs/screenshots/mode-dmr-tx.png) | DMR transmit refused in this build |
| ![P25 receive](docs/screenshots/mode-p25-rx.png) | P25 receive |
| ![P25 transmits](docs/screenshots/mode-p25-tx.png) | P25 transmits |
| ![NXDN 4800 receive](docs/screenshots/mode-nxdn-rx.png) | NXDN 4800 receive |
| ![NXDN 4800 transmit refused in this build](docs/screenshots/mode-nxdn-tx.png) | NXDN 4800 transmit refused in this build |
| ![NXDN 9600 receive](docs/screenshots/mode-nxdn96-rx.png) | NXDN 9600 receive |
| ![NXDN 9600 transmit refused in this build](docs/screenshots/mode-nxdn96-tx.png) | NXDN 9600 transmit refused in this build |
| ![dPMR receive](docs/screenshots/mode-dpmr-rx.png) | dPMR receive |
| ![YSF receive](docs/screenshots/mode-ysf-rx.png) | YSF receive |
| ![YSF transmit refused in this build](docs/screenshots/mode-ysf-tx.png) | YSF transmit refused in this build |
| ![M17 receive](docs/screenshots/mode-m17-rx.png) | M17 receive |
| ![M17 transmits](docs/screenshots/mode-m17-tx.png) | M17 transmits |
| ![D-STAR receive](docs/screenshots/mode-dstar-rx.png) | D-STAR receive |
| ![D-STAR transmit refused in this build](docs/screenshots/mode-dstar-tx.png) | D-STAR transmit refused in this build |
| ![SSB receive](docs/screenshots/mode-ssb-rx.png) | SSB receive |

## Themes

| Picture | Theme |
|---|---|
| ![WaveX](docs/screenshots/theme-wavex.png) | WaveX |
| ![Night red](docs/screenshots/theme-night-red.png) | Night red |
| ![Black and orange](docs/screenshots/theme-black-orange.png) | Black and orange |
| ![Light](docs/screenshots/theme-light.png) | Light |
| ![Deep sea](docs/screenshots/theme-deep-sea.png) | Deep sea |
| ![Graphite](docs/screenshots/theme-graphite.png) | Graphite |
| ![Contrast](docs/screenshots/theme-contrast.png) | Contrast |
| ![Pink](docs/screenshots/theme-pink.png) | Pink |
| ![Auto (daytime: light)](docs/screenshots/theme-auto.png) | Auto (daytime: light) |
| ![Green](docs/screenshots/theme-green.png) | Green |
| ![APRS+ auto (daytime: light)](docs/screenshots/theme-aprs-auto.png) | APRS+ auto (daytime: light) |
| ![APRS+ light](docs/screenshots/theme-aprs-light.png) | APRS+ light |
| ![APRS+ dark](docs/screenshots/theme-aprs-dark.png) | APRS+ dark |
| ![APRS+ amber](docs/screenshots/theme-aprs-amber.png) | APRS+ amber |
| ![APRS+ red](docs/screenshots/theme-aprs-red.png) | APRS+ red |
| ![APRS+ green](docs/screenshots/theme-aprs-green.png) | APRS+ green |
| ![APRS+ blue](docs/screenshots/theme-aprs-blue.png) | APRS+ blue |
| ![Outdoor](docs/screenshots/theme-outdoor.png) | Outdoor |

## States

| Picture | What you see |
|---|---|
| ![Scanning](docs/screenshots/scan-pill.png) | Scanning |
| ![Dual watch on](docs/screenshots/dual-on.png) | Dual watch on |
| ![GPS fix](docs/screenshots/gps-fix.png) | GPS fix |
| ![APRS traffic](docs/screenshots/aprs-stations.png) | APRS traffic |
| ![Satellite pass](docs/screenshots/satellite.png) | Satellite pass |
| ![Emergency banner](docs/screenshots/emergency-banner.png) | Emergency banner |
| ![Warning banner](docs/screenshots/warning-banner.png) | Warning banner |

The Call and Text dock tiles draw the same screens as the CALL and TEXT apps,
so they appear once, under Apps.

## Companion

The Companion's bench screen, from `BenchScreenshotTest` via
`tools/galena/companion-shots.sh`. The three backup checks are saved as Pass in
the picture, so the whole list is enabled. The map pictures come from
`MapScreenshotTest` in the same test run.

| Picture | What you see |
|---|---|
| ![The bench list, dark](docs/screenshots/companion/bench-dark.png) | The bench list, dark |
| ![The bench list, light](docs/screenshots/companion/bench-light.png) | The bench list, light |
| ![The map on a laptop, dark](docs/screenshots/companion/map-laptop-dark.png) | The map on a laptop, dark |
| ![The map on a laptop, light](docs/screenshots/companion/map-laptop-light.png) | The map on a laptop, light |
| ![The map on a phone, dark](docs/screenshots/companion/map-phone-dark.png) | The map on a phone, dark |
| ![The map on a phone, light](docs/screenshots/companion/map-phone-light.png) | The map on a phone, light |
