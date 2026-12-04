#pragma once

#include <QByteArray>
#include <QString>
#include <QVariantList>
#include <QVector>

namespace gitlane {

struct WriteTarget;
struct WritePlan;

enum class PatchAction { Stage, Unstage, Discard };
enum class PatchLevel { File, Hunk, Lines };

struct PatchSource
{
    QString path;
    PatchAction action = PatchAction::Stage;
    bool untracked = false;
};

struct PatchGuard
{
    PatchSource source;
    QByteArray fingerprint;
};

struct PatchLine
{
    QByteArray text;
    QByteArray marker;
    int id = -1;
};

struct PatchHunk
{
    QByteArray header;
    int oldStart = 0;
    int newStart = 0;
    QVector<PatchLine> lines;
};

struct PatchPreview
{
    enum class State { Unavailable, Text, WholeFileOnly, Binary, Large };
    State state = State::Unavailable;
    PatchGuard guard;
    QByteArray raw;
    QByteArray header;
    QVector<PatchHunk> hunks;

    QVariantList display() const;
};

PatchPreview readPatch(const WriteTarget &target, const QString &executable, const PatchSource &source);
WritePlan patchPlan(const PatchPreview &preview, PatchLevel level, int hunk, const QVariantList &lines);

} // namespace gitlane
