#include "git_remote.h"

#include "git_reader.h"
#include "repository_scope.h"

#include <QDir>
#include <QRegularExpression>
#include <QUrl>

namespace gitlane {
namespace {

bool oid(const QString &value)
{
    static const QRegularExpression hex(QStringLiteral("^(?:[0-9a-f]{40}|[0-9a-f]{64})$"));
    return hex.match(value).hasMatch();
}

QStringList networkArguments()
{
    return {"-c", "protocol.ext.allow=never"};
}

} // namespace

bool validCloneSource(const QString &source)
{
    if (source.isEmpty() || source != source.trimmed() || source.contains(QChar::Null)
        || source.contains('\n') || source.contains('\r') || source.contains("::"))
        return false;
    if (source.contains("://")) {
        const QUrl url(source, QUrl::StrictMode);
        if (!url.isValid() || url.hasQuery() || url.hasFragment() || !url.password().isEmpty())
            return false;
        const auto scheme = url.scheme();
        if (scheme == "ssh")
            return !url.host().isEmpty() && !url.userInfo().contains(':');
        if (scheme == "https" || scheme == "http" || scheme == "git")
            return !url.host().isEmpty() && url.userInfo().isEmpty();
        return scheme == "file" && url.userInfo().isEmpty() && (url.host().isEmpty() || url.host() == "localhost");
    }
    // A filesystem path or the conventional SSH [user@]host:path form.
    static const QRegularExpression scp(QStringLiteral("^(?:[A-Za-z0-9_.-]+@)?[A-Za-z0-9_.-]+:[^\\r\\n]+$"));
    return QDir::isAbsolutePath(source) || !source.contains(':') || scp.match(source).hasMatch();
}

WritePlan clonePlan(const QString &source, const QString &destination)
{
    if (!validCloneSource(source) || destination.isEmpty())
        return {};
    auto args = networkArguments();
    args << "clone" << "--progress" << "--no-recurse-submodules" << "--" << source << destination;
    WritePlan plan{{{args, Refs, {}, true}}, false, {}, QObject::tr("Clone repository")};
    plan.cloneDestination = destination;
    return plan;
}

WritePlan remotePlan(RemoteAction action, const QString &remote, const QString &branch,
                     const ExpectedWriteHead &source, const QString &lease)
{
    if (!core::validLocalRefName(remote.toUtf8().toStdString(), false))
        return {};
    if (action != RemoteAction::Fetch && (!core::validLocalRefName(branch.toUtf8().toStdString(), false)
        || source.branch.isEmpty() || !oid(source.id)))
        return {};

    WritePlan plan;
    plan.requiresRecovery = false;
    plan.remoteName = remote;
    auto args = networkArguments();
    if (action == RemoteAction::Fetch) {
        args << "fetch" << "--progress" << "--no-recurse-submodules" << "--no-tags"
             << "--no-prune-tags" << "--refmap=" << "--" << remote
             << "+refs/heads/*:refs/remotes/" + remote + "/*";
        plan.steps.push_back({args, Refs, {}, true});
        plan.summary = QObject::tr("Fetch remote");
        return plan;
    }
    const auto remoteRef = "refs/heads/" + branch;
    plan.expectedHead = source;
    if (action == RemoteAction::Pull) {
        const auto tracking = "refs/remotes/" + remote + "/" + branch;
        plan.pullTrackingRef = tracking;
        args << "fetch" << "--progress" << "--no-tags" << "--no-recurse-submodules"
             << "--no-prune-tags" << "--no-write-fetch-head" << "--refmap=" << "--" << remote << remoteRef + ":" + tracking;
        plan.steps.push_back({args, Refs, {}, true});
        plan.steps.push_back({{"merge", "--ff-only", "--no-overwrite-ignore", "--no-autostash", "--no-squash", "--", tracking},
                              Head | Refs | Index | Worktree, {}});
        plan.summary = QObject::tr("Pull fast-forward");
        return plan;
    }
    args << "push" << "--porcelain" << "--progress" << "--no-follow-tags" << "--recurse-submodules=no";
    if (action == RemoteAction::ForcePush) {
        if (!oid(lease))
            return {};
        args << "--force-with-lease=" + remoteRef + ":" + lease;
        plan.explicitLease = true;
    }
    args << "--" << remote << source.id + ":" + remoteRef;
    plan.steps.push_back({args, Refs, {}, true});
    plan.summary = action == RemoteAction::ForcePush ? QObject::tr("Push with lease") : QObject::tr("Push branch");
    return plan;
}

} // namespace gitlane
