#include "git_cli.h"

#include "private_log.h"

#include <QRegularExpression>

namespace gitlane {

GitCli::GitCli(QObject *parent)
    : QObject(parent), process_(new QProcess(this)), deadline_(new QTimer(this)),
      killTimer_(new QTimer(this))
{
    deadline_->setSingleShot(true);
    killTimer_->setSingleShot(true);

    connect(process_, &QProcess::started, this, [this] {
        if (!input_.isEmpty())
            process_->write(input_);
        input_.clear();
        process_->closeWriteChannel();
        emit started();
        if (stopping_ != Outcome::Success)
            process_->kill();
    });
    connect(process_, &QProcess::readyReadStandardOutput, this, [this] {
        const auto bytes = process_->readAllStandardOutput();
        if (!bytes.isEmpty())
            emit standardOutput(bytes);
    });
    connect(process_, &QProcess::readyReadStandardError, this, &GitCli::drainError);
    connect(process_, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            complete(Outcome::FailedToStart, -1);
    });
    connect(process_, qOverload<int, QProcess::ExitStatus>(&QProcess::finished),
            this, [this](int exitCode, QProcess::ExitStatus status) {
        const auto bytes = process_->readAllStandardOutput();
        if (!bytes.isEmpty())
            emit standardOutput(bytes);
        drainError();
        finishProgressLine();
        complete(status == QProcess::CrashExit ? Outcome::Crashed
                      : exitCode == 0 ? Outcome::Success : Outcome::Failed, exitCode);
    });
    connect(deadline_, &QTimer::timeout, this, [this] { stop(Outcome::TimedOut); });
    connect(killTimer_, &QTimer::timeout, process_, &QProcess::kill);
}

GitCli::~GitCli()
{
    if (process_->state() == QProcess::NotRunning)
        return;

    disconnect(process_, nullptr, this, nullptr);
    process_->kill();
    process_->waitForFinished(1000);
}

bool GitCli::start(const GitCommand &command)
{
    if (running_)
        return false;

    auto environment = command.environment;
    environment.insert(QStringLiteral("GIT_TERMINAL_PROMPT"), QStringLiteral("0"));
    if (!command.network) {
        environment.insert(QStringLiteral("GIT_ASKPASS"), QStringLiteral(""));
        environment.insert(QStringLiteral("SSH_ASKPASS_REQUIRE"), QStringLiteral("never"));
        environment.insert(QStringLiteral("GCM_INTERACTIVE"), QStringLiteral("Never"));
    }
    for (const auto &name : environment.keys())
        if (name.startsWith(QStringLiteral("GIT_TRACE"), Qt::CaseInsensitive)
            || name.compare(QStringLiteral("GIT_CURL_VERBOSE"), Qt::CaseInsensitive) == 0)
            environment.remove(name);

    running_ = true;
    stopping_ = Outcome::Success;
    progressLine_.clear();
    input_ = command.input;
    process_->setProcessEnvironment(environment);
    process_->setWorkingDirectory(command.workingDirectory);
    if (command.timeoutMs > 0)
        deadline_->start(command.timeoutMs);
    process_->start(command.executable, command.arguments);
    return true;
}

void GitCli::cancel()
{
    stop(Outcome::Cancelled);
}

void GitCli::stop(Outcome outcome)
{
    if (!running_ || stopping_ != Outcome::Success)
        return;

    stopping_ = outcome;
    // During Starting, wait for the started signal before signalling the child.
    // On Unix a forked process can still be running the parent's signal handlers.
    if (process_->state() == QProcess::Running) {
        process_->terminate();
        killTimer_->start(750);
    }
}

void GitCli::drainError()
{
    const auto bytes = process_->readAllStandardError();
    if (bytes.isEmpty())
        return;

    emit standardError(bytes);
    for (const char byte : bytes) {
        if (byte == '\r' || byte == '\n')
            finishProgressLine();
        else if (progressLine_.size() < 4096)
            progressLine_.append(byte);
    }
}

void GitCli::finishProgressLine()
{
    if (progressLine_.isEmpty())
        return;

    static const QRegularExpression percent(QStringLiteral(":\\s+(\\d{1,3})%(?:\\s|$)"));
    const auto match = percent.match(QString::fromUtf8(progressLine_));
    if (match.hasMatch()) {
        const int value = match.captured(1).toInt();
        if (value <= 100)
            emit progress(value);
    }
    progressLine_.clear();
}

void GitCli::complete(Outcome outcome, int exitCode)
{
    if (!running_)
        return;

    running_ = false;
    deadline_->stop();
    killTimer_->stop();
    const auto result = stopping_ == Outcome::Success ? outcome : stopping_;
    if (result == Outcome::FailedToStart || result == Outcome::Crashed || result == Outcome::TimedOut)
        logGitEvent(GitLogEvent::ProcessUnavailable);
    emit finished(result, exitCode);
}

} // namespace gitlane
