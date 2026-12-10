'use strict';
// Simulated ST-Link (WebUSB device surface) driving a simulated STM32 target.
//
// The target models only what the flasher touches: core debug registers, SRAM, the flash array and
// the per-family flash controller (lock/unlock, erase, programming, status flags). The ST-Link side
// speaks the same command blocks as real hardware. The flash loader blobs are recognised by their
// bytes (there is no ARM emulator) and executed by a behavioural model.
//
// This validates sequencing, framing, address maths and error handling. It cannot validate the
// silicon itself: that needs a board (see WEB_BUILD.md).

// Works under Node (require) and in the browser (spikes/wasm-webusb/mock-usb.js loads it as a plain
// script after the app's SniffyStlink module is available).
const S = new Proxy({}, {
  get: function (_, key) { return (typeof require === 'function' ? require('../../../sniffy/platform/web/webstlink.js') : globalThis.SniffyStlink)[key]; }
});

const FLASH_BASE = 0x08000000;
const SRAM_BASE = 0x20000000;
const KEY1 = 0x45670123, KEY2 = 0xCDEF89AB;
const u32 = function (v) { return v >>> 0; };

class FlashController {
  constructor(target) {
    this.t = target;
    this.wrpPages = new Set();     // erase-granule indexes that refuse erase/program
    this.failUnlock = false;
    this.lockMask = u32(1 << 31);
    this.reset();
  }
  reset() { this.locked = true; this.keyStage = 0; this.cr = this.lockedCr(); this.sr = 0; this.busy = 0; this.pending = null; }
  lockedCr() { return 0; }
  setBusy(n) { this.busy = n || 2; }
  isBusy() { return this.busy > 0; }
  // Registers are polled: every SR read ages the busy state.
  readSr() { const v = this.sr | (this.busy > 0 ? this.busyBit : 0); if (this.busy > 0) this.busy--; return u32(v); }
  keyWrite(v) {
    if (this.failUnlock) return;
    if (this.keyStage === 0 && v === KEY1) this.keyStage = 1;
    else if (this.keyStage === 1 && v === KEY2) { this.locked = false; this.keyStage = 0; this.cr = u32(this.cr & ~this.lockMask); }
    else this.keyStage = 0;
  }
  eraseRange(off, len, tag) {
    const flash = this.t.flash;
    if (off < 0 || off + len > flash.length) { this.flagAddressError(); return false; }
    const first = Math.floor(off / this.wrpGranule), last = Math.floor((off + len - 1) / this.wrpGranule);
    for (let g = first; g <= last; g++) if (this.wrpPages.has(g)) { this.flagWrp(); return false; }
    flash.fill(0xFF, off, off + len);
    this.t.eraseLog.push({ tag: tag || '', off: off, len: len });
    return true;
  }
  programBytes(off, bytes) {
    const flash = this.t.flash;
    if (off < 0 || off + bytes.length > flash.length) { this.flagAddressError(); return false; }
    if (this.wrpPages.has(Math.floor(off / this.wrpGranule))) { this.flagWrp(); return false; }
    for (let i = 0; i < bytes.length; i++) flash[off + i] &= bytes[i];
    this.t.programLog.push({ off: off, len: bytes.length });
    return true;
  }
}

// ---- STM32F3 (0x40022000) ---------------------------------------------------------------------
class F3Controller extends FlashController {
  constructor(t) { super(t); this.busyBit = 1; this.wrpGranule = 0x800; this.regBase = 0x40022000; this.regSize = 0x400; this.ar = 0; this.lockMask = 1 << 7; }
  flagWrp() { this.sr |= 1 << 4; }
  flagAddressError() { this.sr |= 1 << 2; }
  lockedCr() { return 1 << 7; }
  readReg(off) {
    switch (off) {
      case 0x0C: return this.readSr();
      case 0x10: return u32(this.cr);
      case 0x14: return this.ar;
      default: return 0;
    }
  }
  writeReg(off, v) {
    switch (off) {
      case 0x04: this.keyWrite(v); break;
      case 0x0C: this.sr &= ~(v & 0x34); break;
      case 0x14: this.ar = v; break;
      case 0x10:
        if (this.locked) break;
        this.cr = v & ~(1 << 6);
        if (v & (1 << 7)) this.locked = true;
        if (v & (1 << 6)) {
          if (this.cr & 2) this.eraseRange(this.ar - FLASH_BASE, 0x800, 'page');
          else if (this.cr & 4) this.eraseRange(0, this.t.flash.length, 'mass');
          this.sr |= 1 << 5; this.setBusy(3);
        }
        break;
      default: break;
    }
  }
  busWrite(addr, bytes) {
    if (this.locked || !(this.cr & 1)) return;
    if (bytes.length !== 2) { this.sr |= 1 << 2; return; }
    const off = addr - FLASH_BASE;
    const cur = this.t.flash[off] | (this.t.flash[off + 1] << 8);
    if (cur !== 0xFFFF) { this.sr |= 1 << 2; return; }   // programming a non-erased halfword
    this.programBytes(off, bytes);
  }
  loaderError() { return (this.sr & 0x14) !== 0; }
}

