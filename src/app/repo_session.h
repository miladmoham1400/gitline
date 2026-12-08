#pragma once

#include "git_reader.h"
#include "git_write_queue.h"

#include <QString>
#include <QVariantList>
#include <QVariantMap>

#include <atomic>

namespace gitlane {
namespace core { struct CommitDetails; }

struct RepoSession
{
    int id;
    QString requestedPath;
    bool loading = true;
    bool sidebarVisible = true;
    QStringList pinnedRefs;
    QStringList hiddenRefs;
    bool showingHiddenRefs = false;
    bool writingRef = false;
    bool writingHistory = false;
    bool writingConflict = false;
    bool writingRepositoryTools = false;
    quint64 toolsRequest = 0;
    QVariantMap tools;
    QVariantMap health;
    QVariantMap maintenance;
    std::optional<MaintenanceReview> maintenanceReview;
    quint64 maintenanceRequest = 0;
    quint64 maintenanceJob = 0;
    std::shared_ptr<std::atomic_bool> healthCancellation;
    bool writingRecovery = false;
    quint64 recoveryListing = 0;
    quint64 recoveryInspection = 0;
    quint64 recoveryPruning = 0;
    QVariantList recoveryRows;
    RecoveryPreview recoveryReview;
    QString recoveryFeedback;
    bool conflictPending = false;
    quint64 conflictRequest = 0;
    std::shared_ptr<const ConflictPreview> conflict;
    bool undoingHistory = false;
    QStringList historyJournals;
    std::shared_ptr<const RebasePreview> rebase;
    quint64 rebaseRequest = 0;
    quint64 predictionRequest = 0;
    QVariantMap rebasePrediction;
    bool rebasePending = false;
    quint64 splitRequest = 0;
    QVariantMap splitPreview;
    bool undoingRef = false;
    QString lastRefChange;
    QString settingsKey;
    QJsonObject productivity;
    QVariantMap fileInvestigation;
    quint64 investigationRequest = 0;
    WriteTarget writeTarget;
    std::shared_ptr<const core::RepositorySnapshot> snapshot;
    std::size_t graphPageIndex = 0;
    bool graphPending = false;
    unsigned graphGeneration = 0;
    bool statusFailed = false;
    bool amendCommit = false;
    bool draftInitialized = false;
    bool amendInitialized = false;
    QString draft;
    QString amendDraft;
    QString writeFeedback;
    bool writeError = false;
    bool awaitingWriteRefresh = false;
    quint64 changesWrite = 0;
    bool writingCommit = false;
    bool writingAmend = false;
    bool writingDiscard = false;
    bool writingPatch = false;
    bool undoingDiscard = false;
    QString lastDiscard;
    QString patchPath;
    QString patchError;
    bool patchStaged = false;
    int patchAction = 0;
    quint64 patchRevision = 0;
    std::shared_ptr<const PatchPreview> patch;
    QString selectedCommit;
    QString rangeBase;
    bool detailsPending = false;
    std::shared_ptr<const core::CommitDetails> details;
    std::shared_ptr<std::atomic_uint> detailGeneration = std::make_shared<std::atomic_uint>(0);
};

} // namespace gitlane
