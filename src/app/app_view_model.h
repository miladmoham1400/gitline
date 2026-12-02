#pragma once

#include "repo_session.h"

#include <QObject>
#include <QStringList>
#include <QThread>
#include <QVariantList>

#include <vector>

namespace gitlane {

class AppViewModel final : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString backendVersion READ backendVersion CONSTANT)
    Q_PROPERTY(QString repositoryState READ repositoryState NOTIFY startupChanged)
    Q_PROPERTY(QString headSummary READ headSummary NOTIFY startupChanged)
    Q_PROPERTY(QString headName READ headName NOTIFY startupChanged)
    Q_PROPERTY(QString repositoryPath READ repositoryPath NOTIFY startupChanged)
    Q_PROPERTY(QString operationName READ operationName NOTIFY startupChanged)
    Q_PROPERTY(QVariantList repositoryTabs READ repositoryTabs NOTIFY tabsChanged)
    Q_PROPERTY(QVariantList sidebarRows READ sidebarRows NOTIFY startupChanged)
    Q_PROPERTY(int activeRepository READ activeRepository NOTIFY startupChanged)
    Q_PROPERTY(bool sidebarVisible READ sidebarVisible NOTIFY startupChanged)
    Q_PROPERTY(bool gitUnavailable READ gitUnavailable NOTIFY startupChanged)

public:
    explicit AppViewModel(QObject *parent = nullptr);
    ~AppViewModel() override;

    void initialize(const QStringList &repositoryPaths, const QString &gitOverride);
    Q_INVOKABLE void openRepository(const QString &path);
    Q_INVOKABLE void activateRepository(int id);
    Q_INVOKABLE void closeRepository(int id);
    Q_INVOKABLE void toggleSidebar();

    QString backendVersion() const;
    QString repositoryState() const;
    QString headSummary() const;
    QString headName() const;
    QString repositoryPath() const;
    QString operationName() const;
    QVariantList repositoryTabs() const;
    QVariantList sidebarRows() const;
    int activeRepository() const { return activeId_; }
    bool sidebarVisible() const;
    bool gitUnavailable() const { return gitProbeDone_ && !gitAvailable_; }
    bool startupDone() const;

signals:
    void startupChanged();
    void tabsChanged();

private:
    const RepoSession *activeSession() const;

    QThread workerThread_;
    QObject *worker_;
    std::vector<RepoSession> sessions_;
    int activeId_ = 0;
    int nextId_ = 1;
    bool gitProbeDone_ = false;
    bool gitAvailable_ = false;
};

} // namespace gitlane
