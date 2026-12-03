#pragma once

#include <QElapsedTimer>
#include <QString>

#include <functional>

class QCoreApplication;
class QQuickWindow;

namespace gitlane {
class AppViewModel;

std::function<void()> benchmarkHistory(QCoreApplication &app, QQuickWindow &window, AppViewModel &view,
                      QElapsedTimer clock, const QString &query, bool repository);

} // namespace gitlane
