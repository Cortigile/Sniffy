// Fake navigator.usb with one simulated ST-Link V3 + Nucleo-G474RE for testing the browser
// flashing path without hardware (the counterpart of mock-serial.js).
//
// Inject BEFORE the app loads, together with the simulator, e.g. from Playwright:
//   await page.addInitScript({ content: '(function(){' + fs.readFileSync('tests/web/stlink/sim.js', 'utf8') + '})();' });
//   await page.addInitScript({ path: 'spikes/wasm-webusb/mock-usb.js' });
//
// The simulator resolves the app's SniffyStlink module lazily, so injection order versus
// sniffy.js does not matter. Inspect the result through window.__mockUsb:
//   { target, probe }   target.flash = simulated flash array, target.eraseLog / programLog
(function () {
  var params = new URLSearchParams(location.search);
  var chipId = parseInt(params.get('mockchip') || '469', 16);   // hex DBGMCU id, default G474
  var flashKb = parseInt(params.get('mockflash') || '512', 10);
  var made = null;

  function make() {
    if (made) return made;
    var chip = SniffySim; // eslint-disable-line no-undef
    var optr = (chipId === 0x469) ? ((1 << 22) | 0xAA) : (chipId === 0x415 ? ((1 << 21) | 0xAA) : 0xAA);
    var target = new chip.SimTarget({ chipId: chipId, flashKb: flashKb, optr: optr });
    var probe = new chip.SimStlink(target, { gen: 3 });
    made = { target: target, probe: probe };
    window.__mockUsb = made;
    return made;
  }

  Object.defineProperty(navigator, 'usb', {
    configurable: true,
    value: {
      getDevices: async function () { return [make().probe]; },
      requestDevice: async function () { return make().probe; }
    }
  });
})();
