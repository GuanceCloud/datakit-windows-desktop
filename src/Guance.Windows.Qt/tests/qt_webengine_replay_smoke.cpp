#include "guance_qt_webengine.hpp"
#include "../src/guance_qt_internal.hpp"

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QLabel>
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

void pump(int milliseconds) {
    QEventLoop loop;
    QTimer::singleShot(milliseconds, &loop, &QEventLoop::quit);
    loop.exec();
}

int checkConfiguredPage(const QUrl& url, const QString& output, const QUrl& intake) {
    if (!url.isValid() || (url.scheme() != "http" && url.scheme() != "https") ||
        intake.scheme() != "http" || intake.host() != "127.0.0.1" || !QDir().mkpath(output)) return 2;
    QTemporaryDir cache;
    guance::qt::Config config;
    config.cachePath = cache.path();
    config.rumAppId = "webview-visual-test";
    config.datakitUrl = intake.toString();
    config.sessionReplayEnabled = true;
    config.sessionReplaySampleRate = 1;
    config.flushIntervalMs = 1000;
    auto& sdk = guance::qt::Sdk::instance();
    if (!cache.isValid() || !sdk.initialize(config)) return 3;
    guance::qt::WebEngineOptions web;
    web.allowedHosts = QStringList{url.host()};
    guance::qt::WebEngineInstrumentation::configure(web);
    guance::qt::AutomaticInstrumentationOptions automatic;
    automatic.replay.snapshotIntervalMs = 1000;
    if (!sdk.enableAutomaticInstrumentation(automatic)) return 4;
    QWidget host;
    host.resize(900,700);
    QLabel label("WebView replay test", &host);
    label.setGeometry(24,8,300,28);
    QWebEngineView view(&host);
    view.setGeometry(24,48,852,628);
    host.show();
    QEventLoop loading;
    bool loaded = false;
    QObject::connect(&view,&QWebEngineView::loadFinished,&loading,[&](bool ok){loaded=ok;loading.quit();});
    QTimer::singleShot(15000,&loading,&QEventLoop::quit);
    // Attach on the same origin before navigation, as in the WebView2 reference.
    view.setHtml("<title>Bridge initialization</title>",url);
    loading.exec();
    if (!loaded || !guance::qt::WebEngineInstrumentation::attach(view.page())) return 5;
    loaded=false;
    QTimer::singleShot(20000,&loading,&QEventLoop::quit);
    view.load(url);
    loading.exec();
    pump(1000);
    const auto state=evaluate(*view.page(),QStringLiteral(
        "JSON.stringify({title:document.title, url:location.href, headings:Array.from(document.querySelectorAll('h2'),e=>e.textContent),"
        "capabilities:window.FTWebViewJavascriptBridge&&FTWebViewJavascriptBridge.getCapabilities(),"
        "browserSDK:!!window.DATAFLUX_RUM})")).toString();
    evaluate(*view.page(),"window.DATAFLUX_RUM && window.DATAFLUX_RUM.startSessionReplayRecording()");
    pump(3500);
    const int slot=view.property(guance::qt::detail::replayWebViewSlotProperty).toInt();
    const bool captured=host.grab().save(output+"/original.png");
    QFile file(output+"/state.json");
    if (!file.open(QIODevice::WriteOnly)) return 6;
    file.write(QJsonDocument(QJsonObject{{"qt",QT_VERSION_STR},{"loaded",loaded},{"slot",slot},
        {"page",QJsonDocument::fromJson(state.toUtf8()).object()}}).toJson());
    file.close();
    sdk.flush();
    pump(1500);
    guance::qt::WebEngineInstrumentation::detach(view.page());
    sdk.shutdown();
    return loaded && captured && slot>0 ? 0 : 7;
}
}

int main(int argc, char** argv) {
    QApplication application(argc, argv);
    if (argc==5 && QString::fromLocal8Bit(argv[1])=="--configured-page")
        return checkConfiguredPage(QUrl(QString::fromLocal8Bit(argv[2])), QString::fromLocal8Bit(argv[3]),
            QUrl(QString::fromLocal8Bit(argv[4])));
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
