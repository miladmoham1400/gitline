#pragma once

#include <QJsonObject>
#include <QObject>
#include <QPointer>
#include <QUrl>
#include <QVariantMap>

class QProcess;

namespace gitlane {

class ModelConnectivity final : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantMap state READ state NOTIFY changed)

public:
    explicit ModelConnectivity(QObject *parent = nullptr);
    ~ModelConnectivity() override;
    QVariantMap state() const;
    void setRepository(int tab, const QString &commonDirectory);
    bool canReview() const;
    QString reviewWorkflow(const QString &instruction, const QString &context, const QJsonObject &format = {});
    QString responseFor(const QString &reviewId) const;

    Q_INVOKABLE bool save(bool enabled, const QString &baseUrl, const QString &model, bool useKey);
    Q_INVOKABLE void setNeverSend(bool denied);
    Q_INVOKABLE void saveKey(const QString &token);
    Q_INVOKABLE void deleteKey();
    Q_INVOKABLE void previewConnection();
    Q_INVOKABLE void confirm(const QString &reviewId);
    Q_INVOKABLE void cancel();

signals:
    void changed();

private:
    QUrl requestUrl() const;
    bool neverSend() const;
    bool allowed() const;
    QString review(const QString &text, const QString &instruction = {}, const QJsonObject &format = {});
    void transmit(quint64 version, const QString &reviewId, const QUrl &url, const QByteArray &body, const QString &token);
    void invalidate();
    void showStatus(const QString &text);
    QString credentialKey() const;

    QJsonObject config_;
    QString repositoryKey_;
    int tab_ = 0;
    bool policyWriteFailed_ = false;
    bool configWriteFailed_ = false;
    quint64 generation_ = 0;
    QString reviewId_;
    QUrl reviewedUrl_;
    QByteArray payload_;
    QPointer<QProcess> process_;
    bool busy_ = false;
    bool editingKey_ = false;
    QString status_;
    QString response_;
    QString completedReview_;
};

} // namespace gitlane
