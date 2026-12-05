#pragma once

#include <QObject>
#include <QProcess>
#include <QProcessEnvironment>
#include <QStringList>
#include <QTimer>

namespace gitlane {

struct GitCommand
{
    QString executable;
    QStringList arguments;
    QString workingDirectory;
    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    int timeoutMs = 0;
    QByteArray input;
    bool network = false;
};

class GitCli final : public QObject
{
    Q_OBJECT

public:
    enum class Outcome { Success, Failed, FailedToStart, Crashed, Cancelled, TimedOut };
    Q_ENUM(Outcome)

    explicit GitCli(QObject *parent = nullptr);
    ~GitCli() override;
    bool start(const GitCommand &command);
    void cancel();

signals:
    void started();
    void standardOutput(const QByteArray &bytes);
    void standardError(const QByteArray &bytes);
    void progress(int percent);
    void finished(gitlane::GitCli::Outcome outcome, int exitCode);

private:
    void drainError();
    void finishProgressLine();
    void stop(Outcome outcome);
    void complete(Outcome outcome, int exitCode);

    QProcess *process_;
    QTimer *deadline_;
    QTimer *killTimer_;
    QByteArray progressLine_;
    QByteArray input_;
    bool running_ = false;
    Outcome stopping_ = Outcome::Success;
};

} // namespace gitlane
