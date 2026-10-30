#include "guance_qt_webengine.hpp"
#include "../src/guance_qt_internal.hpp"

#include <QApplication>
#include <QEventLoop>
#include <QJsonArray>
#include <QJsonDocument>
#include <QTemporaryDir>
#include <QTimer>
#include <QWebEnginePage>
#include <QWebEngineView>

#include <cassert>

namespace {
QVariant evaluate(QWebEnginePage& page, const QString& source) {
    QEventLoop loop;
    QTimer timeout;
    timeout.setSingleShot(true);
    QObject::connect(&timeout, &QTimer::timeout, &loop, &QEventLoop::quit);
    QVariant result;
    bool completed = false;
    page.runJavaScript(source, [&](const QVariant& value) {
        result = value;
        completed = true;
        loop.quit();
    });
    timeout.start(10'000);
    loop.exec();
    assert(completed);
    return result;
}
}

int main(int argc, char** argv) {
    QApplication application(argc, argv);
    QTemporaryDir cache;
    assert(cache.isValid());
    guance::qt::WebEngineOptions web;
    web.allowedHosts = QStringList{QStringLiteral("app.example.com")};
    guance::qt::WebEngineInstrumentation::configure(web);

    QWebEngineView view;
    QWebEnginePage page;
    view.setPage(&page);
    QEventLoop loading;
    QTimer timeout;
    timeout.setSingleShot(true);
    bool loaded = false;
    QObject::connect(&timeout, &QTimer::timeout, &loading, &QEventLoop::quit);
    QObject::connect(&page, &QWebEnginePage::loadFinished, &loading, [&](bool ok) {
        loaded = ok;
        loading.quit();
    });
    page.setHtml(QStringLiteral("<html><title>Qt split smoke</title><button id='probe'>Probe</button></html>"),
                 QUrl(QStringLiteral("https://app.example.com/")));
    timeout.start(15'000);
    loading.exec();
    assert(loaded);

    auto& sdk = guance::qt::Sdk::instance();
    for (const bool replayEnabled : {false, true}) {
        guance::qt::Config config;
        config.datakitUrl = QStringLiteral("http://127.0.0.1:1");
        config.rumAppId = QStringLiteral("qt-webengine-split-smoke");
        config.cachePath = cache.path();
        config.enableAppLaunchTracking = false;
        config.sessionReplayEnabled = replayEnabled;
        assert(sdk.initialize(config));
        assert(guance::qt::WebEngineInstrumentation::install({}));
        assert(guance::qt::WebEngineInstrumentation::attach(&page));
        const QString capabilities = evaluate(page, QStringLiteral(
            "window.FTWebViewJavascriptBridge.getCapabilities()")).toString();
        const auto values = QJsonDocument::fromJson(capabilities.toUtf8());
        assert(values.isArray());
        const bool expected = replayEnabled && GUANCE_WINDOWS_QT_TEST_REPLAY;
        assert(values.array().contains(QStringLiteral("records")) == expected);
        const int slot = view.property(guance::qt::detail::replayWebViewSlotProperty).toInt();
        assert((slot > 0) == expected);

        // Drain the initial fallback View before counting exactly one click.
        QEventLoop initialCollection;
        QTimer::singleShot(350, &initialCollection, &QEventLoop::quit);
        initialCollection.exec();
        const auto before = sdk.diagnostics().value(QStringLiteral("rumEventsEnqueued")).toLongLong();
        evaluate(page, QStringLiteral("document.getElementById('probe').click()"));
        QEventLoop collecting;
        QTimer::singleShot(350, &collecting, &QEventLoop::quit);
        collecting.exec();
        assert(sdk.diagnostics().value(QStringLiteral("rumEventsEnqueued")).toLongLong() == before + 1);
        guance::qt::WebEngineInstrumentation::detach(&page);
        assert(!view.property(guance::qt::detail::replayWebViewSlotProperty).isValid());
        evaluate(page, QStringLiteral("true"));
        assert(guance::qt::WebEngineInstrumentation::attach(&page));
        assert(view.property(guance::qt::detail::replayWebViewSlotProperty).toInt() == slot);
        guance::qt::WebEngineInstrumentation::detach(&page);
        evaluate(page, QStringLiteral("true"));
        guance::qt::WebEngineInstrumentation::uninstall();
        sdk.shutdown();
    }
    return 0;
}
