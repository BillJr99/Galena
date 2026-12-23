# Shared radio page shell

MIT licensed. This folder holds the parts of a radio page that do not belong
to any one radio: the connect button, the practice radio, the progress bar,
the log, the backup description and the write lock.

## Files

- `link.mjs` opens a USB serial port at 115200 baud, 8 data bits, no parity
  and 1 stop bit. Every read has a timeout. `FakeLink` stands in for the port
  in tests.
- `backup.mjs` builds a backup description, version 1, and checks it.
- `session.mjs` runs the steps in order and holds the write lock.
- `shell.html`, `shell.mjs` and `shell.css` are the page.
- `*.test.mjs` are the tests.

## How an adapter plugs in

An adapter is a plain object with five methods. The shell never asks which
radio it is talking to.

```js
const adapter = {
  async identify(link) {
    // Talk to the radio over the link. Return { radio, firmware }.
  },
  async backup(link, progress) {
    // Read the parts. Read the first block twice and stop with CableError
    // when the two differ. Return { description, parts }.
  },
  async write(link, data, progress) {
    // Send the bytes.
  },
  async verify(link, data, progress) {
    // Read the bytes back. Return true only when they match.
  },
  practiceLink() {
    // Return a link that behaves like the radio without a cable.
  },
};
```

`progress` is a function that takes a fraction from 0 to 1. The adapter calls
it as it reads or writes.

`link` has `read(len, timeoutMs)` and `write(data)`. `read` returns a
`Uint8Array` of exactly `len` bytes, or throws `UnplugError` when the cable
is gone and `TimeoutError` when the radio is silent.

## The backup description

```json
{
  "format": "radio-backup",
  "version": 1,
  "radio": "the radio name",
  "firmware": "the firmware version",
  "savedAt": "an ISO date",
  "parts": [
    { "name": "block0.bin", "bytes": 64, "sha256": "lower case hex" }
  ]
}
```

The parts are the raw files. A missing, short or changed part is refused by
the check.

## The write lock

`session.write(data)` throws until the session has identified a radio and
checked a backup of that same radio. Identifying again, or a failed check,
locks it again. After a write, `verify` always runs. A mismatch is reported
as a failure, never as finished.

## Running the tests

```sh
node --test shared/page/
```
