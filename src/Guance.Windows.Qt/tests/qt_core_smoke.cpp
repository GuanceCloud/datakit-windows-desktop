#include "guance_qt.hpp"

#include <QCoreApplication>
#include <QTemporaryDir>

#include <cassert>

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    auto& sdk = guance::qt::Sdk::instance();
    assert(!sdk.version().isEmpty());
    assert(!sdk.isActive());
    assert(!sdk.attach(nullptr));

    QTemporaryDir cache;
    assert(cache.isValid());
    guance::qt::Config config;
    config.datakitUrl = QStringLiteral("http://127.0.0.1:1");
    config.rumAppId = QStringLiteral("qt-split-smoke");
    config.cachePath = cache.path();
    config.enableAppLaunchTracking = false;
    config.sessionReplayEnabled = true;
    QString error;
    assert(config.sessionSamplingRate == 100.0f);
    assert(config.sessionReplaySamplingRate == 100.0f);
    assert(config.sessionOnErrorSamplingRate == 0.0f);
    assert(config.sessionReplayOnErrorSamplingRate == 0.0f);
    auto invalidConfig = config;
    invalidConfig.sessionReplaySamplingRate = 100.1f;
    assert(!sdk.initialize(invalidConfig, &error));
    config.sessionReplayOnErrorSamplingRate = 10.0f;
    assert(sdk.initialize(config, &error));
    assert(sdk.ownsNativeHandle());
    guance::qt::TraceOptions trace;
    assert(trace.samplingRate == 100.0f);
    trace.samplingRate = 0.1f;
    assert(sdk.configureTrace(trace));
    trace.samplingRate = -0.1f;
    assert(!sdk.configureTrace(trace));
    guance::qt::LogOptions log;
    assert(log.samplingRate == 100.0f);
    log.samplingRate = 10.0f;
    assert(sdk.configureLogging(log));
    log.samplingRate = 101.0f;
    assert(!sdk.configureLogging(log));
    const bool replayExpected = GUANCE_WINDOWS_QT_TEST_REPLAY != 0;
    assert((guance_rum_is_session_replay_available(sdk.nativeHandle()) != 0) == replayExpected);
    sdk.startView(QStringLiteral("qt-split-view"));
    const QByteArray snapshot = R"({"type":10,"timestamp":1722300000223,"data":{"wireframes":[]}})";
    assert(sdk.writeFrameworkReplayRecord(
        QStringLiteral("qt_test"), snapshot, 1722300000223, true) == replayExpected);
    assert(!sdk.writeFrameworkReplayRecord(
        QStringLiteral("invalid source"), snapshot, 1722300000223, true));
    sdk.addAction(QStringLiteral("base-rum-with-optional-replay"), QStringLiteral("custom"), 0);
    assert(sdk.diagnostics().value(QStringLiteral("rumEventsEnqueued")).toLongLong() > 0);
    sdk.shutdown();
    assert(!sdk.isActive());

    const QByteArray cachePath = cache.path().toUtf8();
    guance_sdk_config_v2 native{};
    guance_sdk_config_v2_init(&native);
    native.datakit_url = "http://127.0.0.1:1";
    native.rum_app_id = "qt-mixed-split-smoke";
    native.cache_path = cachePath.constData();
    native.enable_app_launch_tracking = 0;
    native.session_replay_enabled = 1;
    const auto handle = guance_sdk_init_v2(&native);
    assert(handle != nullptr);
    assert(sdk.attach(handle, &error));
    assert(!sdk.ownsNativeHandle());
    sdk.startView(QStringLiteral("qt-mixed-split-view"));
    assert(sdk.writeFrameworkReplayRecord(
        QStringLiteral("qt_test"), snapshot, 1722300000223, true) == replayExpected);
    sdk.detach();
    guance_rum_add_action(handle, "native-after-detach", "custom", 0);
    guance_sdk_diagnostics diagnostics{};
    assert(guance_sdk_get_diagnostics(handle, &diagnostics));
    assert(diagnostics.rum_events_enqueued > 0);
    guance_sdk_shutdown(handle);
    return 0;
}
