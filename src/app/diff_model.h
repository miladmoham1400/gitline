#pragma once

#include <QAbstractListModel>
#include <QVariantMap>
#include <QVector>

#include <atomic>
#include <memory>
#include <string>

namespace gitlane {

class DiffModel final : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(QString path READ path NOTIFY changed)
    Q_PROPERTY(QString previousPath READ previousPath NOTIFY changed)
    Q_PROPERTY(QString state READ state NOTIFY changed)
    Q_PROPERTY(QVariantMap before READ before NOTIFY changed)
    Q_PROPERTY(QVariantMap after READ after NOTIFY changed)
    Q_PROPERTY(int columns READ columns NOTIFY changed)
    Q_PROPERTY(bool truncated READ truncated NOTIFY changed)
    Q_PROPERTY(int whitespace READ whitespace WRITE setWhitespace NOTIFY changed)

public:
    explicit DiffModel(QObject *worker);
    void open(const std::string &directory, const std::string &commit, const std::string &oldPath,
              const std::string &newPath, const std::string &base = {});
    Q_INVOKABLE void clear();
    QString path() const;
    QString previousPath() const;
    QString state() const { return state_; }
    QVariantMap before() const { return before_; }
    QVariantMap after() const { return after_; }
    int columns() const { return columns_; }
    bool truncated() const { return truncated_; }
    int whitespace() const { return whitespace_; }
    void setWhitespace(int value);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

signals:
    void changed();

private:
    void reload();

    QObject *worker_;
    std::shared_ptr<std::atomic_uint> generation_ = std::make_shared<std::atomic_uint>(0);
    std::string directory_;
    std::string commit_;
    std::string base_;
    std::string oldPath_;
    std::string newPath_;
    QString state_;
    QVariantMap before_;
    QVariantMap after_;
    QVector<QVariantMap> rows_;
    int columns_ = 0;
    int whitespace_ = 0;
    bool truncated_ = false;
};

} // namespace gitlane
