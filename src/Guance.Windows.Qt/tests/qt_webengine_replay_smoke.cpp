#include "guance_qt_webengine.hpp"
#include "../src/guance_qt_internal.hpp"

#include <QApplication>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QLabel>
#include <QEventLoop>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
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

void checkQueuedBridgeEvents(const QString& cachePath) {
    int hiddenViews = 0;
    int linkedViews = 0;
    QByteArray nativeViewId, linkedEvent;
    QDirIterator batches(cachePath, {QStringLiteral("*.batch")}, QDir::Files, QDirIterator::Subdirectories);
    while (batches.hasNext()) {
        QFile batch(batches.next());
        assert(batch.open(QIODevice::ReadOnly));
        for (const QByteArray& line : batch.readAll().split('\n')) {
            if (line.contains(",view_name=page-host") && !line.contains(",is_web_view=")) {
                const auto match = QRegularExpression(QStringLiteral(",view_id=([a-f0-9]+)[, ]"))
                    .match(QString::fromLatin1(line.constData(), line.size()));
                assert(match.hasMatch());
                nativeViewId = match.captured(1).toLatin1();
            }
            if (!line.contains(",is_web_view=true")) continue;
            const bool official = line.contains(",view_id=official-probe");
            const bool linked = line.contains(",view_id=official-linked");
            assert(official || linked);
            assert(line.startsWith("view,") && line.contains("is_active=false"));
            assert(line.contains(",webview_url=https://app.example.com/orders?draft\\=1#details"));
            if (official) {
                ++hiddenViews;
                // This hidden page has no association with the current Native View.
                assert(!line.contains("container=") && !line.contains("webview_host_view_"));
            }
            assert(!line.contains("forged"));
            if (linked) {
                ++linkedViews;
                linkedEvent = line;
            }
        }
    }
    assert(hiddenViews == 1 && linkedViews == 1);
    assert(!nativeViewId.isEmpty());
    assert(linkedEvent.contains(",webview_host_view_name=page-host"));
    assert(linkedEvent.contains(",webview_host_view_id=" + nativeViewId));
    assert(linkedEvent.contains(",container=") && linkedEvent.contains("\"source\":\"windows\""));
    assert(linkedEvent.contains("\"view_id\":\"" + nativeViewId + "\""));
}

void sendBrowserProbe(QWebEnginePage& page, const QString& viewId) {
    evaluate(page, QStringLiteral(R"JS(
      window.FTWebViewJavascriptBridge.sendEvent({name:'rum', data:{
        measurement:'view', time:Date.now(),
        tags:{view_id:'%1', is_web_view:'forged', container:'forged', webview_host_view_id:'forged'},
        fields:{is_active:true, webview_url:'forged', webview_host_view_name:'forged'}
      }});
    )JS").arg(viewId));
    pump(350);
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
    config.sessionReplaySamplingRate = 100.0f;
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
    guance::qt::WebEngineOptions web;
    web.allowedHosts = QStringList{QStringLiteral("app.example.com")};
    guance::qt::WebEngineInstrumentation::configure(web);

    QWebEngineView view;
    view.setAttribute(Qt::WA_DontShowOnScreen);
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
                 QUrl(QStringLiteral("https://app.example.com/orders?draft=1#details")));
    timeout.start(15'000);
    loading.exec();
    assert(loaded);

    auto& sdk = guance::qt::Sdk::instance();
    for (const bool replayEnabled : {false, true}) {
        QTemporaryDir cache;
        assert(cache.isValid());
        guance::qt::Config config;
        config.datakitUrl = QStringLiteral("http://127.0.0.1:1");
        config.rumAppId = QStringLiteral("qt-webengine-split-smoke");
        config.cachePath = cache.path();
        config.enableAppLaunchTracking = false;
        config.sessionReplayEnabled = replayEnabled;
        assert(sdk.initialize(config));
        sdk.startView(QStringLiteral("unrelated-native-window"));
        const auto beforeAttach = sdk.diagnostics().value(QStringLiteral("rumEventsEnqueued")).toLongLong();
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

        // A page without the Browser SDK emits no Web RUM of its own.
        evaluate(page, QStringLiteral(R"JS(
          document.getElementById('probe').click();
          window.dispatchEvent(new ErrorEvent('error', {message:'probe'}));
          window.dispatchEvent(new Event('pagehide'));
        )JS"));
        pump(350);
        assert(sdk.diagnostics().value(QStringLiteral("rumEventsEnqueued")).toLongLong() == beforeAttach);
        sendBrowserProbe(page, QStringLiteral("official-probe"));
        view.show();
        QApplication::setActiveWindow(&view);
        assert(view.isActiveWindow());
        sdk.startView(QStringLiteral("page-host"));
        sendBrowserProbe(page, QStringLiteral("official-linked"));
        QApplication::setActiveWindow(nullptr);
        view.hide();
        guance::qt::WebEngineInstrumentation::detach(&page);
        assert(!view.property(guance::qt::detail::replayWebViewSlotProperty).isValid());
        evaluate(page, QStringLiteral("true"));
        assert(guance::qt::WebEngineInstrumentation::attach(&page));
        assert(view.property(guance::qt::detail::replayWebViewSlotProperty).toInt() == slot);
        guance::qt::WebEngineInstrumentation::detach(&page);
        evaluate(page, QStringLiteral("true"));
        guance::qt::WebEngineInstrumentation::uninstall();
        sdk.shutdown();
        checkQueuedBridgeEvents(cache.path());
    }
    return 0;
}
