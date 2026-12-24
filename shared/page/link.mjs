// SPDX-License-Identifier: MIT
// A USB serial link with timeouts, and a fake link for tests.
// Every connection is 115200 baud, 8 data bits, no parity, 1 stop bit.

export const BAUD_RATE = 115200;

export class UnplugError extends Error {
  constructor(message = "the cable was unplugged") {
    super(message);
    this.name = "UnplugError";
  }
}

export class CableError extends Error {
  constructor(message = "the USB cable may be corrupting data") {
    super(message);
    this.name = "CableError";
  }
}

export class TimeoutError extends Error {
  constructor(message = "the radio did not answer in time") {
    super(message);
    this.name = "TimeoutError";
  }
}

// A link whose reads and writes are supplied by a test.
export class FakeLink {
  constructor() {
    this.onRead = null;
    this.onWrite = null;
    this.written = [];
  }

  async read(len, timeoutMs) {
    if (this.onRead) return this.onRead(len, timeoutMs);
    return new Uint8Array(len);
  }

  async write(data) {
    this.written.push(data);
    if (this.onWrite) this.onWrite(data);
  }
}

// A real USB serial link. Reads ask for a fixed count and time out, so a
// cable that is pulled out ends the step instead of hanging the page.
export class SerialLink {
  constructor(port) {
    this.port = port;
    this.reader = null;
    this.writer = null;
    this.closed = false;
    this.onDisconnect = null;
    this.disconnectHandler = () => {
      this.closed = true;
      if (this.onDisconnect) this.onDisconnect();
    };
  }

  static async open() {
    if (typeof navigator === "undefined" || !navigator.serial) {
      throw new Error("this browser has no serial support");
    }
    const port = await navigator.serial.requestPort();
    await port.open({
      baudRate: BAUD_RATE,
      dataBits: 8,
      stopBits: 1,
      parity: "none",
    });
    const link = new SerialLink(port);
    link.reader = port.readable.getReader();
    link.writer = port.writable.getWriter();
    port.addEventListener("disconnect", link.disconnectHandler);
    return link;
  }

  async read(len, timeoutMs) {
    if (this.closed || !this.reader) throw new UnplugError();
    const out = new Uint8Array(len);
    let got = 0;
    // Bytes a read handed back beyond what this call asked for. A serial read can
    // return more than the caller wants, and those bytes belong to the next read.
    const tail = this.tail || new Uint8Array(0);
    let at = 0;
    const deadline = Date.now() + timeoutMs;
    while (got < len) {
      let value;
      if (at < tail.length) {
        value = tail.subarray(at);
      } else {
        const left = deadline - Date.now();
        if (left <= 0) throw new TimeoutError();
        let chunk;
        try {
          chunk = await this.readChunk(left);
        } catch (err) {
          if (err instanceof TimeoutError || err instanceof UnplugError) throw err;
          throw new UnplugError();
        }
        if (chunk.done) throw new UnplugError();
        value = chunk.value || new Uint8Array(0);
      }
      const take = Math.min(value.length, len - got);
      out.set(value.subarray(0, take), got);
      got += take;
      at += take;
      if (got === len && take < value.length) {
        // The caller is satisfied; the rest waits for the next read.
        this.tail = value.subarray(take);
        return out;
      }
      if (at >= tail.length && value.length === 0) {
        // A read that answers nothing at all is a cable that stopped talking.
        throw new UnplugError();
      }
    }
    this.tail = new Uint8Array(0);
    return out;
  }

  readChunk(ms) {
    let timer = null;
    let cancel = null;
    const timeout = new Promise((resolve, reject) => {
      timer = setTimeout(() => reject(new TimeoutError()), ms);
    });
    const reading = this.reader.read();
    // A read that loses the race is still running. Cancel it, and wait for the
    // cancel before the next read, so the port is not handed a second request.
    reading.catch(() => {});
    return Promise.race([reading, timeout])
      .catch((err) => {
        if (err instanceof TimeoutError) {
          cancel = Promise.resolve(this.reader.cancel()).catch(() => {});
        }
        throw err;
      })
      .finally(() => {
        clearTimeout(timer);
        if (cancel) return cancel;
      });
  }

  async write(data) {
    if (this.closed || !this.writer) throw new UnplugError();
    try {
      await this.writer.write(data);
    } catch (err) {
      throw new UnplugError();
    }
  }

  async close() {
    this.closed = true;
    try {
      if (this.reader) await this.reader.cancel();
    } catch (err) {}
    try {
      if (this.writer) this.writer.releaseLock();
    } catch (err) {}
    try {
      this.port.removeEventListener("disconnect", this.disconnectHandler);
    } catch (err) {}
    try {
      await this.port.close();
    } catch (err) {}
  }
}
