// ST-Link over WebUSB: protocol layer, STM32 detection and flash programming.
//
// Used by the WebAssembly build (linked with --pre-js, exposes globalThis.SniffyStlink) and by the
// Node test harness (tests/web/stlink/, require()d). The USB layer talks to an object that behaves
// like a WebUSB USBDevice, so tests can inject a simulated ST-Link.
//
// The command set and the flash sequences follow the open-source stlink project
// (https://github.com/stlink-org/stlink, BSD-3-Clause, already part of Sniffy's third-party
// notices): usb.c / stlink_hw.c for the protocol, common_flash.c / flash_loader.c for programming.
// The Thumb flash loader blobs below are copied from flash_loader.c unchanged.
//
// Supported targets are the Nucleo boards Sniffy ships firmware for: F303RE, F401RE, F446RE,
// L476RG, G474RE, U575ZI, C562RE. Anything else is rejected with a clear message.

(function (root) {
  'use strict';

  // ---------------------------------------------------------------------------------------------
  // Constants
  // ---------------------------------------------------------------------------------------------

  const VID_ST = 0x0483;
  // PID -> USB endpoint layout fallback {req, rep, trace} (endpoint numbers) used when the interface
  // descriptor cannot be inspected. Taken from stlink_hw.c.
  const STLINK_PIDS = {
    0x3748: { name: 'ST-Link/V2', gen: 2, req: 2, rep: 1, trace: 3 },
    0x374a: { name: 'ST-Link/V2-1', gen: 2, req: 1, rep: 1, trace: 2 },
    0x374b: { name: 'ST-Link/V2-1', gen: 2, req: 1, rep: 1, trace: 2 },
    0x3752: { name: 'ST-Link/V2-1', gen: 2, req: 1, rep: 1, trace: 2 },
    0x374d: { name: 'STLINK-V3 (loader)', gen: 3, req: 1, rep: 1, trace: 2 },
    0x374e: { name: 'STLINK-V3', gen: 3, req: 1, rep: 1, trace: 2 },
    0x374f: { name: 'STLINK-V3', gen: 3, req: 1, rep: 1, trace: 2 },
    0x3753: { name: 'STLINK-V3', gen: 3, req: 1, rep: 1, trace: 2 },
    0x3754: { name: 'STLINK-V3', gen: 3, req: 1, rep: 1, trace: 2 },
    0x3757: { name: 'STLINK-V3PWR', gen: 3, req: 1, rep: 1, trace: 2 }
  };

  const CMD_GET_VERSION = 0xF1;
  const CMD_DEBUG = 0xF2;
  const CMD_DFU = 0xF3;
  const CMD_GET_CURRENT_MODE = 0xF5;
  const CMD_GET_TARGET_VOLTAGE = 0xF7;
  const CMD_GET_VERSION_APIV3 = 0xFB;

  const DBG_READMEM_32BIT = 0x07;
  const DBG_WRITEMEM_32BIT = 0x08;
  const DBG_EXIT = 0x21;
  const DBG_ENTER = 0x30;
  const DBG_READ_IDCODES = 0x31;
  const DBG_RESETSYS = 0x32;
  const DBG_READREG = 0x33;
  const DBG_WRITEREG = 0x34;
  const DBG_WRITEDEBUGREG = 0x35;
  const DBG_READDEBUGREG = 0x36;
  const DBG_GETLASTRWSTATUS = 0x3B;
  const DBG_DRIVE_NRST = 0x3C;
  const DBG_GETLASTRWSTATUS2 = 0x3E;
  const DBG_ENTER_SWD = 0xA3;
  const DFU_EXIT = 0x07;

  const MODE_DFU = 0;
  const MODE_DEBUG = 2;

  const ERR_OK = 0x80;
  const ERR_AP_WAIT = 0x10;
  const ERR_DP_WAIT = 0x14;
  const ERR_NAMES = {
    0x81: 'fault', 0x0C: 'write error', 0x0D: 'write verify error', 0x10: 'AP wait', 0x11: 'AP fault',
    0x12: 'AP error', 0x14: 'DP wait', 0x15: 'DP fault', 0x16: 'DP error'
  };

  const FLASH_BASE = 0x08000000;
  const SRAM_BASE = 0x20000000;

  const REG_CPUID = 0xE000ED00;
  const REG_CFSR = 0xE000ED28;
  const REG_HFSR = 0xE000ED2C;
  const REG_DFSR = 0xE000ED30;
  const REG_DHCSR = 0xE000EDF0;
  const DHCSR_KEY = 0xA05F0000;
  const C_DEBUGEN = 1, C_HALT = 2, C_MASKINTS = 8;
  const S_HALT = 1 << 17;

  const FLASH_KEY1 = 0x45670123;
  const FLASH_KEY2 = 0xCDEF89AB;

  const READ_CHUNK = 6144;   // same chunk size stlink-org uses for verification on every ST-Link
  const WRITE_CHUNK = 8192;  // a single WRITEMEM_32BIT, as long as it fits the loader buffer

  // ---------------------------------------------------------------------------------------------
  // Flash loaders: tiny Thumb programs run from SRAM (stlink-org flash_loader.c, BSD-3-Clause).
  // R0 = source, R1 = target, R2 = byte count; the program ends with BKPT.
  // ---------------------------------------------------------------------------------------------

  const LOADER_F3 = new Uint8Array([
    0x00, 0xbf, 0x00, 0xbf, 0x09, 0x4f, 0x1f, 0x44, 0x09, 0x4d, 0x3d, 0x44, 0x04, 0x88, 0x0c, 0x80,
    0x02, 0x30, 0x02, 0x31, 0x4f, 0xf0, 0x01, 0x07, 0x2c, 0x68, 0x3c, 0x42, 0xfc, 0xd1, 0x4f, 0xf0,
    0x14, 0x07, 0x3c, 0x42, 0x01, 0xd1, 0x02, 0x3a, 0xf0, 0xdc, 0x00, 0xbe, 0x00, 0x20, 0x02, 0x40,
    0x0c, 0x00, 0x00, 0x00
  ]);
  const LOADER_F4 = new Uint8Array([
    0xdf, 0xf8, 0x24, 0xc0, 0xdf, 0xf8, 0x24, 0xa0, 0xe2, 0x44, 0x04, 0x68, 0x0c, 0x60, 0x00, 0xf1,
    0x04, 0x00, 0x01, 0xf1, 0x04, 0x01, 0xba, 0xf8, 0x00, 0x40, 0x14, 0xf0, 0x01, 0x0f, 0xfa, 0xd1,
    0x04, 0x3a, 0xf2, 0xdc, 0x00, 0xbe, 0x00, 0xbf, 0x00, 0x3c, 0x02, 0x40, 0x0e, 0x00, 0x00, 0x00
  ]);
  const LOADER_F4_LV = new Uint8Array([
    0xdf, 0xf8, 0x24, 0xc0, 0xdf, 0xf8, 0x24, 0xa0, 0xe2, 0x44, 0x04, 0x78, 0x0c, 0x70, 0x00, 0xf1,
    0x01, 0x00, 0x01, 0xf1, 0x01, 0x01, 0xba, 0xf8, 0x00, 0x40, 0x14, 0xf0, 0x01, 0x0f, 0xfa, 0xd1,
    0x01, 0x3a, 0xf2, 0xdc, 0x00, 0xbe, 0x00, 0xbf, 0x00, 0x3c, 0x02, 0x40, 0x0e, 0x00, 0x00, 0x00
  ]);
  const LOADER_L4 = new Uint8Array([
    0xdf, 0xf8, 0x28, 0xc0, 0xdf, 0xf8, 0x28, 0xa0, 0xe2, 0x44, 0x05, 0x68, 0x44, 0x68, 0x0d, 0x60,
    0x4c, 0x60, 0x00, 0xf1, 0x08, 0x00, 0x01, 0xf1, 0x08, 0x01, 0xda, 0xf8, 0x00, 0x40, 0x14, 0xf4,
    0x80, 0x3f, 0xfa, 0xd1, 0x08, 0x3a, 0xf0, 0xdc, 0x00, 0xbe, 0x00, 0xbf, 0x00, 0x20, 0x02, 0x40,
    0x10, 0x00, 0x00, 0x00
  ]);

  // ---------------------------------------------------------------------------------------------
  // Supported chips (DBGMCU chip id & 0xFFF). `mcu` is the name the Sniffy server knows.
  // ---------------------------------------------------------------------------------------------

  const CHIPS = {
    0x446: { mcu: 'F303RE', family: 'f3', flashSizeReg: 0x1FFFF7CC, sramSize: 0x10000, uidBase: 0x1FFFF7AC, cpu: 'M4' },
    0x433: { mcu: 'F401RE', family: 'f4', flashSizeReg: 0x1FFF7A22, sramSize: 0x18000, uidBase: 0x1FFF7A10, cpu: 'M4' },
    0x421: { mcu: 'F446RE', family: 'f4', flashSizeReg: 0x1FFF7A22, sramSize: 0x20000, uidBase: 0x1FFF7A10, cpu: 'M4' },
    0x415: { mcu: 'L476RG', family: 'l4', flashSizeReg: 0x1FFF75E0, sramSize: 0x18000, uidBase: 0x1FFF7590, cpu: 'M4' },
    0x469: { mcu: 'G474RE', family: 'g4', flashSizeReg: 0x1FFF75E0, sramSize: 0x20000, uidBase: 0x1FFF7590, cpu: 'M4' },
    0x482: { mcu: 'U575ZI', family: 'u5', flashSizeReg: 0x0BFA07A0, sramSize: 0xC4800, uidBase: 0x0BFA0700, cpu: 'M33' },
    0x44E: { mcu: 'C562RE', family: 'c5', flashSizeReg: 0x08FFF80C, sramSize: 0x20000, uidBase: 0x08FFF800, cpu: 'M33' }
  };

  // ---------------------------------------------------------------------------------------------
  // Helpers
  // ---------------------------------------------------------------------------------------------

  class StlinkError extends Error {
    constructor(message, code) {
      super(message);
      this.name = 'StlinkError';
      this.code = code || 'error';
    }
  }

  const sleep = function (ms) { return new Promise(function (r) { setTimeout(r, ms); }); };
  const now = function () { return (typeof performance !== 'undefined' ? performance.now() : Date.now()); };
  const hex = function (v, w) { return '0x' + (v >>> 0).toString(16).toUpperCase().padStart(w || 8, '0'); };

  function le32(b, o) { return ((b[o] | (b[o + 1] << 8) | (b[o + 2] << 16) | (b[o + 3] << 24)) >>> 0); }
  function put32(b, o, v) {
    b[o] = v & 0xFF; b[o + 1] = (v >>> 8) & 0xFF; b[o + 2] = (v >>> 16) & 0xFF; b[o + 3] = (v >>> 24) & 0xFF;
  }

  function withTimeout(promise, ms, what) {
    let timer;
    const timeout = new Promise(function (_, reject) {
      timer = setTimeout(function () { reject(new StlinkError('Timeout while waiting for ' + what, 'timeout')); }, ms);
    });
    return Promise.race([promise, timeout]).finally(function () { clearTimeout(timer); });
  }

  function padTo(bytes, multiple) {
    const padded = Math.ceil(bytes.length / multiple) * multiple;
    if (padded === bytes.length) return bytes;
    const out = new Uint8Array(padded).fill(0xFF);
    out.set(bytes, 0);
    return out;
  }

  // ---------------------------------------------------------------------------------------------
  // ST-Link probe: USB transport + debug protocol
  // ---------------------------------------------------------------------------------------------

  class StlinkProbe {
    constructor(device, options) {
      options = options || {};
      this.dev = device;
      this.timeoutMs = options.timeoutMs || 3000;
      this.log = options.log || function () {};
      this.interfaceNumber = -1;
      this.ep = null;
      this.version = null;
      this.ap = 0;
    }

    // --- USB ----------------------------------------------------------------------------------

    async open() {
      const d = this.dev;
      await d.open();
      if (d.configuration === null || d.configuration === undefined) await d.selectConfiguration(1);

      const iface = this._findDebugInterface(d.configuration);
      this.interfaceNumber = iface.number;
      this.ep = iface.endpoints;
      await d.claimInterface(this.interfaceNumber);

      await this._readVersion();
      const mode = await this.currentMode();
      if (mode === MODE_DFU) {
        await this._send([CMD_DFU, DFU_EXIT]);
        throw new StlinkError('The ST-Link is in DFU mode. Unplug it, plug it back in and retry.', 'dfu');
      }
      await this.enterSwd();
    }

    _findDebugInterface(configuration) {
      const info = STLINK_PIDS[this.dev.productId] || null;
      const candidates = [];
      const interfaces = (configuration && configuration.interfaces) || [];
      for (let i = 0; i < interfaces.length; i++) {
        const alt = interfaces[i].alternates && interfaces[i].alternates[0];
        if (!alt || alt.interfaceClass !== 0xFF) continue;
        const outs = alt.endpoints.filter(function (e) { return e.type === 'bulk' && e.direction === 'out'; });
        const ins = alt.endpoints.filter(function (e) { return e.type === 'bulk' && e.direction === 'in'; })
          .sort(function (a, b) { return a.endpointNumber - b.endpointNumber; });
        if (outs.length >= 1 && ins.length >= 1) {
          candidates.push({
            number: interfaces[i].interfaceNumber,
            endpoints: {
              req: outs[0].endpointNumber, rep: ins[0].endpointNumber,
              reqSize: outs[0].packetSize || 64, repSize: ins[0].packetSize || 64
            }
          });
        }
      }
      if (candidates.length) return candidates[0];
      if (info) {
        return { number: 0, endpoints: { req: info.req, rep: info.rep, reqSize: 64, repSize: 64 } };
      }
      throw new StlinkError('No ST-Link debug interface found on this USB device.', 'interface');
    }

    async close() {
      if (this.interfaceNumber >= 0) {
        try { await this.dev.releaseInterface(this.interfaceNumber); } catch (e) { /* already gone */ }
      }
      try { await this.dev.close(); } catch (e) { /* already gone */ }
      this.interfaceNumber = -1;
    }

    async _out(bytes) {
      const r = await withTimeout(this.dev.transferOut(this.ep.req, bytes), this.timeoutMs, 'ST-Link (write)');
      if (r.status === 'stall') { await this.dev.clearHalt('out', this.ep.req); }
      if (r.status !== 'ok') throw new StlinkError('USB write failed (' + r.status + ')', 'usb');
    }

    async _in(length) {
      const out = new Uint8Array(length);
      let got = 0;
      while (got < length) {
        const r = await withTimeout(this.dev.transferIn(this.ep.rep, length - got), this.timeoutMs, 'ST-Link (read)');
        if (r.status === 'stall') { await this.dev.clearHalt('in', this.ep.rep); }
        if (r.status !== 'ok') throw new StlinkError('USB read failed (' + r.status + ')', 'usb');
        const chunk = new Uint8Array(r.data.buffer, r.data.byteOffset, r.data.byteLength);
        out.set(chunk, got);
        got += chunk.length;
        if (chunk.length % this.ep.repSize !== 0) break; // short packet ends the transfer
      }
      if (got !== length) throw new StlinkError('Short USB reply (' + got + ' of ' + length + ' bytes)', 'usb');
      return out;
    }

    // Sends a 16 byte command block (plus optional data), optionally reads and checks a reply.
    // check: 'none' | 'status' (first byte must be 0x80) | 'retry' (also retry on wait responses)
    async _xfer(cmdBytes, rx, check, data) {
      const cmd = new Uint8Array(16);
      cmd.set(cmdBytes);
      for (let retry = 0; ; retry++) {
        await this._out(cmd);
        if (data && data.length) await this._out(data);
        if (!rx) return null;
        const rep = await this._in(rx);
        if (check === 'none' || rep[0] === ERR_OK) return rep;
        if ((rep[0] === ERR_AP_WAIT || rep[0] === ERR_DP_WAIT) && check === 'retry' && retry < 3) {
          await sleep(1 << retry);
          continue;
        }
        throw new StlinkError('ST-Link command ' + hex(cmdBytes[1] !== undefined ? cmdBytes[1] : cmdBytes[0], 2) +
          ' failed: ' + (ERR_NAMES[rep[0]] || ('status ' + hex(rep[0], 2))), 'status');
      }
    }

    _send(cmdBytes) { return this._xfer(cmdBytes, 0, 'none'); }

    // --- Version / mode -----------------------------------------------------------------------

    async _readVersion() {
      let r = await this._xfer([CMD_GET_VERSION], 6, 'none');
      const v = {
        stlinkV: (r[0] & 0xF0) >> 4,
        jtagV: ((r[0] & 0x0F) << 2) | ((r[1] & 0xC0) >> 6),
        swimV: r[1] & 0x3F,
        vid: r[2] | (r[3] << 8),
        pid: r[4] | (r[5] << 8)
      };
      if (v.stlinkV >= 3) {
        r = await this._xfer([CMD_GET_VERSION_APIV3], 12, 'none');
        v.stlinkV = r[0]; v.swimV = r[1]; v.jtagV = r[2];
        v.vid = r[8] | (r[9] << 8); v.pid = r[10] | (r[11] << 8);
      }
      if (v.vid !== VID_ST) throw new StlinkError('Not an ST-Link (vendor ' + hex(v.vid, 4) + ').', 'device');
      const info = STLINK_PIDS[v.pid];
      const gen = v.stlinkV >= 3 ? 3 : 2;
      v.gen = gen;
      v.name = info ? info.name : (gen === 3 ? 'STLINK-V3' : 'ST-Link/V2');
      // Capabilities (stlink_hw.c, stlink_hw_capabilities)
      v.hasRwStatus2 = gen === 3 || v.jtagV >= 15;
      v.hasVoltage = gen === 3 || v.jtagV >= 13;
      if (v.stlinkV < 2) throw new StlinkError('ST-Link/V1 is not supported in the browser.', 'device');
      this.version = v;
    }

    async currentMode() {
      const r = await this._xfer([CMD_GET_CURRENT_MODE], 2, 'none');
      return r[0];
    }

    async enterSwd() {
      await this._xfer([CMD_DEBUG, DBG_ENTER, DBG_ENTER_SWD], 2, 'retry');
    }

    async exitDebug() {
      try {
        // DBG_EXIT leaves probe mode; on V2 it need not release the core's halting debug.
        await this.wr(REG_DHCSR, DHCSR_KEY);
        if ((await this.rd(REG_DHCSR)) & C_DEBUGEN) {
          throw new StlinkError('The MCU is still in debug mode after detach. Power-cycle the board and reconnect.', 'target');
        }
      } finally {
        await this._send([CMD_DEBUG, DBG_EXIT]);
      }
    }

    async targetVoltageMv() {
      if (!this.version.hasVoltage) return 3200; // not measurable: assume 3.3 V board
      const r = await this._xfer([CMD_GET_TARGET_VOLTAGE], 8, 'none');
      const factor = le32(r, 0), reading = le32(r, 4);
      return (factor && reading) ? Math.floor(2400 * reading / factor) : 0;
    }

    // --- Core and memory access ---------------------------------------------------------------

    async coreId() {
      const r = await this._xfer([CMD_DEBUG, DBG_READ_IDCODES], 12, 'status');
      return le32(r, 4);
    }

    async rd(addr) {
      const c = new Uint8Array(6);
      c[0] = CMD_DEBUG; c[1] = DBG_READDEBUGREG; put32(c, 2, addr);
      const r = await this._xfer(c, 8, 'retry');
      return le32(r, 4);
    }

    async wr(addr, value) {
      const c = new Uint8Array(10);
      c[0] = CMD_DEBUG; c[1] = DBG_WRITEDEBUGREG; put32(c, 2, addr); put32(c, 6, value);
      await this._xfer(c, 2, 'retry');
    }

    async readMem(addr, length) {
      if ((addr & 3) || (length & 3)) throw new StlinkError('Unaligned memory read', 'argument');
      const out = new Uint8Array(length);
      for (let off = 0; off < length; off += READ_CHUNK) {
        const n = Math.min(READ_CHUNK, length - off);
        const c = new Uint8Array(9);
        c[0] = CMD_DEBUG; c[1] = DBG_READMEM_32BIT; put32(c, 2, addr + off);
        c[6] = n & 0xFF; c[7] = (n >> 8) & 0xFF; c[8] = this.ap;
        out.set(await this._xfer(c, n, 'none'), off);
      }
      return out;
    }

    async _rwStatus() {
      if (this.version.hasRwStatus2) await this._xfer([CMD_DEBUG, DBG_GETLASTRWSTATUS2], 12, 'status');
      else await this._xfer([CMD_DEBUG, DBG_GETLASTRWSTATUS], 2, 'status');
    }

    async writeMem(addr, bytes, options) {
      if ((addr & 3) || (bytes.length & 3)) throw new StlinkError('Unaligned memory write', 'argument');
      const checkStatus = !options || options.status !== false;
      for (let off = 0; off < bytes.length; off += WRITE_CHUNK) {
        const part = bytes.subarray(off, Math.min(off + WRITE_CHUNK, bytes.length));
        const c = new Uint8Array(9);
        c[0] = CMD_DEBUG; c[1] = DBG_WRITEMEM_32BIT; put32(c, 2, addr + off);
        c[6] = part.length & 0xFF; c[7] = (part.length >> 8) & 0xFF; c[8] = this.ap;
        await this._xfer(c, 0, 'none', part);
        if (checkStatus) await this._rwStatus();
      }
    }

    async rwStatus() { await this._rwStatus(); }

    async readReg(index) {
      const r = await this._xfer([CMD_DEBUG, DBG_READREG, index, this.ap], 8, 'retry');
      return le32(r, 4);
    }

    async writeReg(index, value) {
      const c = new Uint8Array(8);
      c[0] = CMD_DEBUG; c[1] = DBG_WRITEREG; c[2] = index; put32(c, 3, value); c[7] = this.ap;
      await this._xfer(c, 2, 'retry');
    }

    async resetSys() { await this._xfer([CMD_DEBUG, DBG_RESETSYS], 2, 'retry'); }
    async driveNrst(level) { await this._xfer([CMD_DEBUG, DBG_DRIVE_NRST, level], 2, 'retry'); }

    // --- Higher level core control ------------------------------------------------------------

    async halt() { await this.wr(REG_DHCSR, DHCSR_KEY | C_DEBUGEN | C_HALT); }
    async haltMasked() {
      // Interrupts may only be masked after the core is halted (ARM DDI0419C, table C1-7).
      await this.halt();
      await this.wr(REG_DHCSR, DHCSR_KEY | C_DEBUGEN | C_HALT | C_MASKINTS);
    }
    async run(maskInts) { await this.wr(REG_DHCSR, DHCSR_KEY | C_DEBUGEN | (maskInts ? C_MASKINTS : 0)); }
    async isHalted() { return ((await this.rd(REG_DHCSR)) & (C_HALT | S_HALT)) !== 0; }

    async hardReset() {
      try {
        await this.driveNrst(0);
        await sleep(1);
        await this.driveNrst(1);
      } catch (e) { /* NRST control is optional */ }
      await this.resetSys();
      await sleep(10);
    }

    // Reads CPUID and the DBGMCU id register. Returns { coreId, cpuid, part, chipId }.
    async identify() {
      const coreId = await this.coreId();
      if (coreId === 0 || coreId === 0xFFFFFFFF) throw new StlinkError('No MCU detected on the ST-Link target connector.', 'target');
      const cpuid = await this.rd(REG_CPUID);
      if ((cpuid >>> 24) !== 0x41) {
        throw new StlinkError('Cannot talk to the target MCU (CPUID ' + hex(cpuid) + '). Is the board powered?', 'target');
      }
      const part = (cpuid >>> 4) & 0xFFF;
      let candidates;
      if (part === 0xD21) candidates = [0xE0044000, 0x44024000];   // Cortex-M33 (L5/U5, H5/C5)
      else if (part === 0xC20 || part === 0xC60) candidates = [0x40015800]; // Cortex-M0/M0+
      else candidates = [0xE0042000];                                // Cortex-M3/M4/M7
      let chipId = 0;
      for (let i = 0; i < candidates.length; i++) {
        const id = (await this.rd(candidates[i])) & 0xFFF;
        if (id && !chipId) chipId = id;
        if (CHIPS[id]) { chipId = id; break; }
      }
      if (chipId === 0x411 && part === 0xC24) chipId = 0x413; // F4 rev A errata
      return { coreId: coreId, cpuid: cpuid, part: part, chipId: chipId };
    }
  }

  // ---------------------------------------------------------------------------------------------
  // Flash drivers
  // ---------------------------------------------------------------------------------------------

  class FlashError extends StlinkError {
    constructor(message) { super(message, 'flash'); this.name = 'FlashError'; }
  }

  // Common register-level helpers. Subclasses define the register map and the family specific
  // erase / program / mass-erase sequences.
  class FlashDriver {
    constructor(probe, chip, flashSize, log, options) {
      this.p = probe;
      this.chip = chip;
      this.flashSize = flashSize;
      this.log = log || function () {};
      this.options = options || {};
      this.busyTimeoutMs = 5000;
      this.massEraseTimeoutMs = 120000;
      this.pageEraseTimeoutMs = 4000;
      this.lockBit = 31;
    }

    async waitBusy(timeoutMs) {
      const start = now();
      timeoutMs = timeoutMs || this.busyTimeoutMs;
      for (;;) {
        const sr = await this.p.rd(this.sr);
        if ((sr & this.busyMask) === 0) return sr;
        if (now() - start > timeoutMs) throw new FlashError('Timeout waiting for the flash controller (SR ' + hex(sr) + ').');
      }
    }

    async clearErrors() { await this.p.wr(this.clrReg || this.sr, this.clearMask >>> 0); }

    async checkErrors() {
      const sr = await this.p.rd(this.sr);
      const e = (sr & this.errMask) >>> 0;
      if (e) {
        let reason = 'flash programming error (SR ' + hex(sr) + ')';
        if (this.wrpBit !== undefined && (e & (1 << this.wrpBit))) reason = 'flash is write protected';
        throw new FlashError('The MCU reported a ' + reason + '.');
      }
    }

    async isLocked() {
      const cr = await this.p.rd(this.cr);
      return ((cr >>> this.lockBit) & 1) === 1;
    }

    async unlockIf() {
      if (!(await this.isLocked())) return;
      await this.p.wr(this.keyr, FLASH_KEY1);
      await this.p.wr(this.keyr, FLASH_KEY2);
      if (await this.isLocked()) throw new FlashError('The flash controller could not be unlocked.');
    }

    async lock() {
      const cr = await this.p.rd(this.cr);
      await this.p.wr(this.cr, (cr | (1 << this.lockBit)) >>> 0);
    }

    async setCr(setBits, clearBits) {
      const cr = await this.p.rd(this.cr);
      await this.p.wr(this.cr, (((cr & ~(clearBits || 0)) | (setBits || 0)) >>> 0));
    }

    // Pages/sectors that must be erased to hold `length` bytes starting at FLASH_BASE.
    // Each entry: { addr, size }.
    pagesFor(length) {
      const list = [];
      let addr = FLASH_BASE;
      while (addr < FLASH_BASE + length) {
        const size = this.pageSizeAt(addr);
        list.push({ addr: addr, size: size });
        addr += size;
      }
      if (addr > FLASH_BASE + this.flashSize) throw new FlashError('The firmware is larger than the flash of this MCU.');
      return list;
    }

    async erase(length, progress) {
      const pages = this.pagesFor(length);
      for (let i = 0; i < pages.length; i++) {
        await this.erasePage(pages[i]);
        if (progress) progress(i + 1, pages.length);
      }
    }

    // --- SRAM loader ---------------------------------------------------------------------------

    async loaderInit(blob) {
      const p = this.p;
      await p.haltMasked();
      await p.writeMem(SRAM_BASE, blob);
      for (const reg of [REG_DFSR, REG_CFSR, REG_HFSR]) {
        const v = await p.rd(reg);
        if (v) await p.wr(reg, v);
      }
      this.loaderSize = blob.length;
      this.bufAddr = SRAM_BASE + blob.length;
      this.bufSize = Math.min(this.chip.sramSize - 0x1000 - blob.length, 0x2000) & ~7;
    }

    async loaderRun(target, bytes) {
      const p = this.p;
      await p.writeMem(this.bufAddr, bytes);
      await p.writeReg(0, this.bufAddr);
      await p.writeReg(1, target);
      await p.writeReg(2, bytes.length);
      await p.writeReg(3, 0);
      await p.writeReg(15, SRAM_BASE);
      const xpsr = await p.readReg(16);
      if (!(xpsr & (1 << 24))) await p.writeReg(16, (xpsr | (1 << 24)) >>> 0); // Thumb state
      await p.run(true);

      const start = now();
      for (;;) {
        await sleep(2);
        if (await p.isHalted()) break;
        if (now() - start > 2000) {
          await p.halt().catch(function () {});
          throw new FlashError('The flash loader did not finish (target at ' + hex(target) + ').');
        }
      }
      const left = (await p.readReg(2)) | 0;
      if (left > 0 || left < -7) {
        await this.checkErrors();
        throw new FlashError('The flash loader stopped early at ' + hex(target + bytes.length - left) + '.');
      }
    }

    async loaderStop() {
      const p = this.p;
      const dhcsr = await p.rd(REG_DHCSR);
      await p.wr(REG_DHCSR, (DHCSR_KEY | C_DEBUGEN | (dhcsr & ~C_MASKINTS & 0xFFFF)) >>> 0);
    }

    // Hook for family specific work that must happen before the erase (e.g. reading the bank layout).
    async prepare() {}
  }

  // STM32F3 (RM0316): halfword programming through the loader, one 2 KB page per run.
  class F3Driver extends FlashDriver {
    constructor() {
      super(...arguments);
      const b = 0x40022000;
      this.keyr = b + 0x04; this.sr = b + 0x0C; this.cr = b + 0x10; this.ar = b + 0x14;
      this.lockBit = 7; this.busyMask = 1; this.errMask = 0x14; this.clearMask = 0x34; this.wrpBit = 4;
    }
    pageSizeAt() { return 0x800; }

    async erasePage(page) {
      await this.waitBusy();
      await this.clearErrors();
      await this.unlockIf();
      await this.setCr(0, 1);                    // PG off
      await this.setCr(1 << 1, 0);               // PER
      await this.p.wr(this.ar, page.addr);
      await this.setCr(1 << 6, 0);               // STRT
      await this.waitBusy(this.pageEraseTimeoutMs);
      await this.setCr(0, 1 << 1);
      await this.lock();
      await this.checkErrors();
    }

    async massErase() {
      await this.waitBusy(); await this.clearErrors(); await this.unlockIf();
      await this.setCr(1 << 2, 0);               // MER
      await this.setCr(1 << 6, 0);               // STRT
      await this.waitBusy(this.massEraseTimeoutMs);
      await this.setCr(0, 1 << 2);
      await this.lock();
      await this.checkErrors();
    }

    async program(data, progress) {
      await this.waitBusy(); await this.clearErrors();
      await this.loaderInit(LOADER_F3);
      await this.unlockIf();
      await this.p.wr(this.cr, 1);               // PG
      try {
        const page = 0x800;
        for (let off = 0; off < data.length; off += page) {
          const part = padTo(data.subarray(off, Math.min(off + page, data.length)), 4);
          await this.unlockIf();
          await this.loaderRun(FLASH_BASE + off, part);
          await this.lock();
          if (progress) progress(Math.min(off + page, data.length), data.length);
        }
      } finally {
        await this.unlockIf().catch(function () {});
        await this.setCr(0, 1).catch(function () {});
        await this.lock().catch(function () {});
        await this.loaderStop().catch(function () {});
      }
      await this.checkErrors();
    }
  }

  // STM32F4 (RM0090 / RM0368 / RM0390): sector erase, 32-bit (or 8-bit at low VDD) loader.
  class F4Driver extends FlashDriver {
    constructor() {
      super(...arguments);
      const b = 0x40023C00;
      this.keyr = b + 0x04; this.sr = b + 0x0C; this.cr = b + 0x10;
      this.lockBit = 31; this.busyMask = 1 << 16; this.errMask = 0xF0; this.clearMask = 0xF1; this.wrpBit = 4;
    }

    // 4 x 16 KB, 1 x 64 KB, then 128 KB sectors (single-bank devices up to 1 MB).
    pageSizeAt(addr) {
      const off = addr - FLASH_BASE;
      if (off < 0x10000) return 0x4000;
      if (off < 0x20000) return 0x10000;
      return 0x20000;
    }

    sectorNumber(addr) {
      const off = addr - FLASH_BASE;
      if (off < 0x10000) return off >> 14;
      if (off < 0x20000) return 4;
      return 4 + (off >> 17);
    }

    async erasePage(page) {
      await this.waitBusy();
      await this.clearErrors();
      await this.unlockIf();
      const cr = await this.p.rd(this.cr);
      await this.p.wr(this.cr, (((cr & ~0xF8) | (this.sectorNumber(page.addr) << 3) | (1 << 1)) >>> 0));
      await this.setCr(1 << 16, 0);              // STRT
      await this.waitBusy(this.pageEraseTimeoutMs);
      await this.setCr(0, (1 << 1) | 0xF8);      // SER and SNB off before locking
      await this.lock();
      await this.checkErrors();
    }

    async massErase() {
      await this.waitBusy(); await this.clearErrors(); await this.unlockIf();
      await this.setCr(1 << 2, 0);               // MER
      await this.setCr(1 << 16, 0);              // STRT
      await this.waitBusy(this.massEraseTimeoutMs);
      await this.setCr(0, 1 << 2);
      await this.lock();
      await this.checkErrors();
    }

    async program(data, progress) {
      await this.waitBusy(); await this.clearErrors();
      const mv = await this.p.targetVoltageMv();
      const wide = mv > 2700;
      this.log(wide ? 'Target voltage ' + mv + ' mV: 32-bit programming.' : 'Target voltage ' + mv + ' mV: 8-bit programming.');
      await this.loaderInit(wide ? LOADER_F4 : LOADER_F4_LV);
      await this.unlockIf();
      await this.setCr((wide ? 2 : 0) << 8, 3 << 8);   // PSIZE
      await this.setCr(1, 0);                          // PG
      try {
        let done = 0;
        for (let off = 0; off < data.length; off += this.bufSize) {
          const part = padTo(data.subarray(off, Math.min(off + this.bufSize, data.length)), 4);
          await this.loaderRun(FLASH_BASE + off, part);
          done = Math.min(off + this.bufSize, data.length);
          if (progress) progress(done, data.length);
        }
      } finally {
        await this.setCr(0, 1).catch(function () {});
        await this.lock().catch(function () {});
        await this.loaderStop().catch(function () {});
      }
      await this.checkErrors();
    }
  }

  // STM32L4 and STM32G4 (RM0351 / RM0440): same register layout, 2 KB pages, double-word programming.
  class L4G4Driver extends FlashDriver {
    constructor(probe, chip, flashSize, log, options) {
      super(probe, chip, flashSize, log, options);
      const b = 0x40022000;
      this.keyr = b + 0x08; this.sr = b + 0x10; this.cr = b + 0x14; this.optr = b + 0x20;
      this.lockBit = 31; this.busyMask = 1 << 16; this.errMask = 0x3F8;
      this.isG4 = chip.family === 'g4';
      if (this.isG4) this.errMask = 0x3FA;
      this.clearMask = this.errMask | 1 | 2;
      this.wrpBit = 4;
      this.pgsz = 0x800;
      this.dualBank = false;
    }

    async probeBanks() {
      const optr = await this.p.rd(this.optr);
      if (this.isG4) {
        this.dualBank = ((optr >>> 22) & 1) === 1;
        this.pgsz = this.dualBank ? 0x800 : 0x1000;  // single-bank G4 cat.3 merges page pairs
      } else {
        this.pgsz = 0x800;                           // on 1 MB L4 the bank is bit 8 of the page number
      }
      this.rdp = optr & 0xFF;
    }

    async prepare() { await this.probeBanks(); }

    pageSizeAt() { return this.pgsz; }

    pageField(addr) {
      const off = addr - FLASH_BASE;
      if (this.isG4) {
        const half = this.flashSize / 2;
        if (this.dualBank && off >= half) return { page: (off - half) / this.pgsz, bker: 1 };
        return { page: off / this.pgsz, bker: 0 };
      }
      const page = off / this.pgsz;                  // bit 8 of the page = BKER (offset >= 512 KB)
      return { page: page & 0xFF, bker: (page >> 8) & 1 };
    }

    async erasePage(page) {
      if (this.pgsz === undefined || this.rdp === undefined) await this.probeBanks();
      await this.waitBusy();
      await this.clearErrors();
      await this.unlockIf();
      const f = this.pageField(page.addr);
      let cr = await this.p.rd(this.cr);
      // PG, FSTPG and MER must be off while PER is set (PGSERR otherwise), BKER/PNB select the page.
      cr &= ~((1 << 0) | (1 << 2) | (1 << 15) | (1 << 18));
      cr &= ~((0xFF << 3) | (1 << 11));
      cr |= (f.page << 3) | (f.bker << 11) | (1 << 1);
      await this.p.wr(this.cr, cr >>> 0);
      await this.setCr(1 << 16, 0);                  // STRT
      await this.waitBusy(this.pageEraseTimeoutMs);
      await this.setCr(0, (1 << 1) | (0xFF << 3) | (1 << 11));
      await this.lock();
      await this.checkErrors();
    }

    async massErase() {
      await this.waitBusy(); await this.clearErrors(); await this.unlockIf();
      await this.setCr((1 << 2) | (1 << 15), (1 << 0) | (1 << 1));   // MER1 | MER2 (MER2 is reserved on single-bank parts)
      await this.setCr(1 << 16, 0);
      await this.waitBusy(this.massEraseTimeoutMs);
      await this.setCr(0, (1 << 2) | (1 << 15));
      await this.lock();
      await this.checkErrors();
    }

    async setProgramMode() {
      await this.setCr(1, (1 << 1) | (1 << 2) | (1 << 15) | (1 << 18));
    }

    async program(data, progress) {
      await this.waitBusy(); await this.clearErrors();
      if (!this.isG4) {
        const mv = await this.p.targetVoltageMv();
        if (mv < 1710) throw new FlashError('Target voltage (' + mv + ' mV) is too low for flash writes.');
      }
      await this.unlockIf();
      try {
        if (this.options.directWrites) {
          await this.setProgramMode();
          await this.programDirect(data, 8, progress);
        } else {
          await this.loaderInit(LOADER_L4);
          await this.setProgramMode();
          let done = 0;
          for (let off = 0; off < data.length; off += this.bufSize) {
            const part = padTo(data.subarray(off, Math.min(off + this.bufSize, data.length)), 8);
            await this.loaderRun(FLASH_BASE + off, part);
            done = Math.min(off + this.bufSize, data.length);
            if (progress) progress(done, data.length);
          }
        }
      } finally {
        await this.setCr(0, 1).catch(function () {});
        await this.lock().catch(function () {});
        if (!this.options.directWrites) await this.loaderStop().catch(function () {});
      }
      await this.checkErrors();
    }

    // Writes one flash word unit at a time (no SRAM code). Slow but needs no loader.
    async programDirect(data, unit, progress) {
      const padded = padTo(data, unit);
      for (let off = 0; off < padded.length; off += unit) {
        await this.p.writeMem(FLASH_BASE + off, padded.subarray(off, off + unit), { status: false });
        await this.waitBusy();
        if (((off + unit) % 4096) === 0) {
          await this.p.rwStatus();
          await this.checkErrors();
          if (progress) progress(Math.min(off + unit, data.length), data.length);
        }
      }
      if (progress) progress(data.length, data.length);
    }
  }

  // STM32U5 (RM0456, TrustZone off): 8 KB pages, two banks, 128-bit quad-word programming.
  class U5Driver extends FlashDriver {
    constructor() {
      super(...arguments);
      const b = 0x40022000;
      this.keyr = b + 0x08; this.sr = b + 0x20; this.cr = b + 0x28; this.optr = b + 0x40;
      this.lockBit = 31; this.busyMask = 1 << 16; this.errMask = 0x20FA; this.clearMask = 0x20FA | 1; this.wrpBit = 4;
      this.pgsz = 0x2000;
    }

    async checkTrustZone() {
      const optr = await this.p.rd(this.optr);
      this.rdp = optr & 0xFF;
      if ((optr >>> 31) & 1) {
        throw new FlashError('TrustZone is enabled on this MCU (TZEN). Use the Sniffy desktop app to update this board.');
      }
    }

    async prepare() { await this.checkTrustZone(); }

    pageSizeAt() { return this.pgsz; }

    async erasePage(page) {
      if (this.rdp === undefined) await this.checkTrustZone();
      await this.waitBusy();
      await this.clearErrors();
      await this.unlockIf();
      const off = page.addr - FLASH_BASE;
      const half = this.flashSize / 2;
      let cr = await this.p.rd(this.cr);
      let pageNo, bank2 = 0;
      if (off >= half) { pageNo = (off - half) / this.pgsz; bank2 = 1; } else { pageNo = off / this.pgsz; }
      cr &= ~((1 << 0) | (1 << 2) | (1 << 15) | (0xFF << 3) | (1 << 11));
      cr |= (pageNo << 3) | (bank2 << 11) | (1 << 1);
      await this.p.wr(this.cr, cr >>> 0);
      await this.setCr(1 << 16, 0);
      await this.waitBusy(this.pageEraseTimeoutMs);
      await this.setCr(0, (1 << 1) | (0xFF << 3) | (1 << 11));
      await this.lock();
      await this.checkErrors();
    }

    async massErase() {
      await this.checkTrustZone();
      await this.waitBusy(); await this.clearErrors(); await this.unlockIf();
      await this.setCr((1 << 2) | (1 << 15), (1 << 0) | (1 << 1));
      await this.setCr(1 << 16, 0);
      await this.waitBusy(this.massEraseTimeoutMs);
      await this.setCr(0, (1 << 2) | (1 << 15));
      await this.lock();
      await this.checkErrors();
    }

    async program(data, progress) {
      if (this.rdp === undefined) await this.checkTrustZone();
      await this.waitBusy(); await this.clearErrors(); await this.unlockIf();
      await this.setCr(1, (1 << 1) | (1 << 2) | (1 << 15));   // PG
      try {
        const padded = padTo(data, 16);
        for (let off = 0; off < padded.length; off += 16) {
          await this.p.writeMem(FLASH_BASE + off, padded.subarray(off, off + 16), { status: false });
          await this.waitBusy();
          if (((off + 16) % 4096) === 0) {
            await this.p.rwStatus();
            await this.checkErrors();
            if (progress) progress(Math.min(off + 16, data.length), data.length);
          }
        }
        if (progress) progress(data.length, data.length);
      } finally {
        await this.setCr(0, 1).catch(function () {});
        await this.lock().catch(function () {});
      }
      await this.checkErrors();
    }
  }

  // STM32C5 (RM0522): 8 KB pages, 128-bit rows, boot source selected through BOOT_SEL.
  class C5Driver extends FlashDriver {
    constructor() {
      super(...arguments);
      const b = 0x40022000;
      this.keyr = b + 0x04; this.optkeyr = b + 0x0C; this.optcr = b + 0x1C; this.sr = b + 0x20; this.cr = b + 0x28;
      this.clrReg = b + 0x30; this.optsrCur = b + 0x50; this.optsrPrg = b + 0x54;
      this.lockBit = 0;
      this.busyMask = (1 << 0) | (1 << 1) | (1 << 3);
      this.errMask = (1 << 17) | (1 << 18) | (1 << 19) | (1 << 20);
      this.clearMask = this.errMask | (1 << 16);
      this.wrpBit = 17;
      this.pgsz = 0x2000;
    }

    pageSizeAt() { return this.pgsz; }

    async banks() {
      const optsr = await this.p.rd(this.optsrCur);
      return { single: ((optsr >>> 30) & 1) === 1, swap: ((optsr >>> 31) & 1) === 1, rdp: (optsr >>> 8) & 0xFF };
    }

    // The boot source must come from the BOOT0 option byte, not the pin the ST-Link drives high.
    async ensureBootFromMainFlash() {
      const bootSel = 1 << 22;
      let cur = await this.p.rd(this.optsrPrg);
      if (cur & bootSel) return;
      await this.p.wr(this.optkeyr, 0x08192A3B);
      await this.p.wr(this.optkeyr, 0x4C5D6E7F);
      await this.p.wr(this.optsrPrg, (cur | bootSel) >>> 0);
      await this.p.wr(this.optcr, 1 << 1);          // OPTSTRT
      for (let i = 0; i < 100; i++) {
        const s = await this.p.rd(this.optsrCur);
        if (!(s & 1)) break;
        await sleep(1);
      }
      cur = await this.p.rd(this.optsrPrg);
      if (!(cur & bootSel)) throw new FlashError('The C5 boot option could not be configured.');
    }

    async prepare() {
      this.log('Configuring C5 boot option (BOOT_SEL=1)...');
      await this.ensureBootFromMainFlash();
      this.log('C5 boot option configured.');
    }

    async erasePage(page) {
      await this.waitBusy();
      await this.clearErrors();
      await this.unlockIf();
      const off = page.addr - FLASH_BASE;
      const half = this.flashSize / 2;
      const b = await this.banks();
      let pageNo, bksel = 0;
      if (b.single) {
        pageNo = off / this.pgsz;
      } else {
        const upper = off >= half;
        pageNo = (off - (upper ? half : 0)) / this.pgsz;
        bksel = (upper !== b.swap) ? 1 : 0;
      }
      let cr = await this.p.rd(this.cr);
      cr &= ~((0x7F << 6) | (1 << 1) | (1 << 3) | (1 << 15) | (1 << 31));
      cr |= (pageNo << 6) | (bksel << 31) | (1 << 2);       // PER
      await this.p.wr(this.cr, cr >>> 0);
      await this.setCr(1 << 5, 0);                          // STRT
      await this.waitBusy(this.pageEraseTimeoutMs);
      await this.setCr(0, (1 << 2) | (0x7F << 6) | (1 << 31));
      await this.lock();
      await this.checkErrors();
    }

    async massErase() {
      await this.waitBusy(); await this.clearErrors(); await this.unlockIf();
      await this.setCr(1 << 15, (1 << 1) | (1 << 2) | (1 << 3));    // MER
      await this.setCr(1 << 5, 0);
      await this.waitBusy(this.massEraseTimeoutMs);
      await this.setCr(0, 1 << 15);
      await this.lock();
      await this.checkErrors();
    }

    async program(data, progress) {
      await this.waitBusy(); await this.clearErrors(); await this.unlockIf();
      await this.setCr(1 << 1, (1 << 2) | (1 << 3) | (1 << 15));    // PG
      try {
        const padded = padTo(data, 16);
        for (let off = 0; off < padded.length; off += 16) {
          await this.p.writeMem(FLASH_BASE + off, padded.subarray(off, off + 16), { status: false });
          await this.waitBusy();
          if (((off + 16) % 2048) === 0) {
            await this.p.rwStatus();
            await this.checkErrors();
            if (progress) progress(Math.min(off + 16, data.length), data.length);
          }
        }
        if (progress) progress(data.length, data.length);
      } finally {
        await this.setCr(0, 1 << 1).catch(function () {});
        await this.lock().catch(function () {});
      }
      await this.checkErrors();
    }
  }

  const DRIVERS = { f3: F3Driver, f4: F4Driver, l4: L4G4Driver, g4: L4G4Driver, u5: U5Driver, c5: C5Driver };

  // ---------------------------------------------------------------------------------------------
  // Flasher: the object the Sniffy UI talks to
  // ---------------------------------------------------------------------------------------------

  const USB_FILTERS = Object.keys(STLINK_PIDS).map(function (pid) {
    return { vendorId: VID_ST, productId: Number(pid) };
  });

  class StlinkFlasher {
    // usb: navigator.usb or a compatible object. hooks: { log(msg), progress(value, total) }
    constructor(usb, hooks) {
      this.usb = usb;
      this.hooks = hooks || {};
      this.options = {};
      this.probe = null;
      this.driver = null;
      this.chip = null;
      this.chipId = 0;
      this.flashSize = 0;
    }

    log(msg) { if (this.hooks.log) this.hooks.log(msg); }
    progress(value, total) { if (this.hooks.progress) this.hooks.progress(value, total); }
    get connected() { return this.probe !== null; }
    get mcu() { return this.chip ? this.chip.mcu : ''; }

    async selectDevice(request) {
      const usb = this.usb;
      if (!usb) throw new StlinkError('WebUSB is not available in this browser. Use Chrome or Edge.', 'unsupported');
      const known = (await usb.getDevices()).filter(function (d) { return d.vendorId === VID_ST && STLINK_PIDS[d.productId]; });
      if (known.length === 1) return known[0];
      if (!request) {
        if (known.length === 0) throw new StlinkError('No ST-Link has been authorised yet. Press the update button again to choose one.', 'permission');
      }
      try {
        return await usb.requestDevice({ filters: USB_FILTERS });
      } catch (e) {
        if (e && e.name === 'SecurityError') {
          throw new StlinkError('The browser needs a click to show the ST-Link chooser. Press the update button again.', 'gesture');
        }
        throw new StlinkError('No ST-Link selected.', 'cancelled');
      }
    }

    async connect(request) {
      const device = await this.selectDevice(request !== false);
      const probe = new StlinkProbe(device, { log: this.hooks.log });
      try {
        await probe.open();
      } catch (e) {
        await probe.close().catch(function () {});
        if (e instanceof StlinkError) throw e;
        const msg = (e && e.message) ? e.message : String(e);
        if (/claim|busy|access/i.test(msg)) {
          throw new StlinkError('The ST-Link is in use by another program (ST-Link utility, IDE, debugger). Close it and retry. (' + msg + ')', 'busy');
        }
        throw new StlinkError('Could not open the ST-Link: ' + msg, 'usb');
      }

      this.probe = probe;
      try {
        await probe.halt();
        const id = await probe.identify();
        const chip = CHIPS[id.chipId];
        if (!chip) {
          throw new StlinkError('Unsupported MCU (chip ID ' + hex(id.chipId, 3) + '). Use the Sniffy desktop app for this board.', 'unsupported');
        }
        const raw = await probe.rd(chip.flashSizeReg & ~3);
        const sizeKb = ((chip.flashSizeReg & 2) ? (raw >>> 16) : raw) & 0xFFFF;
        if (sizeKb === 0 || sizeKb > 4096) throw new StlinkError('The MCU reports an invalid flash size (' + sizeKb + ' KB).', 'target');
        this.chip = chip;
        this.chipId = id.chipId;
        this.coreId = id.coreId;
        this.flashSize = sizeKb * 1024;
        this.driver = new DRIVERS[chip.family](probe, chip, this.flashSize, this.log.bind(this), this.options);
      } catch (e) {
        try { await this.close(); } catch (cleanupError) { this.log('ST-Link detach failed: ' + cleanupError.message); }
        throw e;
      }
      const v = probe.version;
      this.log(v.name + ' V' + v.stlinkV + 'J' + v.jtagV + ', STM32' + this.chip.mcu + ', ' + (this.flashSize / 1024) + ' KB flash');
      return 'Core ID: 0x' + this.coreId.toString(16) + ', Chip ID: 0x' + this.chipId.toString(16);
    }

    async readUid() {
      this._requireConnected();
      await this.probe.halt();
      const raw = await this.probe.readMem(this.chip.uidBase & ~3, 12);
      let allZero = true, allFF = true;
      for (let i = 0; i < 12; i++) { if (raw[i] !== 0) allZero = false; if (raw[i] !== 0xFF) allFF = false; }
      if (allZero || allFF) throw new StlinkError('UID appears invalid (all 00/FF).', 'target');
      let uid = '';
      for (let i = 0; i < 12; i++) uid += raw[i].toString(16).toUpperCase().padStart(2, '0');
      return { uid: uid, mcu: this.chip.mcu };
    }

    _requireConnected() {
      if (!this.probe) throw new StlinkError('Device not connected', 'state');
    }

    async flash(bytes) {
      this._requireConnected();
      if (!bytes || bytes.length === 0) throw new StlinkError('Firmware file is empty', 'argument');
      if (bytes.length > this.flashSize) throw new StlinkError('The firmware (' + bytes.length + ' bytes) does not fit into the ' + (this.flashSize / 1024) + ' KB flash of this MCU.', 'argument');
      const d = this.driver, p = this.probe;
      const report = (from, to) => (value, total) => this.progress(Math.round(from + (to - from) * value / total), 100);

      await p.hardReset();
      await p.halt();
      this.progress(0, 100);

      await d.prepare();

      this.log('Erasing flash...');
      await d.erase(bytes.length, report(0, 30));
      this.log('Flash erased. Writing firmware...');
      await d.program(bytes, report(30, 90));

      this.log('Verifying...');
      await this.verify(bytes, report(90, 100));
      this.progress(100, 100);

      this.log('Flashing complete. Resetting device...');
      await p.hardReset();
      if (this.chip.family !== 'c5') {
        await p.run(false);
      }
    }

    async verify(bytes, progress) {
      for (let off = 0; off < bytes.length; off += READ_CHUNK) {
        const n = Math.min(READ_CHUNK, bytes.length - off);
        const readLen = (n + 3) & ~3;
        const got = await this.probe.readMem(FLASH_BASE + off, readLen);
        for (let i = 0; i < n; i++) {
          if (got[i] !== bytes[off + i]) {
            throw new StlinkError('Verification failed at ' + hex(FLASH_BASE + off + i) + ' (read ' + hex(got[i], 2) + ', expected ' + hex(bytes[off + i], 2) + ').', 'verify');
          }
        }
        if (progress) progress(off + n, bytes.length);
      }
    }

    async massErase() {
      this._requireConnected();
      const d = this.driver, p = this.probe;
      await p.halt();
      this.log('Checking read protection...');
      const rdp = await this.readRdp();
      const level0 = this.chip.family === 'c5' ? 0xED : 0xAA;
      if (rdp.valid && rdp.value !== 0 && rdp.value !== level0) {
        throw new StlinkError('Read protection is active (RDP ' + hex(rdp.value, 2) + '). Removing it erases the chip and is only available in the Sniffy desktop app.', 'rdp');
      }
      this.log('Performing standard mass erase...');
      await d.massErase();
    }

    async readRdp() {
      const p = this.probe;
      switch (this.chip.family) {
        case 'f4': return { valid: true, value: ((await p.rd(0x40023C14)) >>> 8) & 0xFF };
        case 'l4': case 'g4': return { valid: true, value: (await p.rd(0x40022020)) & 0xFF };
        case 'f3': return { valid: true, value: (await p.rd(0x1FFFF800)) & 0xFF };
        case 'u5': return { valid: true, value: (await p.rd(0x40022040)) & 0xFF };
        case 'c5': return { valid: true, value: ((await p.rd(0x40022050)) >>> 8) & 0xFF };
        default: return { valid: false, value: 0 };
      }
    }

    async close() {
      const p = this.probe;
      this.probe = null;
      this.driver = null;
      if (!p) return;
      try {
        await p.exitDebug();
      } finally {
        await p.close();
      }
    }
  }

  const api = {
    StlinkProbe: StlinkProbe,
    StlinkFlasher: StlinkFlasher,
    StlinkError: StlinkError,
    CHIPS: CHIPS,
    LOADERS: { F3: LOADER_F3, F4: LOADER_F4, F4_LV: LOADER_F4_LV, L4: LOADER_L4 },
    STLINK_PIDS: STLINK_PIDS,
    FLASH_BASE: FLASH_BASE,
    SRAM_BASE: SRAM_BASE,
    isSupported: function () { return typeof navigator !== 'undefined' && !!navigator.usb; }
  };

  root.SniffyStlink = api;
  if (typeof module !== 'undefined' && module.exports) module.exports = api;
})(typeof globalThis !== 'undefined' ? globalThis : this);
