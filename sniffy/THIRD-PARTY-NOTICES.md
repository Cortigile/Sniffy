# Third-Party Notices

Sniffy uses the following third-party libraries in its distributed desktop builds.
Copies of the license texts listed below are included with the packaged application.

---

## libusb

- **Bundled version**: 1.0.29
- **License**: GNU Lesser General Public License v2.1 or later (LGPL-2.1-or-later)
- **Project**: https://libusb.info
- **Corresponding source code**: https://github.com/libusb/libusb/tree/v1.0.29
- **Copyright**: Copyright © 2001 Johannes Erdfelt, Copyright © 2007-2008 Daniel Drake, Copyright © 2012 Pete Batard, Copyright © 2012-2023 Nathan Hjelm, Copyright © 2014-2020 Chris Dickens
- **Full license text**: [third-party-licenses/libusb-LGPL-2.1.txt](third-party-licenses/libusb-LGPL-2.1.txt)

This distribution uses the unmodified upstream libusb library as a separate dynamic library.

---

## stlink

- **Base version**: [1.8.0](https://github.com/stlink-org/stlink/tree/40948aa3de78778f51af02d795327ac20fa385d3)
- **Linux release ref**: [5ec9d51ac2da3686b243ac88c93dec4b982f7923](https://github.com/stlink-org/stlink/tree/5ec9d51ac2da3686b243ac88c93dec4b982f7923) (post-1.8.0, with STM32C5 support)
- **License**: BSD 3-Clause License
- **Project**: https://github.com/stlink-org/stlink
- **Copyright**: Copyright (c) 2020, stlink-org
- **Full license text**: [third-party-licenses/stlink-BSD-3-Clause.txt](third-party-licenses/stlink-BSD-3-Clause.txt)

Linux releases link the pinned upstream stlink library statically against the matching bundled headers.

The WebAssembly (browser) build does not link the stlink library. Its WebUSB flasher
(`platform/web/webstlink.js`) is an independent JavaScript implementation of the ST-Link protocol and
STM32 flash sequences that follows the stlink sources listed above and embeds the Thumb flash loader
byte sequences from stlink's `flash_loader.c` unchanged; the same BSD 3-Clause license applies to
those parts.

---

## tinyexpr

- **Bundled version**: Vendored snapshot (upstream version not declared in the bundled source files)
- **License**: zlib License
- **Project**: http://CodePlea.com
- **Copyright**: Copyright (c) 2015-2020 Lewis Van Winkle
- **Full license text**: [third-party-licenses/tinyexpr-zlib.txt](third-party-licenses/tinyexpr-zlib.txt)

This distribution includes a vendored copy of tinyexpr compiled into the application for scope math expression evaluation.