// ---- STM32F4 (0x40023C00) ---------------------------------------------------------------------
class F4Controller extends FlashController {
  constructor(t) { super(t); this.busyBit = 1 << 16; this.wrpGranule = 0x4000; this.regBase = 0x40023C00; this.regSize = 0x400; }
  flagWrp() { this.sr |= 1 << 4; }
  flagAddressError() { this.sr |= 1 << 5; }
  lockedCr() { return u32(1 << 31); }
  sectorRange(n) {
    if (n < 4) return { off: n * 0x4000, len: 0x4000 };
    if (n === 4) return { off: 0x10000, len: 0x10000 };
    return { off: 0x20000 + (n - 5) * 0x20000, len: 0x20000 };
  }
  readReg(off) {
    switch (off) {
      case 0x0C: return this.readSr();
      case 0x10: return u32(this.cr);
      case 0x14: return this.t.optcr;
      default: return 0;
    }
  }
  writeReg(off, v) {
    switch (off) {
      case 0x04: this.keyWrite(v); break;
      case 0x0C: this.sr &= ~(v & 0xF1); break;
      case 0x10:
        if (this.locked) break;
        this.cr = u32(v & ~(1 << 16));
        if (u32(v) & 0x80000000) this.locked = true;
        if (v & (1 << 16)) {
          if ((this.cr & 1) && (this.cr & 6)) { this.sr |= 1 << 7; break; }   // PG together with SER/MER
          if (this.cr & 2) {
            const r = this.sectorRange((this.cr >> 3) & 0xF);
            this.eraseRange(r.off, r.len, 'sector');
          } else if (this.cr & 4) this.eraseRange(0, this.t.flash.length, 'mass');
          this.sr |= 1; this.setBusy(3);
        }
        break;
      default: break;
    }
  }
  busWrite(addr, bytes) {
    if (this.locked || !(this.cr & 1)) return;
    if (this.isBusy()) { this.sr |= 1 << 7; return; }
    const psize = (this.cr >> 8) & 3;
    const width = bytes.length;
    if ((width === 4 && psize < 2) || (width === 2 && psize < 1) || width > 4) { this.sr |= 1 << 6; return; }
    this.programBytes(addr - FLASH_BASE, bytes);
  }
  loaderError() { return false; }
}

