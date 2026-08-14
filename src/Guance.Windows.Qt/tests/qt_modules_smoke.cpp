#include "guance_qt_widgets.hpp"

#if defined(GUANCE_WINDOWS_QT_TEST_NETWORK)
#include "guance_qt_network.hpp"
#endif
#if defined(GUANCE_WINDOWS_QT_TEST_QML)
#include "guance_qt_qml.hpp"
#endif
#if defined(GUANCE_WINDOWS_QT_TEST_WEBENGINE)
#include "guance_qt_webengine.hpp"
#endif

#include <QApplication>

#include <cassert>

int main(int argc, char** argv) {
    QApplication application(argc, argv);
    guance::qt::AutomaticInstrumentationOptions options;
    assert(guance::qt::WidgetsInstrumentation::install(options));

#if defined(GUANCE_WINDOWS_QT_TEST_NETWORK)
    guance::qt::GuanceNetworkAccessManager network;
    assert(guance::qt::NetworkInstrumentation::install(options));
    guance::qt::NetworkInstrumentation::attach(&network);
    guance::qt::NetworkInstrumentation::detach(&network);
    guance::qt::NetworkInstrumentation::uninstall();
#endif

#if defined(GUANCE_WINDOWS_QT_TEST_QML)
    guance::qt::registerQmlTypes();
    assert(guance::qt::QmlInstrumentation::install(options));
    guance::qt::QmlInstrumentation::uninstall();
#endif

#if defined(GUANCE_WINDOWS_QT_TEST_WEBENGINE)
    guance::qt::WebEngineOptions web;
    web.allowedHosts = {QStringLiteral("app.example.com")};
    web.deniedHosts = {QStringLiteral("private.app.example.com")};
    web.shouldAttach = [](const QUrl& url) { return url.scheme() == QStringLiteral("https"); };
    guance::qt::WebEngineInstrumentation::configure(web);
    assert(!guance::qt::WebEngineInstrumentation::attach(nullptr));
    assert(guance::qt::WebEngineInstrumentation::install(options));
    guance::qt::WebEngineInstrumentation::uninstall();
#endif

    guance::qt::WidgetsInstrumentation::uninstall();
    return 0;
}
