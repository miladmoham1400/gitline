#pragma once

#include "hosting_provider.h"

#include <QObject>
#include <QThread>
#include <memory>

class HostingTransport;

class HostingViewModel final : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantMap state READ state NOTIFY changed)
public:
    explicit HostingViewModel(QObject *parent = nullptr, bool gitLab = false);
    ~HostingViewModel() override;
    QVariantMap state() const { return state_; }

    Q_INVOKABLE bool configureInstance(const QString &url);
    Q_INVOKABLE void restore();
    Q_INVOKABLE void loadAttention(const QString &kind, int page);
    Q_INVOKABLE void openAttention(const QString &repository, int number);
    Q_INVOKABLE void connectToken(const QString &token);
    Q_INVOKABLE void disconnectAccount();
    Q_INVOKABLE void selectRepository(const QString &name);
    Q_INVOKABLE void listPulls(const QString &filter, int page = 1);
    Q_INVOKABLE void openPull(int number);
    Q_INVOKABLE void loadRelated(const QString &kind, int page = 1);
    Q_INVOKABLE void createPull(const QString &title, const QString &head, const QString &base,
                                const QString &body, const QString &issues);
    Q_INVOKABLE void clone(const QString &destination);
    Q_INVOKABLE void openIssue(int number);

signals:
    void changed();
    void cloneRequested(const QString &source, const QString &destination);

private:
    using Completion = std::function<void(const QVariantMap &)>;
    void request(HostingAction action, const QString &item, int page, Completion done,
                 const QString &candidate = {}, const QVariantMap &fields = {},
                 std::function<void()> failed = {});
    void verify(const QString &candidate, bool save);
    void update(const QString &message = {}, bool busy = false);
    void showPull(const QVariantMap &pull);
    void resetRepository();
    void resetAttention();
    void openRepository(const QString &name, int pullNumber);
    QString credentialKey() const;

    const bool gitLab_;
    std::shared_ptr<const HostingProvider> provider_;
    QThread thread_;
    HostingTransport *transport_ = nullptr;
    QVariantMap state_;
    QString token_;
    bool restored_ = false;
};