// ---- STM32L4 / G4 (0x40022000, KEYR +8, SR +0x10, CR +0x14) ----------------------------------
class L4G4Controller extends FlashController {
  constructor(t) {
    super(t);
    this.busyBit = 1 << 16; this.wrpGranule = 0x800; this.regBase = 0x40022000; this.regSize = 0x400;
    this.isG4 = t.chip.family === 'g4';
  }
  flagWrp() { this.sr |= 1 << 4; }
  flagAddressError() { this.sr |= 1 << 5; }
  lockedCr() { return u32(1 << 31); }
  dbank() { return this.isG4 ? ((this.t.optr >>> 22) & 1) === 1 : ((this.t.optr >>> 21) & 1) === 1; }
  pageAddress() {
    const pnb = (this.cr >> 3) & (this.isG4 ? 0x7F : 0xFF);
    const bker = (this.cr >> 11) & 1;
    const size = this.t.flash.length;
    if (this.isG4) {
      if (this.dbank()) return { off: bker * (size / 2) + pnb * 0x800, len: 0x800 };
      return { off: pnb * 0x1000, len: 0x1000 };
    }
    return { off: (pnb | (bker << 8)) * 0x800, len: 0x800 };
  }
  readReg(off) {
    switch (off) {
      case 0x10: return this.readSr();
      case 0x14: return u32(this.cr);
      case 0x20: return this.t.optr;
      default: return 0;
    }
  }
  writeReg(off, v) {
    switch (off) {
      case 0x08: this.keyWrite(v); break;
      case 0x10: this.sr &= ~(v & 0x3FB); break;
      case 0x14:
        if (this.locked) break;
        this.cr = u32(v & ~(1 << 16));
        if (u32(v) & 0x80000000) this.locked = true;
        if (v & (1 << 16)) {
          if (this.cr & 1) { this.sr |= 1 << 7; break; }
          if (this.cr & 2) { const r = this.pageAddress(); this.eraseRange(r.off, r.len, 'page'); }
          else if (this.cr & ((1 << 2) | (1 << 15))) this.eraseRange(0, this.t.flash.length, 'mass');
          this.sr |= 1; this.setBusy(3);
        }
        break;
      default: break;
    }
  }
  busWrite(addr, bytes) {
    if (this.locked || !(this.cr & 1)) return;
    if (this.cr & ((1 << 1) | (1 << 2) | (1 << 15) | (1 << 18))) { this.sr |= 1 << 7; return; } // PER/MER/FSTPG with PG
    if (this.isBusy()) { this.sr |= 1 << 7; return; }
    if (bytes.length !== 4) { this.sr |= 1 << 6; return; }
    if (!this.pending) {
      if (addr & 7) { this.sr |= 1 << 5; return; }
      this.pending = { addr: addr, data: bytes.slice() };
      return;
    }
    if (addr !== this.pending.addr + 4) { this.sr |= 1 << 7; this.pending = null; return; }
    const both = new Uint8Array(8);
    both.set(this.pending.data, 0); both.set(bytes, 4);
    const off = this.pending.addr - FLASH_BASE;
    this.pending = null;
    for (let i = 0; i < 8; i++) if (this.t.flash[off + i] !== 0xFF && both[i] !== this.t.flash[off + i]) { this.sr |= 1 << 3; return; }
    this.programBytes(off, both);
    this.setBusy(2);
  }
  loaderError() { return false; }
}

// ---- STM32U5, TrustZone off (0x40022000, NSKEYR +8, NSSR +0x20, NSCR +0x28) -------------------
class U5Controller extends FlashController {
  constructor(t) { super(t); this.busyBit = 1 << 16; this.wrpGranule = 0x2000; this.regBase = 0x40022000; this.regSize = 0x400; }
  flagWrp() { this.sr |= 1 << 4; }
  flagAddressError() { this.sr |= 1 << 5; }
  lockedCr() { return u32(1 << 31); }
  readReg(off) {
    switch (off) {
      case 0x20: return this.readSr();
      case 0x28: return u32(this.cr);
      case 0x40: return this.t.optr;
      default: return 0;
    }
  }
  writeReg(off, v) {
    switch (off) {
      case 0x08: this.keyWrite(v); break;
      case 0x20: this.sr &= ~(v & 0x20FB); break;
      case 0x28:
        if (this.locked) break;
        this.cr = u32(v & ~(1 << 16));
        if (u32(v) & 0x80000000) this.locked = true;
        if (v & (1 << 16)) {
          if (this.cr & 1) { this.sr |= 1 << 7; break; }
          if (this.cr & 2) {
            const pnb = (this.cr >> 3) & 0xFF, bker = (this.cr >> 11) & 1;
            const half = this.t.flash.length / 2;
            this.eraseRange((bker ? half : 0) + pnb * 0x2000, 0x2000, 'page');
          } else if (this.cr & ((1 << 2) | (1 << 15))) this.eraseRange(0, this.t.flash.length, 'mass');
          this.sr |= 1; this.setBusy(3);
        }
        break;
      default: break;
    }
  }
  busWrite(addr, bytes) {
    if (this.locked || !(this.cr & 1)) return;
    if (this.cr & ((1 << 1) | (1 << 2) | (1 << 15))) { this.sr |= 1 << 7; return; }
    if (this.isBusy()) { this.sr |= 1 << 7; return; }
    if (bytes.length !== 4) { this.sr |= 1 << 6; return; }
    if (!this.pending) {
      if (addr & 15) { this.sr |= 1 << 5; return; }
      this.pending = { addr: addr, words: [bytes.slice()] };
      return;
    }
    if (addr !== this.pending.addr + 4 * this.pending.words.length) { this.sr |= 1 << 7; this.pending = null; return; }
    this.pending.words.push(bytes.slice());
    if (this.pending.words.length < 4) return;
    const quad = new Uint8Array(16);
    this.pending.words.forEach(function (w, i) { quad.set(w, i * 4); });
    const off = this.pending.addr - FLASH_BASE;
    this.pending = null;
    for (let i = 0; i < 16; i++) if (this.t.flash[off + i] !== 0xFF && quad[i] !== this.t.flash[off + i]) { this.sr |= 1 << 3; return; }
    this.programBytes(off, quad);
    this.setBusy(2);
  }
  loaderError() { return false; }
}

