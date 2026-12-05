#pragma once

#include <QByteArray>
#include <QStringList>
#include <QVector>
#include <QVariantMap>
#include <array>

namespace gitlane {

struct WriteTarget;
struct WritePlan;

struct ConflictSide
{
    QString path;
    QByteArray oid;
    QByteArray bytes;
    unsigned mode = 0;
};

struct ConflictHunk
{
    QByteArray prefix;
    std::array<QByteArray, 3> alternatives; // Base, ours, theirs.
};

struct ConflictPreview
{
    QString path;
    QStringList paths;
    std::array<ConflictSide, 3> sides;
    QByteArray fingerprint;
    QVector<ConflictHunk> hunks;
    QByteArray suffix;
    QByteArray working;
    bool text = false;
    bool largeText = false;
    bool rename = false;
    QString error;

    QVariantMap view() const;
};

struct ConflictResolution
{
    QString path;
    QByteArray fingerprint;
    QString destination;
    QByteArray bytes;
    int side = -1; // -1 for an edited or assembled text result.
    bool executable = false;
};

ConflictPreview readConflict(const WriteTarget &target, const QString &path, const QString &git = {});
bool prepareConflictWrite(const WriteTarget &target, WritePlan &plan);
bool writeConflictFiles(const WriteTarget &target, const WritePlan &plan);

} // namespace gitlane
