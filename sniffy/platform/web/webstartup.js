// Startup bridge for the WebAssembly build (linked with --js-library).
//
// platform/web/shell.html owns window.sniffyStartup. When the website login fails it offers
// "Continue in demo"; that click has to reach C++ (MainWindow::continueInDemo), which reveals the
// workspace without a login. The callback is registered by C++ once the main window exists, so the
// button can never run code that is not ready.

mergeInto(LibraryManager.library, {

  sniffy_startup_init: function (onContinueInDemo) {
    window.sniffyStartup.continueInDemo = function () {
      {{{ makeDynCall('v', 'onContinueInDemo') }}}();
    };
  }

});
