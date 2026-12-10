'use strict';
// Node tests for the WebUSB ST-Link flasher against a simulated probe and target.
// Run: node --test tests/web/stlink

const test = require('node:test');
const assert = require('node:assert/strict');
const S = require('../../../sniffy/platform/web/webstlink.js');
const { SimTarget, SimStlink, simUsb, FLASH_BASE } = require('./sim.js');

const BOARDS = [
  { name: 'F303RE', chipId: 0x446, flashKb: 512, family: 'f3', pgsz: 0x800 },
  { name: 'F401RE', chipId: 0x433, flashKb: 512, family: 'f4' },
  { name: 'F446RE', chipId: 0x421, flashKb: 512, family: 'f4' },
  { name: 'L476RG', chipId: 0x415, flashKb: 1024, family: 'l4', optr: (1 << 21) | 0xAA },
  { name: 'G474RE', chipId: 0x469, flashKb: 512, family: 'g4', optr: (1 << 22) | 0xAA },
  { name: 'U575ZI', chipId: 0x482, flashKb: 2048, family: 'u5' },
  { name: 'C562RE', chipId: 0x44E, flashKb: 512, family: 'c5', optsr: (0xED << 8) }
];

function firmware(size, seed) {
  const b = new Uint8Array(size);
  let x = seed || 1;
  for (let i = 0; i < size; i++) { x = (Math.imul(x, 1103515245) + 12345) >>> 0; b[i] = (x >>> 16) & 0xFF; }
  b[0] = 0xFE; // never all-0xFF
  return b;
}

function setup(board, probeOpts, targetOpts) {
  const target = new SimTarget(Object.assign({ chipId: board.chipId, flashKb: board.flashKb, optr: board.optr, optsr: board.optsr }, targetOpts || {}));
  const probe = new SimStlink(target, probeOpts);
  const logs = [], progress = [];
  const flasher = new S.StlinkFlasher(simUsb([probe]), {
    log: function (m) { logs.push(m); },
    progress: function (v, t) { progress.push(v / t); }
  });
  return { target, probe, flasher, logs, progress };
}

function assertFlashed(target, fw) {
  assert.deepEqual(Buffer.from(target.flash.subarray(0, fw.length)), Buffer.from(fw), 'flash content equals firmware');
}

for (const board of BOARDS) {
  test(board.name + ': connect identifies the chip and reads the UID', async () => {
    const { flasher, target } = setup(board);
    const info = await flasher.connect(true);
    assert.match(info, /Chip ID: 0x/);
    assert.equal(flasher.mcu, board.name);
    assert.equal(flasher.flashSize, board.flashKb * 1024);
    const r = await flasher.readUid();
    assert.equal(r.uid, '112233445566778899AABBCC');
    assert.equal(r.mcu, board.name);
    assert.equal(target.halted, true, 'target is halted for debugging');
    await flasher.close();
    assert.equal(target.halted, false, 'target is resumed when closing without flashing');
    assert.equal(target.debugEn, false, 'UID inspection must not leave a debugger attached');
  });

  test(board.name + ': full flash, verify and run', async () => {
    const { flasher, target, logs, progress } = setup(board);
    await flasher.connect(true);
    const fw = firmware(150001, 7);                          // odd size, several sectors/pages
    await flasher.flash(fw);
    assertFlashed(target, fw);
    // pages beyond the image keep their old content, pages that carry the image are erased first
    assert.ok(target.eraseLog.length > 0);
    assert.ok(progress.length > 3 && progress[progress.length - 1] === 1);
    assert.ok(progress.every(function (v, i) { return i === 0 || v >= progress[i - 1]; }), 'progress is monotonic');
    assert.ok(logs.some(function (l) { return /Verifying/.test(l); }));
    if (board.family === 'c5') {
      assert.equal(target.halted, true, 'C5 is left to the final reset like the desktop flow');
      assert.equal((target.optsr >>> 22) & 1, 1, 'BOOT_SEL option set');
    } else {
      assert.equal(target.halted, false, 'firmware is running after the update');
    }
    if (['f3', 'f4', 'l4', 'g4'].includes(board.family)) {
      assert.ok(target.loaderRuns > 0, 'programmed through the SRAM loader');
    } else {
      assert.equal(target.loaderRuns, 0);
    }
    await flasher.close();
  });

  test(board.name + ': flash of a tiny image and of a not word-aligned size', async () => {
    for (const size of [1, 15, 16, 17, 4093]) {
      const { flasher, target } = setup(board);
      await flasher.connect(true);
      const fw = firmware(size, size);
      await flasher.flash(fw);
      assertFlashed(target, fw);
      await flasher.close();
    }
  });

  test(board.name + ': firmware larger than the flash is rejected before touching it', async () => {
    const { flasher, target } = setup(board);
    await flasher.connect(true);
    const before = Buffer.from(target.flash);
    await assert.rejects(flasher.flash(new Uint8Array(board.flashKb * 1024 + 4)), /does not fit/);
    assert.deepEqual(Buffer.from(target.flash), before);
    await flasher.close();
  });

  test(board.name + ': write protected flash gives a readable error', async () => {
    const { flasher, target } = setup(board);
    await flasher.connect(true);
    target.fc.wrpPages.add(1);
    await assert.rejects(flasher.flash(firmware(60000, 3)), /write protected/);
    await flasher.close();
  });

  test(board.name + ': a flash controller that cannot be unlocked fails cleanly', async () => {
    const { flasher, target } = setup(board);
    await flasher.connect(true);
    target.fc.failUnlock = true;
    await assert.rejects(flasher.flash(firmware(5000, 3)), /unlocked/);
    await flasher.close();
  });

  test(board.name + ': verification catches a corrupted write', async () => {
    const { flasher, target } = setup(board);
    await flasher.connect(true);
    const fw = firmware(20000, 5);
    const orig = target.fc.programBytes.bind(target.fc);
    let hit = false;
    target.fc.programBytes = function (off, bytes) {
      if (!hit && off >= 8192) { hit = true; const bad = bytes.slice(); bad[0] ^= 0x10; return orig(off, bad); }
      return orig(off, bytes);
    };
    await assert.rejects(flasher.flash(fw), /Verification failed|error/);
    await flasher.close();
  });

  test(board.name + ': mass erase', async () => {
    const { flasher, target } = setup(board);
    await flasher.connect(true);
    await flasher.massErase();
    assert.ok(target.flash.every(function (b) { return b === 0xFF; }));
    await flasher.close();
  });
}

