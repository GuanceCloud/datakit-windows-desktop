#pragma once

#include "guance_qt.hpp"

#include <QQmlEngine>

class QQuickWindow;

namespace guance::qt {

class GUANCE_WINDOWS_QT_QML_EXPORT ReplayAttached final : public QObject {
    Q_OBJECT
    Q_PROPERTY(TextPrivacy textPrivacy READ textPrivacy WRITE setTextPrivacy)
    Q_PROPERTY(TouchPrivacy touchPrivacy READ touchPrivacy WRITE setTouchPrivacy)
    Q_PROPERTY(ImagePrivacy imagePrivacy READ imagePrivacy WRITE setImagePrivacy)
    Q_PROPERTY(bool hidden READ hidden WRITE setHidden)
public:
    enum TextPrivacy { Allow, MaskSensitiveInputs, MaskAllInputs, MaskAll };
    Q_ENUM(TextPrivacy)
    enum TouchPrivacy { ShowTouches, HideTouches };
    Q_ENUM(TouchPrivacy)
    enum ImagePrivacy { MaskImages, MaskLargeImages, AllowImages };
    Q_ENUM(ImagePrivacy)

    explicit ReplayAttached(QObject* target);
    TextPrivacy textPrivacy() const;
    TouchPrivacy touchPrivacy() const;
    ImagePrivacy imagePrivacy() const;
    bool hidden() const;
    void setTextPrivacy(TextPrivacy value);
    void setTouchPrivacy(TouchPrivacy value);
    void setImagePrivacy(ImagePrivacy value);
    void setHidden(bool value);

private:
    QObject* target_;
    TextPrivacy text_ = MaskAll;
    TouchPrivacy touch_ = ShowTouches;
    ImagePrivacy image_ = MaskImages;
    bool hidden_ = false;
};

class GUANCE_WINDOWS_QT_QML_EXPORT Replay final : public QObject {
    Q_OBJECT
public:
    enum TextPrivacy {
        Allow = ReplayAttached::Allow,
        MaskSensitiveInputs = ReplayAttached::MaskSensitiveInputs,
        MaskAllInputs = ReplayAttached::MaskAllInputs,
        MaskAll = ReplayAttached::MaskAll
    };
    Q_ENUM(TextPrivacy)
    enum TouchPrivacy {
        ShowTouches = ReplayAttached::ShowTouches,
        HideTouches = ReplayAttached::HideTouches
    };
    Q_ENUM(TouchPrivacy)
    enum ImagePrivacy {
        MaskImages = ReplayAttached::MaskImages,
        MaskLargeImages = ReplayAttached::MaskLargeImages,
        AllowImages = ReplayAttached::AllowImages
    };
    Q_ENUM(ImagePrivacy)

    static ReplayAttached* qmlAttachedProperties(QObject* object);
};

/** QML singleton registered as GuanceRum in the Guance.Windows 1.0 module. */
class GUANCE_WINDOWS_QT_QML_EXPORT Rum final : public QObject {
    Q_OBJECT
public:
    explicit Rum(QObject* parent = nullptr);

    Q_INVOKABLE void startView(const QString& name);
    Q_INVOKABLE void stopView();
    Q_INVOKABLE QString startAction(const QString& name, const QString& type = QStringLiteral("click"), bool wait = false);
    Q_INVOKABLE void stopAction(const QString& id);
    Q_INVOKABLE void addError(const QString& message, const QString& type, const QString& stack = {});
    Q_INVOKABLE bool addLog(const QString& content, const QString& status = QStringLiteral("info"), const QVariantMap& properties = {});
    Q_INVOKABLE void setUser(const QString& id, const QString& name = {}, const QString& email = {});
    Q_INVOKABLE void clearUser();
    Q_INVOKABLE void addGlobalContext(const QString& key, const QVariant& value);
    Q_INVOKABLE void flush();
};

GUANCE_WINDOWS_QT_QML_EXPORT void registerQmlTypes(
    const char* uri = "Guance.Windows",
    int majorVersion = 1,
    int minorVersion = 0);

class GUANCE_WINDOWS_QT_QML_EXPORT QmlInstrumentation final {
public:
    static bool install(const AutomaticInstrumentationOptions& options = {});
    static void uninstall();
    static bool isInstalled();
    static void captureSnapshot(QQuickWindow* window);
};

} // namespace guance::qt

QML_DECLARE_TYPEINFO(guance::qt::Replay, QML_HAS_ATTACHED_PROPERTIES)
