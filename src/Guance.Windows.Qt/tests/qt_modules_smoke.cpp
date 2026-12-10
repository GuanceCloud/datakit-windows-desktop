#include "guance_qt_widgets.hpp"
#include "../src/guance_qt_replay_style.hpp"

#if defined(GUANCE_WINDOWS_QT_TEST_NETWORK)
#include "guance_qt_network.hpp"
#endif
#if defined(GUANCE_WINDOWS_QT_TEST_QML)
#include "guance_qt_qml.hpp"
#include <QQmlComponent>
#include <QQmlEngine>
#endif
#if defined(GUANCE_WINDOWS_QT_TEST_WEBENGINE)
#include "guance_qt_webengine.hpp"
#endif

#include <QApplication>
#include <QDialog>
#include <QTemporaryDir>

#include <cassert>

namespace {
void recordLogContext(const char* measurement, guance_data_item* data, uint32_t count, void* userData) {
    if (QByteArray(measurement) != "df_rum_windows_log") return;
    auto& context = *static_cast<QVariantMap*>(userData);
    context.clear();
    for (uint32_t i = 0; i < count; ++i) {
        if (data[i].value.type == GUANCE_DATA_VALUE_STRING) {
            context.insert(QString::fromUtf8(data[i].key), QString::fromUtf8(data[i].value.value.string_value));
        }
    }
}

void testBusinessPageAcrossDialog(QApplication& app) {
    using namespace guance::qt;
    QTemporaryDir cache;
    assert(cache.isValid());
    Config config;
    config.datakitUrl = QStringLiteral("http://127.0.0.1:1");
    config.rumAppId = QStringLiteral("qt-dialog-view-test");
    config.cachePath = cache.path();
    auto& sdk = Sdk::instance();
    assert(sdk.initialize(config));
    assert(sdk.configureLogging({}));
    QVariantMap log;
    guance_data_modifier_config observer{};
    guance_data_modifier_config_init(&observer);
    observer.line_data_modifier = recordLogContext;
    observer.user_data = &log;
    assert(guance_configure_data_modifiers(sdk.nativeHandle(), &observer));
    AutomaticInstrumentationOptions options;
    options.enableAutomaticViews = false;
    assert(WidgetsInstrumentation::install(options));
    QWidget window;
    window.show();
    app.processEvents();
    sdk.startView("business-page");
    const QString action = sdk.beginAction("open-dialog", "click", true);
    assert(!action.isEmpty());
    assert(sdk.addLog("before", "info", {}));
    const QString view = log.value("view_id").toString();
    assert(!view.isEmpty());
    QDialog dialog(&window);
    for (bool visible : {true, false}) {
        if (visible) dialog.show();
        else dialog.close();
        app.processEvents();
        log.clear();
        assert(sdk.addLog("transition", "info", {}));
        assert(log.value("view_name").toString() == "business-page");
        assert(log.value("view_id").toString() == view);
        assert(log.value("action_id").toString() == action);
    }
    sdk.stopAction(action);
    sdk.stopView();
    WidgetsInstrumentation::uninstall();
    sdk.shutdown();
}
}

int main(int argc, char** argv) {
    QApplication application(argc, argv);
    assert(guance::qt::detail::replayColor(QColor(0x12, 0x34, 0x56)) == QStringLiteral("#123456"));
    assert(guance::qt::detail::replayColor(QColor(0x12, 0x34, 0x56, 0x80)) == QStringLiteral("#12345680"));
    assert(guance::qt::detail::replayColor(QColor(Qt::transparent)) == QStringLiteral("#00000000"));
    assert(guance::qt::detail::replayColor(QColor()) == QStringLiteral("transparent"));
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
    QQmlEngine engine;
    QQmlComponent component(&engine);
    component.setData(R"(
        import QtQml 2.15
        import Guance.Windows 1.0
        QtObject {
            Replay.textPrivacy: Replay.MaskAllInputs
            Replay.touchPrivacy: Replay.HideTouches
            Replay.imagePrivacy: Replay.AllowImages
        }
    )", QUrl(QStringLiteral("qrc:/guance/tests/replay-enums.qml")));
    assert(component.isReady());
    QObject* qmlObject = component.create();
    assert(qmlObject != nullptr);
    auto* replay = qobject_cast<guance::qt::ReplayAttached*>(
        qmlAttachedPropertiesObject<guance::qt::Replay>(qmlObject, false));
    assert(replay != nullptr);
    assert(replay->textPrivacy() == guance::qt::ReplayAttached::MaskAllInputs);
    assert(replay->touchPrivacy() == guance::qt::ReplayAttached::HideTouches);
    assert(replay->imagePrivacy() == guance::qt::ReplayAttached::AllowImages);
    delete qmlObject;
    assert(guance::qt::QmlInstrumentation::install(options));
    guance::qt::QmlInstrumentation::uninstall();
#endif

#if defined(GUANCE_WINDOWS_QT_TEST_WEBENGINE)
    guance::qt::WebEngineOptions web;
    web.allowedHosts = QStringList{QStringLiteral("app.example.com")};
    web.deniedHosts = QStringList{QStringLiteral("private.app.example.com")};
    web.shouldAttach = [](const QUrl& url) { return url.scheme() == QStringLiteral("https"); };
    guance::qt::WebEngineInstrumentation::configure(web);
    assert(!guance::qt::WebEngineInstrumentation::attach(nullptr));
    assert(guance::qt::WebEngineInstrumentation::install(options));
    guance::qt::WebEngineInstrumentation::uninstall();
#endif

    guance::qt::WidgetsInstrumentation::uninstall();
    testBusinessPageAcrossDialog(application);
    return 0;
}
