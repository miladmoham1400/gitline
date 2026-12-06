#include "app_view_model.h"
#include "commit_graph.h"
#include "graph_lane_item.h"
#include "history_models.h"

#include <QAccessible>
#include <QDir>
#include <QVariantMap>
#include <QFile>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QQmlContext>
#include <QQmlEngine>
#include <QtQuickTest/quicktest.h>
#include <qqml.h>

class Setup : public QObject
{
    Q_OBJECT

public:
    Q_INVOKABLE QVariantMap accessibleInfo(QObject *item) const
    {
        auto *interface = item ? QAccessible::queryAccessibleInterface(item) : nullptr;
        if (!interface || !interface->isValid())
            return {};
        const auto state = interface->state();
        return {{"name", interface->text(QAccessible::Name)}, {"role", int(interface->role())},
                {"selected", bool(state.selected)}, {"protected", bool(state.passwordEdit)},
                {"editable", interface->role() == QAccessible::EditableText},
                {"hasPress", interface->actionInterface() && interface->actionInterface()->actionNames().contains(QAccessibleActionInterface::pressAction())}};
    }

    Q_INVOKABLE bool writeWorking(const QString &contents) { return write("[file].txt", contents.toUtf8()); }
    Q_INVOKABLE QString workingText() const
    {
        QFile file(repo_.filePath("[file].txt"));
        return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString{};
    }
    Q_INVOKABLE QString indexText() const { return QString::fromUtf8(git({"show", ":[file].txt"})); }
    Q_INVOKABLE QString committedText() const { return QString::fromUtf8(git({"show", "HEAD:[file].txt"})); }
    Q_INVOKABLE QString headMessage() const { return QString::fromUtf8(git({"log", "-1", "--format=%B"})).trimmed(); }
    Q_INVOKABLE int commitCount() const { return git({"rev-list", "--count", "HEAD"}).trimmed().toInt(); }
    Q_INVOKABLE bool hookRan() const { return QFile::exists(repo_.filePath(".git/hook-ran")); }
    Q_INVOKABLE bool allowCommit() { return QFile::remove(repo_.filePath(".git/reject-hook")); }


public slots:
    void applicationAvailable()
    {
        view_ = new gitlane::AppViewModel(QCoreApplication::instance());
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
        engine->rootContext()->setContextProperty(QStringLiteral("commitFixture"), this);
        engine->rootContext()->setContextProperty(QStringLiteral("appViewModel"), view_);
        if (!prepared_) {
            prepared_ = true;
            if (repo_.isValid() && command({"init", "-b", "main"})
                && command({"config", "user.name", "GitLane Fixture"})
                && command({"config", "user.email", "fixture@example.invalid"})
                && command({"config", "commit.gpgsign", "false"})
                && command({"config", "core.autocrlf", "false"})
                && command({"config", "core.hooksPath", ".git/hooks"})
                && writeWorking("base\n") && command({"--literal-pathspecs", "add", "--", "[file].txt"})
                && command({"commit", "-m", "Base fixture"})
                && write(".git/message-template", "Template subject\n# template comment\n")
                && command({"config", "commit.template", ".git/message-template"})
                && write(".git/reject-hook", "reject")
                && QDir(repo_.path()).mkpath(".git/hooks")
                && write(".git/hooks/pre-commit", "#!/bin/sh\necho ran > .git/hook-ran\ntest ! -f .git/reject-hook\n")
                && QFile::setPermissions(repo_.filePath(".git/hooks/pre-commit"),
                    QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner | QFile::ReadUser | QFile::ExeUser)
                && writeWorking("first edit\n")) {
                view_->initialize({repo_.path()}, QStandardPaths::findExecutable("git"));
            }
        }
    }

private:
    bool write(const QString &name, const QByteArray &contents)
    {
        QFile file(repo_.filePath(name));
        return file.open(QIODevice::WriteOnly) && file.write(contents) == contents.size();
    }

    bool command(const QStringList &arguments, QByteArray *output = nullptr) const
    {
        QProcess process;
        process.setWorkingDirectory(repo_.path());
        auto environment = QProcessEnvironment::systemEnvironment();
        environment.insert("GIT_CONFIG_NOSYSTEM", "1");
#ifdef Q_OS_WIN
        environment.insert("GIT_CONFIG_GLOBAL", "NUL");
#else
        environment.insert("GIT_CONFIG_GLOBAL", "/dev/null");
#endif
        process.setProcessEnvironment(environment);
        process.start("git", arguments);
        process.closeWriteChannel();
        if (!process.waitForFinished(10000) || process.exitStatus() != QProcess::NormalExit || process.exitCode()) {
            qWarning().noquote() << process.readAllStandardError();
            return false;
        }
        if (output)
            *output = process.readAllStandardOutput();
        return true;
    }

    QByteArray git(const QStringList &arguments) const
    {
        QByteArray output;
        command(arguments, &output);
        return output;
    }

    QTemporaryDir repo_;
    gitlane::AppViewModel *view_ = nullptr;
    gitlane::GraphListModel graph_;
    bool prepared_ = false;
};

QUICK_TEST_MAIN_WITH_SETUP(gitlane, Setup)
#include "tst_quick.moc"