// ---- STM32C5 (0x40022000, KEYR +4, SR +0x20, CR +0x28, CCR +0x30, OPTSR +0x50/0x54) -----------
class C5Controller extends FlashController {
  constructor(t) {
    super(t);
    this.busyBit = 1; this.wrpGranule = 0x2000; this.regBase = 0x40022000; this.regSize = 0x400;
    this.optsrPrg = t.optsr; this.optionLocked = true; this.optKeyStage = 0; this.lockMask = 1;
  }
  flagWrp() { this.sr |= 1 << 17; }
  flagAddressError() { this.sr |= 1 << 18; }
  lockedCr() { return 1; }
  readReg(off) {
    switch (off) {
      case 0x20: return this.readSr();
      case 0x28: return u32(this.cr);
      case 0x50: return this.t.optsr;
      case 0x54: return this.optsrPrg;
      default: return 0;
    }
  }
  writeReg(off, v) {
    switch (off) {
      case 0x04: this.keyWrite(v); break;
      case 0x0C:
        if (this.optKeyStage === 0 && v === 0x08192A3B) this.optKeyStage = 1;
        else if (this.optKeyStage === 1 && v === 0x4C5D6E7F) { this.optionLocked = false; this.optKeyStage = 0; }
        else this.optKeyStage = 0;
        break;
      case 0x1C:
        if (!this.optionLocked && (v & 2)) this.t.optsr = this.optsrPrg;
        break;
      case 0x30: this.sr &= ~(v & 0x1F0000); break;
      case 0x54: if (!this.optionLocked) this.optsrPrg = u32(v); break;
      case 0x28:
        if (this.locked) break;
        this.cr = u32(v & ~(1 << 5));
        if (v & 1) this.locked = true;
        if (v & (1 << 5)) {
          if (this.cr & (1 << 1)) { this.sr |= 1 << 18; break; }          // PG together with erase
          if (this.cr & (1 << 2)) {
            const pnb = (this.cr >> 6) & 0x7F, bksel = (this.cr >>> 31) & 1;
            const single = ((this.t.optsr >>> 30) & 1) === 1, swap = ((this.t.optsr >>> 31) & 1) === 1;
            const half = this.t.flash.length / 2;
            const off = single ? pnb * 0x2000 : (((bksel === 1) !== swap) ? half : 0) + pnb * 0x2000;
            this.eraseRange(off, 0x2000, 'page');
          } else if (this.cr & (1 << 15)) this.eraseRange(0, this.t.flash.length, 'mass');
          this.sr |= 1 << 16; this.setBusy(3);
        }
        break;
      default: break;
    }
  }
  busWrite(addr, bytes) {
    // The controller latches four words and programs a 128-bit row.
    if (this.locked || !(this.cr & (1 << 1))) return;
    if (this.cr & ((1 << 2) | (1 << 3) | (1 << 15))) { this.sr |= 1 << 18; return; }
    if (this.isBusy()) { this.sr |= 1 << 19; return; }
    if (bytes.length !== 4) { this.sr |= 1 << 20; return; }
    if (!this.pending) {
      if (addr & 15) { this.sr |= 1 << 20; return; }
      this.pending = { addr: addr, words: [bytes.slice()] };
      return;
    }
    if (addr !== this.pending.addr + 4 * this.pending.words.length) { this.sr |= 1 << 20; this.pending = null; return; }
    this.pending.words.push(bytes.slice());
    if (this.pending.words.length < 4) return;
    const row = new Uint8Array(16);
    this.pending.words.forEach(function (w, i) { row.set(w, i * 4); });
    const off = this.pending.addr - FLASH_BASE;
    this.pending = null;
    for (let i = 0; i < 16; i++) if (this.t.flash[off + i] !== 0xFF && row[i] !== this.t.flash[off + i]) { this.sr |= 1 << 18; return; }
    this.programBytes(off, row);
    this.setBusy(2);
  }
  loaderError() { return false; }
}

