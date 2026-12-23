# The shared channel file

One written format for a radio's channels, so a page or a tool for either radio reads the same file. The rules are
in [`channels.mjs`](channels.mjs); this is the written form and the reasons for it.

## The file

A JSON object, UTF-8, two-space indent and a trailing newline:

```json
{
  "format": "radio-channels",
  "version": 1,
  "zones": [
    { "name": "Home", "members": ["c1", "c2"] }
  ],
  "channels": [
    {
      "id": "c1",
      "name": "Made Up A",
      "rxHz": 146940000,
      "txHz": 146340000,
      "mode": "NFM",
      "rxTone": null,
      "txTone": null,
      "power": "high",
      "scan": true,
      "squelch": 1,
      "digital": null,
      "extra": null
    }
  ]
}
```

## Fields

| Field | Meaning |
|---|---|
| `format` | Always `radio-channels`. A file with another value is refused. |
| `version` | `1`. An unknown version is refused, not guessed at. |
| `zones` | A list of `{name, members}`. A member that is not a channel id is refused. |
| `channels` | The channel list. |
| `id` | A string, unique in the file. A duplicate is refused with the id named. |
| `name` | A string. A radio may limit its length; the limit is passed in, not fixed here. |
| `rxHz` | Receive frequency in whole hertz. |
| `txHz` | Transmit frequency in whole hertz, or `null` for receive only. |
| `mode` | One of `FM`, `NFM`, `AM`, `WFM`, `USB`, `LSB`, `CW`, `DMR`, `P25`, `NXDN48`, `NXDN96`, `YSF`, `M17`, `DSTAR`. |
| `rxTone`, `txTone` | `null`, or `{"type":"ctcss","tenthsHz":1230}`, or `{"type":"dcs","code":"047","inverted":false}`. The DCS code is three octal digits kept as text so a leading zero survives. |
| `power` | `radio`, `low`, `mid` or `high`. |
| `scan` | `true` or `false`: the channel is in the scan. |
| `squelch` | A whole number. |
| `digital` | `null`, or `{colorCode, slot, talkGroup, group}` for a digital mode. |
| `extra` | Kept exactly as read. Each radio's own fields go here and are never rewritten. |

## Limits

`check(file, limits)` returns a list of `{channel, field, message}` and writes nothing. `limits` is a radio's own:
`maxName`, `maxChannels`, `maxZones`, `modes` (a list, or `null` for every mode) and `bands` (the transmit ranges it
has). The defaults allow no transmit band, so a caller must supply one.

`txAllowed(hz, bands)` is whether a frequency is inside any band, edges included. An empty or missing list allows
nothing. `US_2M_70CM` is 144 to 148 MHz and 420 to 450 MHz.

`lockTx(file, bands)` sets `txHz` to `null` on every channel outside the bands and returns one message for each,
naming the channel. It changes the file in place.

## Refusals

An unknown `format` or `version`, a duplicate `id`, a missing name, a frequency that is not a whole hertz, a mode or
power outside the list, a zone member that is not a channel, and a channel or zone count over the limit are all
refused. `parse(text)` throws with every problem named as `channel.field: message`; `check(file, limits)` returns the
same list without throwing.

Nothing is rounded, shortened or dropped silently. A frequency from CHIRP's `"146.520000"` is read with whole
numbers, so it is exactly 146520000 and never 146519999.9999.

## CHIRP CSV

`fromChirpCsv(text)` and `toChirpCsv(file)` read and write CHIRP's columns:

- `Frequency` is the receive, `Duplex` `-`, `+`, `off` or blank, `Offset` in MHz. `-` and `+` move the transmit by
  the offset; `off` transmits on the receive; a blank Duplex is a split, so the transmit is the receive plus the
  offset.
- `Tone` is `Tone` (CTCSS to send), `TSQL` (both ways), `DTCS`, `Cross` or blank. `rToneFreq` is the tone to send and
  `cToneFreq` the tone to squelch on, in tenths of Hz as a decimal (`123.0` is 1230). `88.5` in `cToneFreq` is
  CHIRP's column default, not a tone.
- `DtcsCode` is the three octal digits; `DtcsPolarity` `N` or `R` inverts the receive. A code with a blank `Tone`
  column is CHIRP's default and is not a tone.
- `Mode` maps to the file's modes (`DN` is DMR).
- Quoted commas, Windows line ends and a byte order mark are read; the writer emits Windows line ends.

## Who may use it

MIT. See [the license](../LICENSE). The tests use invented channels only; no real callsign, repeater or host.
