#include "app_view_model.h"

#include <QCoreApplication>
#include <QGuiApplication>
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

    gitlane::AppViewModel viewModel;
    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("appViewModel"), &viewModel);
    engine.load(QUrl(QStringLiteral("qrc:/Main.qml")));
    if (engine.rootObjects().isEmpty())
        return EXIT_FAILURE;

    if (app.arguments().contains(QStringLiteral("--smoke"))) {
        const auto *window = engine.rootObjects().constFirst();
        if (window->property("backendVersion").toString() != QStringLiteral("1.9.7"))
            return EXIT_FAILURE;
        QTimer::singleShot(0, &app, &QCoreApplication::quit);
    }

    return app.exec();
}
