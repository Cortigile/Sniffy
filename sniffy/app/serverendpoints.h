#ifndef SERVERENDPOINTS_H
#define SERVERENDPOINTS_H

#include <QString>
#include <QUrl>

#ifdef Q_OS_WASM
#include <emscripten/val.h>
#endif

// Where the Sniffy PHP scripts are reached from XHR/fetch.
//
// Desktop: always the production server. Browser: the page's own origin ("/scripts/..."),
// because the scripts send no CORS headers. Host the web app on sniffylab.com, or in development
// use spikes/wasm-webusb/dev_server.py, which proxies /scripts/ to the real server.
namespace ServerEndpoints {

inline QUrl script(const QString &name)
{
#ifdef Q_OS_WASM
    const QString origin = QString::fromStdString(
        emscripten::val::global("location")["origin"].as<std::string>());
    return QUrl(origin + QStringLiteral("/scripts/") + name);
#else
    return QUrl(QStringLiteral("https://sniffylab.com/scripts/") + name);
#endif
}

}

#endif // SERVERENDPOINTS_H
