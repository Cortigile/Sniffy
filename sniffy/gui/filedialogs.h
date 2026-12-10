#ifndef FILEDIALOGS_H
#define FILEDIALOGS_H

#include <QDebug>
#include <QFileDialog>
#include <QString>

// Single entry point for path-based file dialogs.
//
// Static QFileDialog calls run a nested event loop, which Qt for WebAssembly cannot do (calling
// them aborts the whole app). In the browser build these return an empty path, which every caller
// already treats as "cancelled". A browser file-picker/download backend plugs in here later.
namespace FileDialogs {

inline QString getOpenFileName(QWidget *parent, const QString &caption, const QString &dir, const QString &filter)
{
#ifdef Q_OS_WASM
    Q_UNUSED(parent) Q_UNUSED(dir) Q_UNUSED(filter)
    qWarning() << "File dialogs are not available in the browser build yet:" << caption;
    return QString();
#else
    return QFileDialog::getOpenFileName(parent, caption, dir, filter);
#endif
}

inline QString getSaveFileName(QWidget *parent, const QString &caption, const QString &dir, const QString &filter)
{
#ifdef Q_OS_WASM
    Q_UNUSED(parent) Q_UNUSED(dir) Q_UNUSED(filter)
    qWarning() << "File dialogs are not available in the browser build yet:" << caption;
    return QString();
#else
    return QFileDialog::getSaveFileName(parent, caption, dir, filter);
#endif
}

}

#endif // FILEDIALOGS_H