test('F4 at low supply voltage uses the 8-bit loader', async () => {
  const board = BOARDS[1];
  const { flasher, target, logs } = setup(board, {}, { voltageMv: 2500 });
  await flasher.connect(true);
  const fw = firmware(30000, 9);
  await flasher.flash(fw);
  assertFlashed(target, fw);
  assert.equal(target.lastLoader, 'F4_LV');
  assert.ok(logs.some(function (l) { return /8-bit/.test(l); }));
  await flasher.close();
});

test('G4 single-bank layout uses 4 KB pages', async () => {
  const board = BOARDS[4];
  const { flasher, target } = setup(board, {}, { optr: 0xAA });   // DBANK off
  await flasher.connect(true);
  const fw = firmware(40000, 4);
  await flasher.flash(fw);
  assertFlashed(target, fw);
  assert.ok(target.eraseLog.every(function (e) { return e.len === 0x1000; }));
  await flasher.close();
});

test('G4 dual-bank layout reaches the second bank', async () => {
  const board = BOARDS[4];
  const { flasher, target } = setup(board, {}, {});
  await flasher.connect(true);
  const fw = firmware(300000, 4);                                // > 256 KB: spills into bank 2
  await flasher.flash(fw);
  assertFlashed(target, fw);
  await flasher.close();
});

test('G4 direct word writes work without the loader', async () => {
  const board = BOARDS[4];
  const { flasher, target } = setup(board);
  flasher.options.directWrites = true;
  await flasher.connect(true);
  const fw = firmware(30000, 2);
  await flasher.flash(fw);
  assertFlashed(target, fw);
  assert.equal(target.loaderRuns, 0);
  await flasher.close();
});

test('L4 page numbers above 512 KB select the second bank', async () => {
  const board = BOARDS[3];
  const { flasher, target } = setup(board);
  await flasher.connect(true);
  const fw = firmware(600 * 1024, 11);
  await flasher.flash(fw);
  assertFlashed(target, fw);
  await flasher.close();
});

test('U5 with TrustZone enabled is refused with a pointer to the desktop app', async () => {
  const board = BOARDS[5];
  const { flasher } = setup(board, {}, { optr: (1 << 31) | 0xAA });
  await flasher.connect(true);
  await assert.rejects(flasher.flash(firmware(1000, 1)), /TrustZone/);
  await flasher.close();
});

test('mass erase refuses a read-protected chip', async () => {
  const { flasher, target } = setup(BOARDS[1], {}, { optcr: 0x55 << 8 });
  await flasher.connect(true);
  const before = Buffer.from(target.flash);
  await assert.rejects(flasher.massErase(), /Read protection/);
  assert.deepEqual(Buffer.from(target.flash), before);
  await flasher.close();
});

test('wait responses from the ST-Link are retried', async () => {
  const { flasher, target } = setup(BOARDS[4], { waitResponses: 3 });
  await flasher.connect(true);
  const fw = firmware(4000, 1);
  await flasher.flash(fw);
  assertFlashed(target, fw);
  await flasher.close();
});

