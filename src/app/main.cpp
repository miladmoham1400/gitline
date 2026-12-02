#include "app_view_model.h"

#include <QCommandLineParser>
#include <QCoreApplication>
#include <QGuiApplication>
#include <QImage>
#include <QQuickWindow>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QTimer>
#include <QUrl>

#include <cstdlib>

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("GitLane"));
    QCoreApplication::setOrganizationDomain(QStringLiteral("io.github.miladmoham1400"));

    QCommandLineParser options;
    options.addHelpOption();
    const QCommandLineOption smoke(QStringLiteral("smoke"), QStringLiteral("Verify QML startup and exit."));
    const QCommandLineOption preview(QStringLiteral("design-preview"), QStringLiteral("Show a sample repository."));
    const QCommandLineOption light(QStringLiteral("light"), QStringLiteral("Start in the light theme."));
    const QCommandLineOption compact(QStringLiteral("compact"), QStringLiteral("Start at the narrow reference size."));
    const QCommandLineOption staging(QStringLiteral("staging"), QStringLiteral("Show the staging design preview."));
    const QCommandLineOption capture(QStringLiteral("capture-design"), QStringLiteral("Save the design preview and exit."),
                                     QStringLiteral("png"));
    options.addOptions({smoke, preview, light, compact, staging, capture});
    options.process(app);
    if (options.isSet(capture) && (!options.isSet(preview) || options.isSet(smoke)))
        options.showHelp(EXIT_FAILURE);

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

    if (options.isSet(smoke)) {
        if (window->property("backendVersion").toString() != QStringLiteral("1.9.7"))
            return EXIT_FAILURE;
        QTimer::singleShot(0, &app, &QCoreApplication::quit);
    } else if (options.isSet(capture)) {
        const auto path = options.value(capture);
        QTimer::singleShot(200, &app, [&app, window, path] {
            app.exit(window->grabWindow().save(path, "PNG") ? EXIT_SUCCESS : EXIT_FAILURE);
        });
    }

    return app.exec();
}
