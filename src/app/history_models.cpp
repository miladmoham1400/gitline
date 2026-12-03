#include "history_models.h"

#include "commit_details.h"
#include "commit_graph.h"

#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

#include <algorithm>
#include <utility>

namespace gitlane {
namespace {

QVariantList laneValues(const std::vector<std::size_t> &lanes)
{
    QVariantList values;
    values.reserve(static_cast<int>(lanes.size()));
    for (const auto lane : lanes)
        values.append(static_cast<int>(lane));
    return values;
}

} // namespace

void GraphListModel::setPage(std::shared_ptr<const core::GraphPage> page)
{
    if (page_ == page)
        return;

    beginResetModel();
    page_ = std::move(page);
    endResetModel();
}

void GraphListModel::resetResults()
{
    beginResetModel();
    results_.clear();
    resultCount_ = 0;
    endResetModel();
}

void GraphListModel::appendResults(std::shared_ptr<const core::GraphPage> page)
{
    if (page->rows.empty())
        return;

    const auto count = static_cast<int>(page->rows.size());
    beginInsertRows({}, resultCount_, resultCount_ + count - 1);
    results_.push_back(std::move(page));
    resultCount_ += count;
    endInsertRows();
}

const core::GraphRow *GraphListModel::rowAt(int row) const
{
    if (row < 0 || row >= rowCount())
        return nullptr;
    if (page_)
        return &page_->rows[static_cast<std::size_t>(row)];

    const auto position = static_cast<std::size_t>(row);
    const auto next = std::upper_bound(results_.begin(), results_.end(), position,
        [](auto offset, const auto &page) { return offset < page->offset; });
    const auto &page = *std::prev(next);
    return &page->rows[position - page->offset];
}

QString GraphListModel::commitAt(int row) const
{
    const auto *item = rowAt(row);
    return item ? QString::fromLatin1(item->id.c_str()) : QString();
}

int GraphListModel::indexForCommit(const QString &id) const
{
    if (id.isEmpty())
        return -1;
    const auto desired = id.toLatin1().toStdString();
    for (int i = 0; i < rowCount(); ++i) {
        if (rowAt(i)->id == desired)
            return i;
    }
    return -1;
}

int GraphListModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : page_ ? static_cast<int>(page_->rows.size()) : resultCount_;
}

QVariant GraphListModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= rowCount())
        return {};

    const auto &row = *rowAt(index.row());
    switch (role) {
    case CommitId: return QString::fromLatin1(row.id.c_str());
    case Summary: return QString::fromUtf8(row.summary.c_str());
    case Lane: return static_cast<int>(row.lane);
    case Incoming: return row.incoming;
    case Through: return laneValues(row.through);
    case Parents: return laneValues(row.parentLanes);
    case Ancestry: {
        QStringList parents;
        for (const auto &parent : row.ancestry)
            parents.append(QString::fromLatin1(parent.c_str()));
        return parents;
    }
    case Decorations: {
        QVariantList refs;
        for (const auto &ref : row.refs) {
            refs.append(QVariantMap{
                {QStringLiteral("label"), QString::fromUtf8(ref.label.c_str())},
                {QStringLiteral("kind"), static_cast<int>(ref.kind)},
            });
        }
        return refs;
    }
    default: return {};
    }
}

QHash<int, QByteArray> GraphListModel::roleNames() const
{
    return {{CommitId, "commitId"}, {Summary, "summary"}, {Lane, "commitLane"}, {Incoming, "incomingLane"},
            {Through, "throughLanes"}, {Parents, "parentLanes"}, {Decorations, "decorations"}, {Ancestry, "ancestry"}};
}

void ChangedFilesModel::setDetails(std::shared_ptr<const core::CommitDetails> details)
{
    if (details_ == details)
        return;

    beginResetModel();
    details_ = std::move(details);
    collapsed_.clear();
    rebuildRows();
    endResetModel();
}

const core::ChangedPath *ChangedFilesModel::pathAt(int row) const
{
    return row >= 0 && row < rowCount() ? &details_->paths[visibleRows_[static_cast<std::size_t>(row)]] : nullptr;
}

void ChangedFilesModel::toggleFolder(int row)
{
    if (row < 0 || row >= rowCount())
        return;
    const auto index = visibleRows_[static_cast<std::size_t>(row)];
    if (details_->paths[index].kind != core::ChangeKind::Directory)
        return;

    const auto end = details_->paths[index].subtreeEnd;
    if (collapsed_.erase(index)) {
        std::vector<std::size_t> added;
        for (auto i = index + 1; i < end;) {
            added.push_back(i);
            i = collapsed_.count(i) ? details_->paths[i].subtreeEnd : i + 1;
        }
        beginInsertRows({}, row + 1, row + static_cast<int>(added.size()));
        visibleRows_.insert(visibleRows_.begin() + row + 1, added.begin(), added.end());
        endInsertRows();
    } else {
        const auto first = visibleRows_.begin() + row + 1;
        const auto last = std::lower_bound(first, visibleRows_.end(), end);
        collapsed_.insert(index);
        beginRemoveRows({}, row + 1, row + static_cast<int>(last - first));
        visibleRows_.erase(first, last);
        endRemoveRows();
    }

    emit dataChanged(this->index(row, 0), this->index(row, 0), {Expanded});
}

void ChangedFilesModel::rebuildRows()
{
    visibleRows_.clear();
    if (!details_)
        return;

    for (std::size_t i = 0; i < details_->paths.size();) {
        visibleRows_.push_back(i);
        i = collapsed_.count(i) ? details_->paths[i].subtreeEnd : i + 1;
    }
}

int ChangedFilesModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : static_cast<int>(visibleRows_.size());
}

QVariant ChangedFilesModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= rowCount())
        return {};

    const auto pathIndex = visibleRows_[static_cast<std::size_t>(index.row())];
    const auto &path = details_->paths[pathIndex];
    switch (role) {
    case Name: return QString::fromUtf8(path.name.c_str());
    case Path: return QString::fromUtf8(path.path.c_str());
    case PreviousPath: return QString::fromUtf8(path.previousPath.c_str());
    case Kind: return static_cast<int>(path.kind);
    case Depth: return path.depth;
    case Folder: return path.kind == core::ChangeKind::Directory;
    case Expanded: return !collapsed_.count(pathIndex);
    default: return {};
    }
}

QHash<int, QByteArray> ChangedFilesModel::roleNames() const
{
    return {{Name, "entryName"}, {Path, "entryPath"}, {PreviousPath, "previousPath"}, {Kind, "changeKind"},
            {Depth, "entryDepth"}, {Folder, "isFolder"}, {Expanded, "isExpanded"}};
}

} // namespace gitlane
