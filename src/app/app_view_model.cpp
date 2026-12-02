#include "app_view_model.h"

#include "git_backend_version.h"
#include "git_capabilities.h"
#include "git_reader.h"
#include "git_settings.h"
#include "private_log.h"

#include <QDir>
#include <QMetaObject>

namespace gitlane {

AppViewModel::AppViewModel(QObject *parent) : QObject(parent), worker_(new QObject)
{
    worker_->moveToThread(&workerThread_);
    connect(&workerThread_, &QThread::finished, worker_, &QObject::deleteLater);
    workerThread_.start();
}

AppViewModel::~AppViewModel()
{
    workerThread_.quit();
    workerThread_.wait();
}

QString AppViewModel::backendVersion() const
{
    const auto version = core::gitBackendVersion();
    return QStringLiteral("%1.%2.%3").arg(version.major).arg(version.minor).arg(version.patch);
}

void AppViewModel::initialize(const QString &repositoryPath, const QString &gitOverride)
{
    repositoryDone_ = repositoryPath.isEmpty();
    if (!repositoryDone_) {
        repositoryState_ = QStringLiteral("loading");
        emit startupChanged();
    }

    QMetaObject::invokeMethod(worker_, [this, repositoryPath, gitOverride] {
        if (!repositoryPath.isEmpty()) {
            const QString absolutePath = QDir(repositoryPath).absolutePath();
            const auto head = core::readHead(absolutePath.toUtf8().toStdString());
            if (head.state == core::HeadState::Unavailable)
                logGitEvent(GitLogEvent::RepositoryUnavailable);
            QMetaObject::invokeMethod(this, [this, head] {
                switch (head.state) {
                case core::HeadState::Branch:
                case core::HeadState::Detached:
                    repositoryState_ = QStringLiteral("repository");
                    headSummary_ = QStringLiteral("HEAD %1").arg(QString::fromLatin1(head.id.c_str()));
                    headName_ = head.state == core::HeadState::Detached
                        ? tr("Detached HEAD") : QString::fromUtf8(head.name.c_str());
                    break;
                case core::HeadState::Unborn:
                    repositoryState_ = QStringLiteral("unborn");
                    headSummary_ = tr("Unborn HEAD");
                    headName_ = QString::fromUtf8(head.name.c_str());
                    break;
                case core::HeadState::Unavailable:
                    repositoryState_ = QStringLiteral("error");
                    break;
                }
                repositoryDone_ = true;
                emit startupChanged();
            }, Qt::QueuedConnection);
        }

        auto *probe = new GitProbe(worker_);
        connect(probe, &GitProbe::detected, probe, [this, probe](const GitCapabilities &capabilities) {
            const bool available = capabilities.cliAvailable;
            QMetaObject::invokeMethod(this, [this, available] {
                gitAvailable_ = available;
                gitProbeDone_ = true;
                emit startupChanged();
            }, Qt::QueuedConnection);
            probe->deleteLater();
        });
        probe->start(gitOverride.isEmpty() ? configuredGitExecutable() : gitOverride);
    }, Qt::QueuedConnection);
}

} // namespace gitlane
