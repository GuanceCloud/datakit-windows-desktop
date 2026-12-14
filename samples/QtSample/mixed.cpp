#include "guance_qt.hpp"
#include "guance_qt_widgets.hpp"
#include "guance_sdk.h"
#include "replay_privacy_example.hpp"

#include <QApplication>
#include <QLabel>
#include <QVBoxLayout>
#include <QWidget>

int main(int argc, char** argv) {
    QApplication application(argc, argv);

    const QByteArray datakit = qEnvironmentVariable("GUANCE_RUM_DATAKIT_URL").toUtf8();
    const QByteArray dataway = qEnvironmentVariable("GUANCE_RUM_DATAWAY_URL").toUtf8();
    const QByteArray token = qEnvironmentVariable("GUANCE_RUM_CLIENT_TOKEN").toUtf8();
    const QByteArray appId = qEnvironmentVariable("GUANCE_RUM_APP_ID").toUtf8();
    guance_sdk_config_v2 native{};
    guance_sdk_config_v2_init(&native);
    native.datakit_url = datakit.isEmpty() ? nullptr : datakit.constData();
    native.dataway_url = dataway.isEmpty() ? nullptr : dataway.constData();
    native.client_token = token.isEmpty() ? nullptr : token.constData();
    native.rum_app_id = appId.constData();
    native.service_name = "qt-mixed-sample";
    native.session_replay_enabled = 1;

    guance_sdk_handle handle = guance_sdk_init_v2(&native);
    if (handle == nullptr || !guance::qt::Sdk::instance().attach(handle)) return 1;
    guance::qt::Sdk::instance().enableAutomaticInstrumentation();

    // Direct C++ and Qt calls intentionally share the same Native-owned Session.
    guance_rum_add_action(handle, "Direct C++ Action", "custom", 0);
    QWidget window;
    window.setWindowTitle(QStringLiteral("Guance Qt mixed mode"));
    auto* layout = new QVBoxLayout(&window);
    layout->addWidget(new QLabel(QStringLiteral("The application owns the Native SDK Handle."), &window));
    layout->addWidget(createReplayPrivacyExample(&window, QStringLiteral("synthetic-qt-secret-mixed")));
    window.show();

    const int result = application.exec();
    guance::qt::Sdk::instance().detach();
    guance_sdk_shutdown(handle);
    return result;
}
