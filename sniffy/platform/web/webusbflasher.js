// WebUSB ST-Link bridge for the WebAssembly build (linked with --js-library).
//
// The ST-Link protocol and the flash algorithms live in platform/web/webstlink.js (linked with
// --pre-js, exposes globalThis.SniffyStlink). This file only connects that module to C++
// (platform/web/webusbflasher.cpp): requests come in as plain calls, results go back through a
// single event callback. Text travels through a fixed staging buffer owned by C++.
//
// Event types (keep in sync with webusbflasher.cpp):
//   0 log(len)  1 progress(value,total)  2 connected(len)  3 connectFailed(len)
//   4 uid(len: "<uid>\n<mcu>")  5 uidError(len)  6 finished(ok,len)  7 disconnected

mergeInto(LibraryManager.library, {

  $SniffyUsbFlasher: {
    staging: 0,
    stagingSize: 0,
    onEvent: 0,
    flasher: null,

    emit: function (type, a, b) {
      {{{ makeDynCall('viii', 'SniffyUsbFlasher.onEvent') }}}(type, a, b);
    },

    // Copies a string into the staging buffer and returns its UTF-8 length.
    text: function (value) {
      var bytes = new TextEncoder().encode(String(value));
      var n = Math.min(bytes.length, SniffyUsbFlasher.stagingSize);
      HEAPU8.set(bytes.subarray(0, n), SniffyUsbFlasher.staging);
      return n;
    },

    message: function (e) {
      return (e && e.message) ? e.message : String(e);
    },

    create: function () {
      var F = SniffyUsbFlasher;
      F.flasher = new SniffyStlink.StlinkFlasher(navigator.usb, {
        log: function (msg) { F.emit(0, F.text(msg), 0); },
        progress: function (value, total) { F.emit(1, value, total); }
      });
      return F.flasher;
    }
  },

  sniffy_stlink_supported__deps: ['$SniffyUsbFlasher'],
  sniffy_stlink_supported: function () {
    return (typeof SniffyStlink !== 'undefined' && SniffyStlink.isSupported()) ? 1 : 0;
  },

  sniffy_stlink_init__deps: ['$SniffyUsbFlasher'],
  sniffy_stlink_init: function (staging, stagingSize, onEvent) {
    SniffyUsbFlasher.staging = staging;
    SniffyUsbFlasher.stagingSize = stagingSize;
    SniffyUsbFlasher.onEvent = onEvent;
  },

  // Needs a recent user gesture the first time (browser device chooser); the call chain from the
  // button click to here is synchronous, so the activation is still valid.
  sniffy_stlink_connect__deps: ['$SniffyUsbFlasher'],
  sniffy_stlink_connect: function () {
    var F = SniffyUsbFlasher;
    (async function () {
      var info = null, error = null;
      try {
        if (F.flasher) { await F.flasher.close(); }
        info = await F.create().connect(true);
      } catch (e) {
        error = F.message(e);
        F.flasher = null;
      }
      // Notify outside the try block: handlers run arbitrary C++ and must not be reported as USB errors.
      if (error !== null) F.emit(3, F.text(error), 0);
      else F.emit(2, F.text(info), 0);
    })();
  },

  sniffy_stlink_read_uid__deps: ['$SniffyUsbFlasher'],
  sniffy_stlink_read_uid: function () {
    var F = SniffyUsbFlasher;
    (async function () {
      var result = null, error = null;
      try { result = await F.flasher.readUid(); } catch (e) { error = F.message(e); }
      if (error !== null) F.emit(5, F.text(error), 0);
      else F.emit(4, F.text(result.uid + '\n' + result.mcu), 0);
    })();
  },

  sniffy_stlink_flash__deps: ['$SniffyUsbFlasher'],
  sniffy_stlink_flash: function (ptr, len) {
    var F = SniffyUsbFlasher;
    var image = HEAPU8.slice(ptr, ptr + len); // the C++ buffer is gone once this call returns
    (async function () {
      var error = null;
      try {
        await F.flasher.flash(image);
        await F.flasher.close();
      } catch (e) { error = F.message(e); }
      if (error !== null) F.emit(6, 0, F.text(error));
      else F.emit(6, 1, F.text('Firmware flashed successfully'));
    })();
  },

  sniffy_stlink_erase__deps: ['$SniffyUsbFlasher'],
  sniffy_stlink_erase: function () {
    var F = SniffyUsbFlasher;
    (async function () {
      var error = null;
      try {
        await F.flasher.massErase();
        await F.flasher.close();
      } catch (e) { error = F.message(e); }
      if (error !== null) F.emit(6, 0, F.text(error));
      else F.emit(6, 1, F.text('Mass Erase successful.'));
    })();
  },

  sniffy_stlink_disconnect__deps: ['$SniffyUsbFlasher'],
  sniffy_stlink_disconnect: function () {
    var F = SniffyUsbFlasher;
    (async function () {
      var flasher = F.flasher;
      F.flasher = null;
      if (flasher) {
        try { await flasher.close(); } catch (e) { F.emit(0, F.text('ST-Link detach failed: ' + F.message(e)), 0); }
      }
      F.emit(7, 0, 0);
    })();
  }
});
