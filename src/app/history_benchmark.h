#pragma once

#include <QElapsedTimer>
#include <QString>

class QCoreApplication;
class QQuickWindow;

namespace gitlane {
class AppViewModel;

void benchmarkHistory(QCoreApplication &app, QQuickWindow &window, AppViewModel &view,
                      QElapsedTimer clock, const QString &query, bool repository);

} // namespace gitlane
