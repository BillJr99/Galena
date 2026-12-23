// A stand-in for navigator.serial: one cable, a WaveX radio in PC-link mode on the other end, and the one rule of
// Windows that matters here: a port that is open somewhere can't be opened again (open() rejects with NetworkError).
(() => {
  window.__focused = true;
  document.hasFocus = () => window.__focused;
  const sum = b => b.reduce((a, x) => (a + x) & 255, 0);
  class FakePort extends EventTarget {
    constructor() { super(); this.readable = null; this.writable = null; this.pending = false; this.cancel = false; }
    getInfo() { return { usbVendorId: 0x1A86, usbProductId: 0x7523 }; }
    async open(o) {
      if (this.readable || this.pending) throw new DOMException("The port is already open.", "InvalidStateError");
      if (!(await window.__osOpen())) throw new DOMException("Failed to open serial port.", "NetworkError");
      this.pending = true;
      let ctl; const buf = [];
      const readable = new ReadableStream({ start: c => { ctl = c; }, cancel: () => {} });
      const answer = (cmd, p) => { const f = [0xAB, 0xCD, cmd | 0x80, p.length & 255, p.length >> 8, ...p]; f.push(sum(f.slice(2))); setTimeout(() => { try { ctl.enqueue(Uint8Array.from(f)); } catch (e) {} }, 3); };
      const writable = new WritableStream({ write: chunk => {
        for (const x of chunk) buf.push(x);
        for (;;) {
          while (buf.length && buf[0] !== 0xAB) buf.shift();
          if (buf.length < 6) return;
          if (buf[1] !== 0xCD) { buf.shift(); continue; }
          const n = buf[3] | buf[4] << 8; if (buf.length < 6 + n) return;
          const f = buf.splice(0, 6 + n), cmd = String.fromCharCode(f[2]), p = f.slice(5, 5 + n);
          if (cmd === "I") { const a = new Array(40).fill(0); [..."WAVEX DM-32 1.1.2"].forEach((c, i) => a[i] = c.charCodeAt(0)); a[24] = 2120 & 255; a[25] = 2120 >> 8; a[26] = 5; answer(f[2], a); }
          else if (cmd === "R") answer(f[2], new Array(p[2] | p[3] << 8).fill(0));
          else if (cmd === "S") answer(f[2], new Array(64).fill(0));
          else if (cmd === "N") answer(f[2], new Array(16).fill(0));
          else if (cmd === "G") answer(f[2], []);
          else answer(f[2], [1]);
        } } });
      this.pending = false;
      if (this.cancel) {	// sweep app: close() arrived while the open was pending
        this.cancel = false; try { ctl.close(); } catch (e) {}
        await window.__osClose(); return;
      }
      this.readable = readable; this.writable = writable; this._ctl = ctl;
    }
    async close() {
      if (this.pending) { this.cancel = true; await window.__osClose(); return; }	// sweep app: release the cable the pending open took
      if (!this.readable) throw new DOMException("The port is already closed.", "InvalidStateError");
      if (this.readable.locked || this.writable.locked) throw new TypeError("Cannot close when the readable or writable stream is locked");   // as Chrome: a locked side keeps the port open
      try { this._ctl.close(); } catch (e) {}
      this.readable = null; this.writable = null; await window.__osClose();
    }
    async setSignals() {}
  }
  const port = new FakePort();
  Object.defineProperty(Navigator.prototype, "serial", { configurable: true, get: () => ({ requestPort: async () => port, getPorts: async () => [port], addEventListener() {} }) });
})();
