#pragma once

#include "git_cli.h"

#include <QVersionNumber>

namespace gitlane {

struct GitCapabilities
{
    QString executable;
    QVersionNumber version;
    bool cliAvailable = false;
    bool worktree = false;
    bool sparseCheckout = false;
    bool lfs = false;
};

class GitProbe final : public QObject
{
    Q_OBJECT

public:
    explicit GitProbe(QObject *parent = nullptr);
    void start(const QString &overridePath);

signals:
    void detected(const gitlane::GitCapabilities &capabilities);

private:
    void processFinished(GitCli::Outcome outcome);
    void run(const QStringList &arguments);

    GitCli *process_;
    GitCapabilities capabilities_;
    QByteArray output_;
    enum class Check { Version, Builtins, Lfs };
    Check check_ = Check::Version;
};

} // namespace gitlane
