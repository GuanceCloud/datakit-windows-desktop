#pragma once

#include <QCoreApplication>
#include <QQmlContext>
#include <QUrl>

inline void setAcceptancePhotoSources(QQmlContext* context) {
    context->setContextProperty(QStringLiteral("acceptanceLocalPhoto"),
        QUrl::fromLocalFile(QCoreApplication::applicationDirPath() + QStringLiteral("/assets/rocket.jpg")));
    context->setContextProperty(QStringLiteral("acceptanceRemotePhoto"),
        QUrl(qEnvironmentVariable("GUANCE_QT_ACCEPTANCE_REMOTE_PHOTO_URL",
            QStringLiteral("https://cdn.jsdelivr.net/gh/scikit-image/scikit-image@v0.24.0/skimage/data/astronaut.png"))));
}
