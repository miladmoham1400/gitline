#include "git_capabilities.h"

#include <QCoreApplication>
#include <QFileInfo>
#include <QRegularExpression>
#include <QStandardPaths>

namespace gitlane {

GitProbe::GitProbe(QObject *parent) : QObject(parent), process_(new GitCli(this))
{
    connect(process_, &GitCli::standardOutput, this, [this](const QByteArray &bytes) {
        output_.append(bytes.left(qMax(0, 4096 - output_.size())));
    });
    connect(process_, &GitCli::finished, this, [this](GitCli::Outcome outcome) {
        processFinished(outcome);
    });
}

void GitProbe::start(const QString &overridePath)
{
    capabilities_ = {};
    check_ = Check::Version;
    if (overridePath.isEmpty()) {
        capabilities_.executable = QStandardPaths::findExecutable(QStringLiteral("git"));
    } else {
        const QFileInfo file(overridePath);
        if (file.isFile() && file.isExecutable())
            capabilities_.executable = file.absoluteFilePath();
    }

    if (capabilities_.executable.isEmpty()) {
        emit detected(capabilities_);
        return;
    }
    run({QStringLiteral("--version")});
}

void GitProbe::run(const QStringList &arguments)
{
    output_.clear();
    GitCommand command;
    command.executable = capabilities_.executable;
    command.arguments = arguments;
    command.workingDirectory = QCoreApplication::applicationDirPath();
    command.timeoutMs = 4000;
    process_->start(command);
}

void GitProbe::processFinished(GitCli::Outcome outcome)
{
    if (check_ == Check::Lfs) {
        capabilities_.lfs = outcome == GitCli::Outcome::Success && output_.startsWith("git-lfs/");
        emit detected(capabilities_);
        return;
    }

    if (check_ == Check::Builtins) {
        if (outcome == GitCli::Outcome::Success) {
            const auto commands = output_.simplified().split(' ');
            capabilities_.worktree = commands.contains("worktree");
            capabilities_.sparseCheckout = commands.contains("sparse-checkout");
        }
        check_ = Check::Lfs;
        QTimer::singleShot(0, this, [this] { run({QStringLiteral("lfs"), QStringLiteral("version")}); });
        return;
    }

    if (outcome == GitCli::Outcome::Success) {
        static const QRegularExpression versionPattern(QStringLiteral("^git version (\\d+\\.\\d+(?:\\.\\d+)?)"));
        const auto match = versionPattern.match(QString::fromLatin1(output_));
        if (match.hasMatch())
            capabilities_.version = QVersionNumber::fromString(match.captured(1));
    }

    capabilities_.cliAvailable = capabilities_.version >= QVersionNumber(2, 43);
    if (!capabilities_.cliAvailable) {
        emit detected(capabilities_);
        return;
    }

    check_ = Check::Builtins;
    // Advance the probes after QProcess has finished dispatching the current result.
    QTimer::singleShot(0, this, [this] { run({QStringLiteral("--list-cmds=builtins")}); });
}

} // namespace gitlane
