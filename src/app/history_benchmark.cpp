#include "history_benchmark.h"

#include "app_view_model.h"

#include <QCoreApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QQuickWindow>
#include <QTextStream>
#include <QTimer>

#include <memory>

#ifdef Q_OS_LINUX
#include <sys/resource.h>
#endif

namespace gitlane {
namespace {

int peakRssKiB()
{
#ifdef Q_OS_LINUX
    struct rusage usage {};
    if (getrusage(RUSAGE_SELF, &usage) == 0) {
        struct rusage children {};
        getrusage(RUSAGE_CHILDREN, &children);
        // Sum the individual peaks as a conservative bound on combined RSS.
        return static_cast<int>(usage.ru_maxrss + children.ru_maxrss);
    }
#endif
    return 0;
}

struct Measurements
{
    int startup = -1;
    int openStart = -1;
    int opened = -1;
    int scrollStart = -1;
    int scrollFrames = 0;
    int scrollRequest = 0;
    int presentedRequest = 0;
    int searchStart = -1;
    int firstResult = -1;
    double fps = 0;
};

} // namespace

std::function<void()> benchmarkHistory(QCoreApplication &app, QQuickWindow &window, AppViewModel &view,
                      QElapsedTimer clock, const QString &query, bool repository)
{
    auto values = std::make_shared<Measurements>();
    auto *scroll = new QTimer(&app);
    scroll->setInterval(16);
    scroll->setTimerType(Qt::PreciseTimer);

    const auto finish = [&app, values] {
        QJsonObject report{
            {QStringLiteral("startup_ms"), values->startup},
            {QStringLiteral("open_ms"), values->opened},
            {QStringLiteral("scroll_fps"), values->fps},
            {QStringLiteral("search_ms"), values->firstResult},
            {QStringLiteral("rss_kib"), peakRssKiB()},
        };
        QTextStream output(stdout);
        output << QJsonDocument(report).toJson(QJsonDocument::Compact) << '\n';
        output.flush();
        app.exit(0);
    };

    QObject::connect(scroll, &QTimer::timeout, &app, [&window, &view, scroll, values, clock, query] {
        const auto now = static_cast<int>(clock.elapsed());
        const int elapsed = now - values->scrollStart;
        if (elapsed < 1500) {
            ++values->scrollRequest;
            QMetaObject::invokeMethod(&window, "benchmarkScroll", Q_ARG(QVariant, QVariant(elapsed * 8)));
            return;
        }

        scroll->stop();
        values->fps = values->scrollFrames * 1000.0 / elapsed;
        values->searchStart = now;
        view.searchHistory(0, query);
    });

    QObject::connect(&window, &QQuickWindow::frameSwapped, &app, [&window, &view, scroll, values, clock, repository, finish] {
        const auto now = static_cast<int>(clock.elapsed());
        if (values->startup < 0)
            values->startup = now;
        if (!repository) {
            finish();
            return;
        }

        const int rows = window.property("displayedGraphRows").toInt();
        if (values->opened < 0 && values->openStart >= 0 && rows > 0) {
            values->opened = now - values->openStart;
            values->scrollStart = now;
            scroll->start();
        } else if (scroll->isActive()) {
            if (values->presentedRequest != values->scrollRequest) {
                values->presentedRequest = values->scrollRequest;
                ++values->scrollFrames;
            }
        } else if (values->searchStart >= 0 && view.searchActive() && rows > 0) {
            values->firstResult = now - values->searchStart;
            finish();
        }
    }, Qt::QueuedConnection);

    QTimer::singleShot(90000, &app, [&app] {
        qWarning("History benchmark timed out before a required frame.");
        app.exit(1);
    });
    return [values, clock] { values->openStart = static_cast<int>(clock.elapsed()); };
}

} // namespace gitlane