const CONTROLLERS = { f3: F3Controller, f4: F4Controller, l4: L4G4Controller, g4: L4G4Controller, u5: U5Controller, c5: C5Controller };

// ---------------------------------------------------------------------------------------------
class SimTarget {
  // opts: { chipId, flashKb, optr, optsr, optcr, f3ob, voltageMv, uid }
  constructor(opts) {
    const chip = S.CHIPS[opts.chipId];
    this.chip = chip;
    this.chipId = opts.chipId;
    this.flashKb = opts.flashKb;
    this.flash = new Uint8Array(opts.flashKb * 1024);
    for (let i = 0; i < this.flash.length; i++) this.flash[i] = (i * 31 + 7) & 0xFF;   // "old firmware"
    this.sram = new Uint8Array(chip.sramSize);
    this.uid = opts.uid || Uint8Array.from([0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77, 0x88, 0x99, 0xAA, 0xBB, 0xCC]);
    this.optr = opts.optr !== undefined ? opts.optr : 0xAA;
    this.optsr = opts.optsr !== undefined ? opts.optsr : (0xED << 8);
    this.optcr = opts.optcr !== undefined ? opts.optcr : (0xAA << 8);
    this.f3ob = opts.f3ob !== undefined ? opts.f3ob : 0xAA;
    this.voltageMv = opts.voltageMv || 3300;
    this.regs = new Uint32Array(17);
    this.debugEn = false; this.halted = false; this.maskInts = false;
    this.dfsr = 0; this.cfsr = 0; this.hfsr = 0;
    this.eraseLog = []; this.programLog = [];
    this.runs = 0; this.loaderRuns = 0; this.lastLoader = null; this.resetCount = 0;
    this.cpuid = chip.cpu === 'M33' ? 0x411FD210 : 0x410FC241;
    this.fc = new CONTROLLERS[chip.family](this);
  }

  coreId() { return this.chip.cpu === 'M33' ? 0x0BE02477 : 0x2BA01477; }

  dhcsr() {
    return u32((this.debugEn ? 1 : 0) | (this.halted ? 2 | (1 << 17) : 0) | (this.maskInts ? 8 : 0) | (1 << 16));
  }

  read32(addr) {
    addr = u32(addr);
    if (addr === 0xE000ED00) return this.cpuid;
    if (addr === 0xE000EDF0) return this.dhcsr();
    if (addr === 0xE000ED30) return this.dfsr;
    if (addr === 0xE000ED28) return this.cfsr;
    if (addr === 0xE000ED2C) return this.hfsr;
    if (this.chip.cpu === 'M33') {
      // C5 reports its id only at the H5-style address, which exercises the fallback.
      if (addr === 0xE0044000) return this.chip.family === 'c5' ? 0 : u32(this.chipId | (0x1000 << 16));
      if (addr === 0x44024000) return this.chip.family === 'c5' ? u32(this.chipId | (0x1000 << 16)) : 0;
    } else if (addr === 0xE0042000) return u32(this.chipId | (0x1001 << 16));
    if ((addr & ~3) === (this.chip.flashSizeReg & ~3)) return (this.chip.flashSizeReg & 2) ? u32(this.flashKb << 16) : this.flashKb;
    if (addr >= this.chip.uidBase && addr < this.chip.uidBase + 12) {
      const o = addr - this.chip.uidBase;
      return u32(this.uid[o] | (this.uid[o + 1] << 8) | (this.uid[o + 2] << 16) | (this.uid[o + 3] << 24));
    }
    if (addr === 0x1FFFF800) return this.f3ob;
    if (addr >= FLASH_BASE && addr < FLASH_BASE + this.flash.length) {
      const o = addr - FLASH_BASE;
      return u32(this.flash[o] | (this.flash[o + 1] << 8) | (this.flash[o + 2] << 16) | (this.flash[o + 3] << 24));
    }
    if (addr >= SRAM_BASE && addr < SRAM_BASE + this.sram.length) {
      const o = addr - SRAM_BASE;
      return u32(this.sram[o] | (this.sram[o + 1] << 8) | (this.sram[o + 2] << 16) | (this.sram[o + 3] << 24));
    }
    if (addr >= this.fc.regBase && addr < this.fc.regBase + this.fc.regSize) return u32(this.fc.readReg(addr - this.fc.regBase));
    return 0;
  }

