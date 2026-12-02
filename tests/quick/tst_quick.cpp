#include "commit_graph.h"
#include "graph_lane_item.h"
#include "history_models.h"

#include <QQmlContext>
#include <QQmlEngine>
#include <QtQuickTest/quicktest.h>
#include <qqml.h>

class Setup : public QObject
{
    Q_OBJECT

public slots:
    void applicationAvailable()
    {
        qmlRegisterType<gitlane::GraphLaneItem>("GitLane", 1, 0, "GraphLanes");
    }

    void qmlEngineAvailable(QQmlEngine *engine)
    {
        auto page = std::make_shared<gitlane::core::GraphPage>();
        for (int i = 0; i < 2048; ++i) {
            gitlane::core::GraphRow row;
            row.id = std::to_string(i);
            row.summary = "Fixture commit " + row.id;
            row.incoming = i > 0;
            row.parentLanes = {0};
            page->rows.push_back(std::move(row));
        }
        graph_.setPage(std::move(page));
        engine->rootContext()->setContextProperty(QStringLiteral("fixtureGraph"), &graph_);
    }

private:
    gitlane::GraphListModel graph_;
};

QUICK_TEST_MAIN_WITH_SETUP(gitlane, Setup)
#include "tst_quick.moc"
