// Web Serial simulator of a Sniffy board, for testing the WebAssembly build without hardware.
//
// Inject BEFORE the app loads (Playwright: page.addInitScript, or paste into a snippet that runs
// before sniffy.html's scripts). It replaces navigator.serial with one fake port that:
//   - answers "IDN?;" with "SYST<name>" + CA FE FA DE (the real handshake),
//   - records every open() option set and every host write in window.__serialLog,
//   - lets tests push bytes to the host: window.__fakePort.emit(Uint8Array).
(() => {
  const DELIM = new Uint8Array([0xCA, 0xFE, 0xFA, 0xDE]);
  const enc = new TextEncoder();
  const dec = new TextDecoder('latin1');
  const log = (window.__serialLog = []);

  class FakePort {
    constructor(deviceName) {
      this.deviceName = deviceName;
      this.readable = null;
      this.writable = null;
      this._controller = null;
    }
    getInfo() { return { usbVendorId: 0x0483, usbProductId: 0x374b }; }
    async open(options) {
      log.push({ ev: 'open', options });
      this.readable = new ReadableStream({
        start: (c) => { this._controller = c; },
        cancel: () => { this._controller = null; }
      });
      this.writable = new WritableStream({ write: (chunk) => this._onHostWrite(chunk) });
    }
    async close() {
      log.push({ ev: 'close' });
      this.readable = null;
      this.writable = null;
      this._controller = null;
    }
    emit(bytes) { if (this._controller) this._controller.enqueue(bytes); }
    _onHostWrite(chunk) {
      log.push({ ev: 'write', text: dec.decode(chunk), bytes: Array.from(chunk) });
      if (dec.decode(chunk).startsWith('IDN?')) {
        const name = enc.encode(this.deviceName);
        const reply = new Uint8Array(4 + name.length + DELIM.length);
        reply.set(enc.encode('SYST'), 0);
        reply.set(name, 4);
        reply.set(DELIM, 4 + name.length);
        // Fragment the reply, as USB-CDC does on a real link.
        const mid = Math.floor(reply.length / 2);
        setTimeout(() => this.emit(reply.subarray(0, mid)), 5);
        setTimeout(() => this.emit(reply.subarray(mid)), 15);
      }
    }
  }

  const port = new FakePort('Nucleo-F303RE-Sniffy');
  window.__fakePort = port;
  Object.defineProperty(navigator, 'serial', {
    configurable: true,
    value: {
      getPorts: async () => [port],
      requestPort: async () => port
    }
  });
})();