  write32(addr, v) {
    addr = u32(addr); v = u32(v);
    if (addr === 0xE000EDF0) {
      if ((v >>> 16) !== 0xA05F) return;
      const wasHalted = this.halted;
      this.debugEn = !!(v & 1); this.maskInts = !!(v & 8);
      if (v & 2) this.halted = true;
      else if (wasHalted) { this.halted = false; this.run(); }
      return;
    }
    if (addr === 0xE000ED30) { this.dfsr &= ~v; return; }
    if (addr === 0xE000ED28) { this.cfsr &= ~v; return; }
    if (addr === 0xE000ED2C) { this.hfsr &= ~v; return; }
    if (addr >= FLASH_BASE && addr < FLASH_BASE + this.flash.length) {
      this.fc.busWrite(addr, Uint8Array.of(v & 0xFF, (v >>> 8) & 0xFF, (v >>> 16) & 0xFF, (v >>> 24) & 0xFF));
      return;
    }
    if (addr >= SRAM_BASE && addr < SRAM_BASE + this.sram.length) {
      const o = addr - SRAM_BASE;
      this.sram[o] = v & 0xFF; this.sram[o + 1] = (v >>> 8) & 0xFF; this.sram[o + 2] = (v >>> 16) & 0xFF; this.sram[o + 3] = (v >>> 24) & 0xFF;
      return;
    }
    if (addr >= this.fc.regBase && addr < this.fc.regBase + this.fc.regSize) this.fc.writeReg(addr - this.fc.regBase, v);
  }

  readBytes(addr, len) {
    const out = new Uint8Array(len);
    for (let i = 0; i < len; i += 4) {
      const w = this.read32(addr + i);
      out[i] = w & 0xFF; out[i + 1] = (w >>> 8) & 0xFF; out[i + 2] = (w >>> 16) & 0xFF; out[i + 3] = (w >>> 24) & 0xFF;
    }
    return out;
  }

  writeBytes(addr, bytes) {
    for (let i = 0; i < bytes.length; i += 4) {
      this.write32(addr + i, bytes[i] | (bytes[i + 1] << 8) | (bytes[i + 2] << 16) | (bytes[i + 3] << 24));
    }
  }

  resetSys() {
    this.resetCount++;
    this.fc.reset();
    this.maskInts = false;
    this.halted = this.debugEn;     // ST-Link resets with the vector catch armed while debugging
  }

  matchLoader() {
    const names = Object.keys(S.LOADERS);
    for (let n = 0; n < names.length; n++) {
      const blob = S.LOADERS[names[n]];
      let same = true;
      for (let i = 0; i < blob.length && same; i++) if (this.sram[i] !== blob[i]) same = false;
      if (same) return names[n];
    }
    return null;
  }

