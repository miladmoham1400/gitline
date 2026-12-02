#pragma once

#include <QObject>
#include <QString>
#include <QThread>

namespace gitlane {

class AppViewModel final : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString backendVersion READ backendVersion CONSTANT)
    Q_PROPERTY(QString repositoryState READ repositoryState NOTIFY startupChanged)
    Q_PROPERTY(QString headSummary READ headSummary NOTIFY startupChanged)
    Q_PROPERTY(QString headName READ headName NOTIFY startupChanged)
    Q_PROPERTY(bool gitUnavailable READ gitUnavailable NOTIFY startupChanged)

public:
    explicit AppViewModel(QObject *parent = nullptr);
    ~AppViewModel() override;

    void initialize(const QString &repositoryPath, const QString &gitOverride);
    QString backendVersion() const;
    QString repositoryState() const { return repositoryState_; }
    QString headSummary() const { return headSummary_; }
    QString headName() const { return headName_; }
    bool gitUnavailable() const { return gitProbeDone_ && !gitAvailable_; }
    bool startupDone() const { return repositoryDone_ && gitProbeDone_; }

signals:
    void startupChanged();

private:
    QThread workerThread_;
    QObject *worker_;
    QString repositoryState_ = QStringLiteral("empty");
    QString headSummary_;
    QString headName_;
    bool repositoryDone_ = false;
    bool gitProbeDone_ = false;
    bool gitAvailable_ = false;
};

} // namespace gitlane
