#pragma once

#include <QAbstractListModel>

#include <memory>
#include <set>
#include <vector>

namespace gitlane {
namespace core {
struct CommitDetails;
struct ChangedPath;
struct GraphPage;
struct GraphRow;
}

class GraphListModel final : public QAbstractListModel
{
public:
    enum Role { CommitId = Qt::UserRole + 1, Summary, Lane, Incoming, Through, Parents, Decorations, Ancestry };

    void setPage(std::shared_ptr<const core::GraphPage> page);
    void resetResults();
    void appendResults(std::shared_ptr<const core::GraphPage> page);
    QString commitAt(int row) const;
    int indexForCommit(const QString &id) const;
    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

private:
    const core::GraphRow *rowAt(int row) const;
    std::shared_ptr<const core::GraphPage> page_;
    std::vector<std::shared_ptr<const core::GraphPage>> results_;
    int resultCount_ = 0;
};

class ChangedFilesModel final : public QAbstractListModel
{
public:
    enum Role { Name = Qt::UserRole + 1, Path, PreviousPath, Kind, Depth, Folder, Expanded };

    void setDetails(std::shared_ptr<const core::CommitDetails> details);
    void toggleFolder(int row);
    const core::ChangedPath *pathAt(int row) const;
    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

private:
    void rebuildRows();

    std::shared_ptr<const core::CommitDetails> details_;
    std::vector<std::size_t> visibleRows_;
    std::set<std::size_t> collapsed_;
};

} // namespace gitlane