  // Behavioural model of the flash loader blobs; any other code is simply "firmware running".
  run() {
    this.runs++;
    if (this.regs[15] !== SRAM_BASE) return;
    const kind = this.matchLoader();
    if (!kind) return;
    if (!((this.regs[16] >>> 24) & 1)) { this.halted = true; this.hfsr |= 1 << 30; return; }   // ARM state: hard fault
    const step = { F3: 2, F4: 4, F4_LV: 1, L4: 8 }[kind];
    let src = this.regs[0], dst = this.regs[1], count = this.regs[2] | 0;
    while (count > 0) {
      if (kind === 'F3' && this.fc.loaderError()) break;
      const chunk = new Uint8Array(step);
      for (let i = 0; i < step; i++) chunk[i] = this.sram[src - SRAM_BASE + i];
      if (kind === 'L4') {
        this.fc.busWrite(dst, chunk.slice(0, 4));
        this.fc.busWrite(dst + 4, chunk.slice(4, 8));
      } else {
        this.fc.busWrite(dst, chunk);
      }
      while (this.fc.isBusy()) this.fc.busy--;    // the loader polls BSY
      src += step; dst += step; count -= step;
    }
    this.regs[2] = count >>> 0;
    this.regs[15] = SRAM_BASE + S.LOADERS[kind].length - 6;
    this.halted = true;
    this.loaderRuns++;
    this.lastLoader = kind;
  }
}

// ---------------------------------------------------------------------------------------------
class SimStlink {
  // opts: { gen, pid, jtagV, mode, waitResponses, failCommands, claimError }
  constructor(target, opts) {
    opts = opts || {};
    this.t = target;
    this.gen = opts.gen || 3;
    this.pid = opts.pid || (this.gen === 3 ? 0x374E : 0x374B);
    this.jtagV = opts.jtagV !== undefined ? opts.jtagV : (this.gen === 3 ? 10 : 37);
    this.mode = opts.mode !== undefined ? opts.mode : 1;
    this.vendorId = 0x0483; this.productId = this.pid;
    this.serialNumber = '003D003F3137510133333639';
    this.productName = 'STM32 STLink';
    this.opened = false; this.claimed = new Set();
    this.out = [];
    this.expectData = null;
    this.log = [];
    this.waitResponses = opts.waitResponses || 0;   // AP_WAIT replies before commands succeed
    this.failCommands = opts.failCommands || {};
    this.claimError = opts.claimError || null;
    this.exitedDfu = false;
    this.stats = { out: 0, in: 0 };
    this.configuration = {
      interfaces: [
        { interfaceNumber: 0, alternates: [{ interfaceClass: 0xFF, endpoints: [
          { endpointNumber: 1, direction: 'in', type: 'bulk', packetSize: 512 },
          { endpointNumber: 1, direction: 'out', type: 'bulk', packetSize: 512 },
          { endpointNumber: 2, direction: 'in', type: 'bulk', packetSize: 512 }] }] },
        { interfaceNumber: 1, alternates: [{ interfaceClass: 0x08, endpoints: [
          { endpointNumber: 3, direction: 'in', type: 'bulk', packetSize: 512 },
          { endpointNumber: 3, direction: 'out', type: 'bulk', packetSize: 512 }] }] }
      ]
    };
  }

  async open() { this.opened = true; }
  async close() { this.opened = false; }
  async selectConfiguration() {}
  async claimInterface(n) {
    if (this.claimError) { const e = new Error(this.claimError); e.name = 'NetworkError'; throw e; }
    this.claimed.add(n);
  }
  async releaseInterface(n) { this.claimed.delete(n); }
  async clearHalt() {}

  async transferOut(ep, data) {
    this.stats.out++;
    const bytes = new Uint8Array(data.byteLength);
    bytes.set(new Uint8Array(data.buffer, data.byteOffset, data.byteLength));
    if (this.expectData) {
      const x = this.expectData;
      x.chunks.push(bytes); x.got += bytes.length;
      if (x.got >= x.len) {
        const all = new Uint8Array(x.len); let o = 0;
        x.chunks.forEach(function (c) { all.set(c, o); o += c.length; });
        this.expectData = null;
        this.t.writeBytes(x.addr, all);
      }
      return { status: 'ok', bytesWritten: bytes.length };
    }
    this.command(bytes);
    return { status: 'ok', bytesWritten: bytes.length };
  }

  async transferIn(ep, len) {
    this.stats.in++;
    if (!this.out.length) throw new Error('SimStlink: transferIn with no pending reply (len ' + len + ')');
    let next = this.out.shift();
    if (next.truncatable) next = next.subarray(0, len);
    if (next.length > len) throw new Error('SimStlink: reply of ' + next.length + ' bytes does not fit the requested ' + len);
    return { status: 'ok', data: new DataView(next.buffer, next.byteOffset, next.byteLength) };
  }