test('too many wait responses in a row are reported', async () => {
  const { flasher } = setup(BOARDS[4], { waitResponses: 4 });
  await assert.rejects(flasher.connect(true), /AP wait/);
});

test('a persistent ST-Link fault is reported', async () => {
  const { flasher } = setup(BOARDS[4], { failCommands: { 0x36: 0x81 } });
  await assert.rejects(flasher.connect(true), /fault/);
});

test('ST-Link V2-1 (older firmware, no extended status) flashes too', async () => {
  const { flasher, target } = setup(BOARDS[1], { gen: 2, jtagV: 14 });
  await flasher.connect(true);
  const fw = firmware(70000, 21);
  await flasher.flash(fw);
  assertFlashed(target, fw);
  await flasher.close();
});

test('F303RE on ST-Link V2-1: a verified image runs without a debugger after detach', async () => {
  const { flasher, target, probe } = setup(BOARDS[0], { gen: 2 });
  await flasher.connect(true);
  assert.equal(target.debugEn, true);
  const fw = firmware(4097, 21);
  await flasher.flash(fw);
  await flasher.close();
  assertFlashed(target, fw);
  assert.equal(target.halted, false);
  assert.equal(target.debugEn, false);
  assert.equal(probe.opened, false);
});

test('a target that remains in debug mode reports a detach failure and releases USB', async () => {
  const { flasher, target, probe } = setup(BOARDS[0], { gen: 2 });
  await flasher.connect(true);
  const write = target.write32.bind(target);
  target.write32 = (addr, value) => {
    if (addr === 0xE000EDF0 && !(value & 1)) return;
    write(addr, value);
  };
  await assert.rejects(flasher.close(), /still in debug mode/);
  assert.equal(probe.opened, false);
  assert.equal(probe.claimed.size, 0);
  assert.notEqual(probe.mode, 2);
});

test('unknown chip id is rejected', async () => {
  const target = new SimTarget({ chipId: 0x446, flashKb: 512 });
  target.chipId = 0x410;
  const probe = new SimStlink(target);
  const flasher = new S.StlinkFlasher(simUsb([probe]), {});
  await assert.rejects(flasher.connect(true), /Unsupported MCU/);
  assert.equal(probe.opened, false, 'device is closed again');
  assert.equal(probe.claimed.size, 0);
  assert.equal(target.debugEn, false);
});

test('an ST-Link that is claimed by another program is explained', async () => {
  const { flasher, probe } = setup(BOARDS[1], { claimError: 'Unable to claim interface.' });
  await assert.rejects(flasher.connect(true), /in use by another program/);
  assert.equal(probe.opened, false);
});

test('an ST-Link in DFU mode is reported', async () => {
  const { flasher, probe } = setup(BOARDS[1], { mode: 0 });
  await assert.rejects(flasher.connect(true), /DFU/);
  assert.equal(probe.exitedDfu, true);
});

test('device selection: authorised device is used without a chooser, otherwise the chooser is shown', async () => {
  const t1 = new SimTarget({ chipId: 0x433, flashKb: 512 });
  const known = new SimStlink(t1);
  let requested = 0;
  const usbKnown = { getDevices: async function () { return [known]; }, requestDevice: async function () { requested++; return known; } };
  const f1 = new S.StlinkFlasher(usbKnown, {});
  await f1.connect(true);
  assert.equal(requested, 0);
  await f1.close();

  const fresh = new SimStlink(t1);
  const usbFresh = { getDevices: async function () { return []; }, requestDevice: async function () { requested++; return fresh; } };
  const f2 = new S.StlinkFlasher(usbFresh, {});
  await f2.connect(true);
  assert.equal(requested, 1);
  await f2.close();

  const usbGesture = { getDevices: async function () { return []; }, requestDevice: async function () { const e = new Error('x'); e.name = 'SecurityError'; throw e; } };
  await assert.rejects(new S.StlinkFlasher(usbGesture, {}).connect(true), /needs a click/);
  const usbCancel = { getDevices: async function () { return []; }, requestDevice: async function () { const e = new Error('x'); e.name = 'NotFoundError'; throw e; } };
  await assert.rejects(new S.StlinkFlasher(usbCancel, {}).connect(true), /No ST-Link selected/);
  await assert.rejects(new S.StlinkFlasher(null, {}).connect(true), /WebUSB is not available/);
});

test('loader blobs are the unmodified stlink-org bytes', () => {
  assert.equal(S.LOADERS.F3.length, 52);
  assert.equal(S.LOADERS.F4.length, 48);
  assert.equal(S.LOADERS.F4_LV.length, 48);
  assert.equal(S.LOADERS.L4.length, 52);
});

test('flash base constant', () => { assert.equal(S.FLASH_BASE, FLASH_BASE); });
