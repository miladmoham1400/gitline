#include "app_view_model.h"
#include "graph_lane_item.h"
#include "history_benchmark.h"

#include <QCommandLineParser>
#include <QCoreApplication>
#include <QGuiApplication>
#include <QImage>
#include <QQuickWindow>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <qqml.h>
#include <QTimer>
#include <QUrl>

#include <cstdio>
#include <cstdlib>
#include <cstring>

int main(int argc, char *argv[])
{
    if (argc == 3 && std::strcmp(argv[1], "--gitlane-sequence-editor") == 0) {
        QCoreApplication editor(argc, argv);
        return gitlane::writeRebaseSequence(editor.arguments().at(2));
    }
    QElapsedTimer startupClock;
    startupClock.start();
    QCoreApplication::setAttribute(Qt::AA_EnableHighDpiScaling);
    QCoreApplication::setAttribute(Qt::AA_UseHighDpiPixmaps);
    QGuiApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("GitLane"));
    QGuiApplication::setApplicationDisplayName(QStringLiteral("localgit"));
    QCoreApplication::setApplicationVersion(QStringLiteral(GITLANE_VERSION));
    QCoreApplication::setOrganizationDomain(QStringLiteral("io.github.miladmoham1400"));

    QCommandLineParser options;
    options.addHelpOption();
    const QCommandLineOption version({QStringLiteral("v"), QStringLiteral("version")},
                                     QStringLiteral("Show version information."));
    const QCommandLineOption smoke(QStringLiteral("smoke"), QStringLiteral("Verify QML startup and exit."));
    const QCommandLineOption preview(QStringLiteral("design-preview"), QStringLiteral("Show a sample repository."));
    const QCommandLineOption light(QStringLiteral("light"), QStringLiteral("Start in the light theme."));
    const QCommandLineOption compact(QStringLiteral("compact"), QStringLiteral("Start at the narrow reference size."));
    const QCommandLineOption staging(QStringLiteral("staging"), QStringLiteral("Show the staging design preview."));
    const QCommandLineOption capture(QStringLiteral("capture-design"), QStringLiteral("Save the design preview and exit."),
                                     QStringLiteral("png"));
    const QCommandLineOption repository(QStringLiteral("repository"), QStringLiteral("Open a repository tab. Repeat to open more tabs."),
                                        QStringLiteral("path"));
    const QCommandLineOption gitExecutable(QStringLiteral("git-executable"), QStringLiteral("Override the Git executable."),
                                           QStringLiteral("path"));
    const QCommandLineOption expectedHead(QStringLiteral("expect-head"), QStringLiteral("Check displayed HEAD in a smoke test."),
                                           QStringLiteral("text"));
    const QCommandLineOption missingGit(QStringLiteral("expect-git-unavailable"),
                                       QStringLiteral("Check the Git unavailable notice in a smoke test."));
    const QCommandLineOption expectedGraphRows(QStringLiteral("expect-graph-rows"),
                                               QStringLiteral("Check displayed history rows in a smoke test."),
                                               QStringLiteral("count"));
    const QCommandLineOption benchmark(QStringLiteral("benchmark"), QStringLiteral("Measure application frames and history."));
    const QCommandLineOption benchmarkQuery(QStringLiteral("benchmark-query"), QStringLiteral("Search term for the history benchmark."),
                                             QStringLiteral("text"), QStringLiteral("fixture"));
    options.addOptions({version, smoke, preview, light, compact, staging, capture, repository,
                        gitExecutable, expectedHead, missingGit, expectedGraphRows, benchmark, benchmarkQuery});
    options.process(app);
    if (options.isSet(version)) {
        std::printf("localgit %s\n", GITLANE_VERSION);
        return EXIT_SUCCESS;
    }
    if (options.isSet(capture) && (!options.isSet(preview) || options.isSet(smoke)))
        options.showHelp(EXIT_FAILURE);

    qmlRegisterType<gitlane::GraphLaneItem>("GitLane", 1, 0, "GraphLanes");
    gitlane::AppViewModel viewModel;
    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("appViewModel"), &viewModel);
    engine.load(QUrl(QStringLiteral("qrc:/Main.qml")));
    if (engine.rootObjects().isEmpty())
        return EXIT_FAILURE;

    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst());
    if (!window)
        return EXIT_FAILURE;

    window->setProperty("designPreview", options.isSet(preview));
    window->setProperty("lightTheme", options.isSet(light));
    if (options.isSet(staging))
        window->setProperty("activeTab", 1);
    if (options.isSet(compact))
        window->resize(760, 620);

    std::function<void()> recordRepositorySubmission;
    if (options.isSet(benchmark)) {
        if (options.isSet(smoke) || options.isSet(preview) || options.isSet(capture))
            options.showHelp(EXIT_FAILURE);
        recordRepositorySubmission = gitlane::benchmarkHistory(app, *window, viewModel, startupClock, options.value(benchmarkQuery),
                                  options.isSet(repository));
    } else if (options.isSet(smoke)) {
        const auto verify = [&] {
            if (!options.isSet(preview) && !viewModel.startupDone())
                return;
            if (options.isSet(expectedGraphRows) && !viewModel.graphReady())
                return;
            const bool valid = window->property("backendVersion").toString() == QStringLiteral("1.9.7")
                && (!options.isSet(expectedHead)
                    || window->property("displayedHead").toString() == options.value(expectedHead))
                && (!options.isSet(expectedGraphRows)
                    || window->property("displayedGraphRows").toInt() == options.value(expectedGraphRows).toInt())
                && (!options.isSet(missingGit) || window->property("gitUnavailableShown").toBool());
            app.exit(valid ? EXIT_SUCCESS : EXIT_FAILURE);
        };
        QObject::connect(&viewModel, &gitlane::AppViewModel::startupChanged, &app, verify);
        QObject::connect(&viewModel, &gitlane::AppViewModel::graphChanged, &app, verify, Qt::QueuedConnection);
        QTimer::singleShot(0, &app, verify);
        QTimer::singleShot(15000, &app, [&app] { app.exit(EXIT_FAILURE); });
    } else if (options.isSet(capture)) {
        const auto path = options.value(capture);
        QTimer::singleShot(200, &app, [&app, window, path] {
            app.exit(window->grabWindow().save(path, "PNG") ? EXIT_SUCCESS : EXIT_FAILURE);
        });
    }

    if (!options.isSet(preview)) {
        if (recordRepositorySubmission)
            recordRepositorySubmission();
        viewModel.initialize(options.values(repository), options.value(gitExecutable));
    }

    return app.exec();
}
