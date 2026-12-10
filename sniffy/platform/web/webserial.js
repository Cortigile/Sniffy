// Web Serial bridge for the WebAssembly build (linked with --js-library).
//
// JavaScript owns navigator.serial; C++ (platform/web/webtransport.cpp) owns the protocol.
// Received bytes are copied into a fixed staging buffer owned by C++, then C++ is notified
// through function pointers registered once in sniffy_serial_init(). Nothing is malloc'ed
// across the boundary.
//
// Port identity: `ports[]` holds every SerialPort object seen so far. A port's index is the
// stable handle C++ uses ("web:<index>").

mergeInto(LibraryManager.library, {

  $SniffySerial: {
    ports: [],
    staging: 0,
    stagingSize: 0,
    cb: null,
    session: null,       // { port, reader, writer, readLoop, closing }
    writeChain: null,    // set in sniffy_serial_init (library objects are JSON-serialized, so no Promise here)
    pending: [],         // chunks waiting for the next flush
    pendingBytes: 0,
    flushScheduled: false,
    scanning: false,

    portOptions: function (baud, bufferSize) {
      return {
        baudRate: baud, dataBits: 8, stopBits: 1, parity: 'none',
        flowControl: 'none', bufferSize: bufferSize
      };
    },

    remember: function (port) {
      var i = SniffySerial.ports.indexOf(port);
      if (i < 0) { SniffySerial.ports.push(port); i = SniffySerial.ports.length - 1; }
      return i;
    },

    sleep: function (ms) { return new Promise(function (r) { setTimeout(r, ms); }); },

    endsWith: function (buf, tail) {
      if (buf.length < tail.length) return false;
      for (var i = 0; i < tail.length; i++) {
        if (buf[buf.length - tail.length + i] !== tail[i]) return false;
      }
      return true;
    },

    concat: function (a, b) {
      var out = new Uint8Array(a.length + b.length);
      out.set(a, 0); out.set(b, a.length);
      return out;
    },

    // Copies `bytes` into the C++ staging buffer in staging-sized pieces and calls `deliver(len)` for each.
    stage: function (bytes, deliver) {
      for (var off = 0; off < bytes.length; off += SniffySerial.stagingSize) {
        var n = Math.min(SniffySerial.stagingSize, bytes.length - off);
        HEAPU8.set(bytes.subarray(off, off + n), SniffySerial.staging);
        deliver(n);
      }
    },

    // Coalesces chunks that arrive while the main thread is busy into a single C++ notification.
    enqueue: function (chunk) {
      SniffySerial.pending.push(chunk);
      SniffySerial.pendingBytes += chunk.length;
      if (SniffySerial.flushScheduled) return;
      SniffySerial.flushScheduled = true;
      setTimeout(SniffySerial.flush, 0);
    },

    flush: function () {
      SniffySerial.flushScheduled = false;
      if (!SniffySerial.pendingBytes) return;
      var all = new Uint8Array(SniffySerial.pendingBytes), off = 0;
      for (var i = 0; i < SniffySerial.pending.length; i++) {
        all.set(SniffySerial.pending[i], off); off += SniffySerial.pending[i].length;
      }
      SniffySerial.pending = [];
      SniffySerial.pendingBytes = 0;
      SniffySerial.stage(all, function (n) { {{{ makeDynCall('vi', 'SniffySerial.cb.onData') }}}(n); });
    },

    release: async function (s) {
      try { s.reader.releaseLock(); } catch (e) {}
      try { s.writer.releaseLock(); } catch (e) {}
      try { await s.port.close(); } catch (e) {}
    },

    // Opens a port, sends the identification request and returns whatever arrives until the
    // delimiter (or a timeout). C++ validates the response.
    probe: async function (port, baud, idn, delim) {
      var received = new Uint8Array(0);
      var s = null;
      try {
        await port.open(SniffySerial.portOptions(baud, 4096));
        s = { port: port, reader: port.readable.getReader(), writer: port.writable.getWriter() };
        await SniffySerial.sleep(20); // USB-CDC settle, as on desktop
        await s.writer.write(idn);
        var timer = setTimeout(function () { s.reader.cancel().catch(function () {}); }, 300);
        for (;;) {
          var r = await s.reader.read();
          if (r.done) break;
          received = SniffySerial.concat(received, r.value);
          if (SniffySerial.endsWith(received, delim)) break;
        }
        clearTimeout(timer);
      } catch (e) {
        // busy, permission lost or no response: report "nothing"
      }
      if (s) await SniffySerial.release(s);
      return received;
    },

    readLoop: async function (s) {
      try {
        for (;;) {
          var r = await s.reader.read();
          if (r.done) break;
          if (r.value && r.value.length) SniffySerial.enqueue(r.value);
        }
      } catch (e) {
        if (!s.closing) { SniffySerial.cb.onError(); return; }
      }
      if (!s.closing) SniffySerial.cb.onError();
    }
  },

  sniffy_serial_supported__deps: ['$SniffySerial'],
  sniffy_serial_supported: function () {
    return (typeof navigator !== 'undefined' && 'serial' in navigator) ? 1 : 0;
  },

  sniffy_serial_init__deps: ['$SniffySerial'],
  sniffy_serial_init: function (staging, stagingSize, onData, onOpened, onClosed, onError, onScanPort, onScanDone) {
    SniffySerial.staging = staging;
    SniffySerial.stagingSize = stagingSize;
    SniffySerial.writeChain = Promise.resolve();
    SniffySerial.cb = {
      onData: onData,
      onOpened: function (ok) { {{{ makeDynCall('vi', 'onOpened') }}}(ok); },
      onClosed: function () { {{{ makeDynCall('v', 'onClosed') }}}(); },
      onError: function () { {{{ makeDynCall('v', 'onError') }}}(); },
      onScanPort: function (index, len) { {{{ makeDynCall('vii', 'onScanPort') }}}(index, len); },
      onScanDone: function () { {{{ makeDynCall('v', 'onScanDone') }}}(); }
    };
  },

  // requestPermission: show the browser's port chooser first. Needs a recent user gesture.
  sniffy_serial_scan__deps: ['$SniffySerial'],
  sniffy_serial_scan: function (requestPermission, baud, idnPtr, idnLen, delimPtr, delimLen) {
    var idn = HEAPU8.slice(idnPtr, idnPtr + idnLen);
    var delim = HEAPU8.slice(delimPtr, delimPtr + delimLen);
    if (SniffySerial.scanning) return;
    SniffySerial.scanning = true;
    (async function () {
      try {
        if (requestPermission) {
          try { SniffySerial.remember(await navigator.serial.requestPort()); }
          catch (e) { console.warn('Web Serial port request: ' + e.name + ': ' + e.message); }
        }
        var granted = await navigator.serial.getPorts();
        for (var i = 0; i < granted.length; i++) {
          var index = SniffySerial.remember(granted[i]);
          if (SniffySerial.session && SniffySerial.session.port === granted[i]) continue; // in use
          var response = await SniffySerial.probe(granted[i], baud, idn, delim);
          if (response.length) {
            SniffySerial.stage(response.subarray(0, SniffySerial.stagingSize), function (n) {
              SniffySerial.cb.onScanPort(index, n);
            });
          }
        }
      } catch (e) {
        console.warn('Web Serial scan failed: ' + e);
      }
      SniffySerial.scanning = false;
      SniffySerial.cb.onScanDone();
    })();
  },

  sniffy_serial_open__deps: ['$SniffySerial'],
  sniffy_serial_open: function (index, baud, bufferSize) {
    (async function () {
      var port = SniffySerial.ports[index];
      var s = null;
      try {
        if (!port) throw new Error('unknown port');
        await port.open(SniffySerial.portOptions(baud, bufferSize));
        s = { port: port, reader: port.readable.getReader(), writer: port.writable.getWriter(), closing: false };
      } catch (e) {
        console.warn('Web Serial open failed: ' + e);
      }
      // Notify C++ outside the try block: C++ may write immediately, and an exception from
      // that must not be reported as an open failure.
      if (!s) { SniffySerial.cb.onOpened(0); return; }
      SniffySerial.session = s;
      s.readLoop = SniffySerial.readLoop(s);
      SniffySerial.cb.onOpened(1);
    })();
  },

  sniffy_serial_close__deps: ['$SniffySerial'],
  sniffy_serial_close: function () {
    (async function () {
      var s = SniffySerial.session;
      SniffySerial.session = null;
      if (s) {
        s.closing = true;
        try { await s.reader.cancel(); } catch (e) {}
        try { await s.readLoop; } catch (e) {}
        await SniffySerial.release(s);
      }
      SniffySerial.pending = [];
      SniffySerial.pendingBytes = 0;
      SniffySerial.cb.onClosed();
    })();
  },

  sniffy_serial_write__deps: ['$SniffySerial'],
  sniffy_serial_write: function (ptr, len) {
    var s = SniffySerial.session;
    if (!s) return;
    var copy = HEAPU8.slice(ptr, ptr + len); // heap may move or be reused before the write runs
    SniffySerial.writeChain = SniffySerial.writeChain
      .then(function () { return s.writer.write(copy); })
      .catch(function (e) { if (!s.closing) SniffySerial.cb.onError(); });
  }
});
