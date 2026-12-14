#pragma once

#include "guance_qt.hpp"

class QWidget;

namespace guance::qt {

/** Controls automatic Qt Widgets View, Action, and Replay instrumentation. */
class GUANCE_WINDOWS_QT_WIDGETS_EXPORT WidgetsInstrumentation final {
public:
    static bool install(const AutomaticInstrumentationOptions& options = {});
    static void uninstall();
    static bool isInstalled();
    static void captureSnapshot(QWidget* window);
};

} // namespace guance::qt
