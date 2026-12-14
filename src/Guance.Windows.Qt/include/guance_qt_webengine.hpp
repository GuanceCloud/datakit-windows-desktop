#pragma once

#include "guance_qt.hpp"

#include <QUrl>

#include <functional>

class QWebEnginePage;

namespace guance::qt {

struct WebEngineOptions {
    QStringList allowedHosts;
    QStringList deniedHosts;
    std::function<bool(const QUrl&)> shouldAttach;
    int maxMessageBytes = 1024 * 1024;
    int maxMessagesPerSecond = 1'000;
    bool sessionReplayEnabled = true;
};

/** Controls explicit and automatic Qt WebEngine Browser RUM attachment. */
class GUANCE_WINDOWS_QT_WEBENGINE_EXPORT WebEngineInstrumentation final {
public:
    static void configure(const WebEngineOptions& options);
    static WebEngineOptions options();
    static bool install(const AutomaticInstrumentationOptions& options = {});
    static void uninstall();
    static bool isInstalled();
    static bool attach(QWebEnginePage* page);
    static void detach(QWebEnginePage* page);
    static bool isAttached(QWebEnginePage* page);
};

} // namespace guance::qt