  reply(bytes) { this.out.push(Uint8Array.from(bytes)); }
  word(v) { return [v & 0xFF, (v >>> 8) & 0xFF, (v >>> 16) & 0xFF, (v >>> 24) & 0xFF]; }
  dword(c, o) { return u32(c[o] | (c[o + 1] << 8) | (c[o + 2] << 16) | (c[o + 3] << 24)); }

  command(c) {
    const t = this.t;
    const op = c[0];
    this.log.push(op === 0xF2 ? 'F2:' + c[1].toString(16) : op.toString(16));
    if (op === 0xF1) {
      if (this.gen === 3) this.reply([0x30, 0, this.vendorId & 0xFF, this.vendorId >> 8, this.pid & 0xFF, this.pid >> 8]);
      else {
        const j = this.jtagV;
        this.reply([(2 << 4) | (j >> 2), ((j & 3) << 6) | 7, this.vendorId & 0xFF, this.vendorId >> 8, this.pid & 0xFF, this.pid >> 8]);
      }
      return;
    }
    if (op === 0xFB) { this.reply([3, 0, this.jtagV, 0, 0, 0, 0, 0, this.vendorId & 0xFF, this.vendorId >> 8, this.pid & 0xFF, this.pid >> 8]); return; }
    if (op === 0xF5) { this.reply([this.mode, 0]); return; }
    if (op === 0xF3) { this.exitedDfu = true; return; }
    if (op === 0xF7) { this.reply([...this.word(1000), ...this.word(Math.round(t.voltageMv * 1000 / 2400))]); return; }
    if (op !== 0xF2) throw new Error('SimStlink: unknown command ' + op.toString(16));

    const sub = c[1];
    if (this.waitResponses > 0 && [0x36, 0x35, 0x33, 0x34, 0x32, 0x3C].indexOf(sub) >= 0) {
      this.waitResponses--;
      this.reply([0x10, 0]);
      return;
    }
    if (this.failCommands[sub]) {
      const r = Uint8Array.from([this.failCommands[sub], 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0]);
      r.truncatable = true;
      this.out.push(r);
      return;
    }
    switch (sub) {
      case 0x30: this.mode = 2; this.reply([0x80, 0]); break;
      case 0x31: this.reply([0x80, 0, 0, 0, ...this.word(t.coreId()), 0, 0, 0, 0]); break;
      case 0x36: this.reply([0x80, 0, 0, 0, ...this.word(t.read32(this.dword(c, 2)))]); break;
      case 0x35: t.write32(this.dword(c, 2), this.dword(c, 6)); this.reply([0x80, 0]); break;
      case 0x07: this.reply(t.readBytes(this.dword(c, 2), c[6] | (c[7] << 8))); break;
      case 0x08: this.expectData = { addr: this.dword(c, 2), len: c[6] | (c[7] << 8), got: 0, chunks: [] }; break;
      case 0x3E: this.reply([0x80, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0]); break;
      case 0x3B: this.reply([0x80, 0]); break;
      case 0x33:
        if (!t.halted) { this.reply([0x12, 0, 0, 0, 0, 0, 0, 0]); break; }
        this.reply([0x80, 0, 0, 0, ...this.word(t.regs[c[2]])]);
        break;
      case 0x34:
        if (!t.halted) { this.reply([0x12, 0]); break; }
        t.regs[c[2]] = this.dword(c, 3);
        this.reply([0x80, 0]);
        break;
      case 0x32: t.resetSys(); this.reply([0x80, 0]); break;
      case 0x3C: this.reply([0x80, 0]); break;
      case 0x21: this.mode = 1; break;
      default: throw new Error('SimStlink: unknown debug command ' + sub.toString(16));
    }
  }
}

// A WebUSB-like object exposing a fixed list of devices.
function simUsb(devices, requestable) {
  return {
    getDevices: async function () { return devices; },
    requestDevice: async function () {
      if (!requestable || !requestable.length) { const e = new Error('No device selected'); e.name = 'NotFoundError'; throw e; }
      return requestable[0];
    }
  };
}

const exported = { SimTarget, SimStlink, simUsb, FLASH_BASE, SRAM_BASE };
if (typeof module !== 'undefined' && module.exports) module.exports = exported;
else globalThis.SniffySim = exported;
