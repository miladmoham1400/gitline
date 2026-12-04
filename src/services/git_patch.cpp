#include "git_patch.h"

#include "git_write_queue.h"
#include "repository_scope.h"

#include <QCryptographicHash>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QRegularExpression>
#include <QSet>

namespace gitlane {
namespace {

constexpr qint64 byteLimit = 512 * 1024;
constexpr int lineLimit = 6000;

bool validPath(const QString &path)
{
    if (path.isEmpty() || QDir::isAbsolutePath(path) || path.contains(QChar::Null)
        || path.contains('\\') || path.contains(':'))
        return false;
    for (const auto &part : path.split('/'))
        if (part.isEmpty() || part == "." || part == ".." || part.compare(".git", Qt::CaseInsensitive) == 0)
            return false;
    return true;
}

QByteArray diffBytes(const GitCommand &command, bool noIndex, bool &large)
{
    QProcess process;
    process.setWorkingDirectory(command.workingDirectory);
    process.setProcessEnvironment(command.environment);
    process.setStandardErrorFile(QProcess::nullDevice());
    process.start(command.executable, command.arguments);
    process.closeWriteChannel();
    QElapsedTimer clock;
    clock.start();
    QByteArray bytes;
    do {
        process.waitForReadyRead(qMax(0, 3000 - int(clock.elapsed())));
        bytes += process.readAllStandardOutput();
        large = bytes.size() > byteLimit;
        if (large || (process.state() != QProcess::NotRunning && clock.elapsed() >= 3000)) {
            process.kill();
            process.waitForFinished(1000);
            return {};
        }
    } while (process.state() != QProcess::NotRunning);

    return process.exitStatus() == QProcess::NormalExit && (process.exitCode() == 0 || (noIndex && process.exitCode() == 1))
        ? bytes : QByteArray{};
}

bool parsePatch(PatchPreview &preview)
{
    const auto lines = preview.raw.split('\n');
    static const QRegularExpression delimiter(QStringLiteral("^@@ -(\\d+)(?:,(\\d+))? \\+(\\d+)(?:,(\\d+))? @@"));
    bool body = false;
    int id = 0;
    int expectedOld = 0;
    int expectedNew = 0;
    for (int i = 0; i + 1 < lines.size(); ++i) {
        const auto &line = lines.at(i);
        if (line.startsWith("@@ ")) {
            const auto match = delimiter.match(QString::fromLatin1(line));
            if (!match.hasMatch() || expectedOld || expectedNew)
                return false;
            expectedOld = match.captured(2).isEmpty() ? 1 : match.captured(2).toInt();
            expectedNew = match.captured(4).isEmpty() ? 1 : match.captured(4).toInt();
            preview.hunks.push_back({line, match.captured(1).toInt(), match.captured(3).toInt(), {}});
            body = true;
        } else if (!body) {
            if (i && line.startsWith("diff --git "))
                return false;
            preview.header += line + '\n';
        } else if (line == "\\ No newline at end of file") {
            auto &rows = preview.hunks.last().lines;
            if (rows.isEmpty() || !rows.last().marker.isEmpty())
                return false;
            rows.last().marker = line;
        } else if (line.startsWith(' ') || line.startsWith('-') || line.startsWith('+')) {
            expectedOld -= !line.startsWith('+');
            expectedNew -= !line.startsWith('-');
            if (expectedOld < 0 || expectedNew < 0)
                return false;
            preview.hunks.last().lines.push_back({line, {}, line.startsWith(' ') ? -1 : id++});
        } else {
            return false;
        }
    }
    return body && !expectedOld && !expectedNew;
}

QByteArray assemble(const PatchPreview &preview, PatchLevel level, int selectedHunk, const QVariantList &selectedLines)
{
    if (level == PatchLevel::File)
        return preview.raw;
    if (preview.state != PatchPreview::State::Text)
        return {};
    if (level == PatchLevel::Hunk && (selectedHunk < 0 || selectedHunk >= preview.hunks.size()))
        return {};

    QSet<int> wanted;
    for (const auto &value : selectedLines) {
        bool ok = false;
        const int id = value.toInt(&ok);
        if (!ok || id < 0)
            return {};
        wanted.insert(id);
    }
    QByteArray result;
    int offset = 0;
    for (int index = 0; index < preview.hunks.size(); ++index) {
        const auto &hunk = preview.hunks.at(index);
        int oldSize = 0;
        int newSize = 0;
        bool changed = false;
        bool oldEnded = false;
        bool newEnded = false;
        bool valid = true;
        QByteArray body;
        for (const auto &line : hunk.lines) {
            auto text = line.text;
            const bool select = line.id >= 0
                && (level == PatchLevel::Hunk ? index == selectedHunk : wanted.remove(line.id));
            if (!select && text.startsWith('+'))
                continue;
            if (!select && text.startsWith('-'))
                text[0] = ' ';
            changed |= select;
            const bool oldSide = !text.startsWith('+');
            const bool newSide = !text.startsWith('-');
            valid &= !(oldSide && oldEnded) && !(newSide && newEnded);
            oldSize += oldSide;
            newSize += newSide;
            body += text + '\n';
            if (!line.marker.isEmpty()) {
                body += line.marker + '\n';
                oldEnded |= oldSide;
                newEnded |= newSide;
            }
        }
        if (!changed)
            continue;
        if (!valid)
            return {};
        const int oldBoundary = oldSize == 0 ? hunk.oldStart : hunk.oldStart - 1;
        const int newStart = oldBoundary + offset + (newSize != 0);
        result += "@@ -" + QByteArray::number(hunk.oldStart) + ',' + QByteArray::number(oldSize)
            + " +" + QByteArray::number(newStart) + ',' + QByteArray::number(newSize) + " @@\n" + body;
        offset += newSize - oldSize;
    }
    return result.isEmpty() || !wanted.isEmpty() ? QByteArray{} : preview.header + result;
}

} // namespace

QVariantList PatchPreview::display() const
{
    QVariantList result;
    for (int index = 0; index < hunks.size(); ++index) {
        const auto &hunk = hunks.at(index);
        result.push_back(QVariantMap{{"text", QString::fromUtf8(hunk.header)}, {"hunk", index}, {"line", -1}});
        for (const auto &line : hunk.lines) {
            result.push_back(QVariantMap{{"text", QString::fromUtf8(line.text)}, {"hunk", -1}, {"line", line.id}});
            if (!line.marker.isEmpty())
                result.push_back(QVariantMap{{"text", QString::fromUtf8(line.marker)}, {"hunk", -1}, {"line", -1}});
        }
    }
    return result;
}

PatchPreview readPatch(const WriteTarget &target, const QString &executable, const PatchSource &source)
{
    PatchPreview preview;
    if (target.bare || target.directory.isEmpty() || executable.isEmpty() || !validPath(source.path)
        || (source.untracked && source.action == PatchAction::Unstage))
        return preview;

    const QFileInfo worktreeFile(QDir(target.directory).filePath(source.path));
    if (source.action != PatchAction::Unstage) {
        if (worktreeFile.isSymLink() || (worktreeFile.exists() && !worktreeFile.isFile()))
            return preview;
        if (worktreeFile.size() > byteLimit) {
            preview.state = PatchPreview::State::Large;
            return preview;
        }
    }
    bool indexLarge = false;
    const auto indexEntry = diffBytes(boundGitCommand(target, executable,
        {"--literal-pathspecs", "ls-files", "--stage", "-z", "--", source.path}), false, indexLarge);
    if (indexLarge || (source.untracked && !indexEntry.isEmpty()))
        return preview;
    QStringList args{"--literal-pathspecs", "diff", "--no-ext-diff", "--no-textconv", "--no-renames",
                     "--no-color", "--no-relative", "--src-prefix=a/", "--dst-prefix=b/", "--full-index",
                     "--unified=3", "--no-indent-heuristic", "--diff-algorithm=myers",
                     "--output-indicator-new=+", "--output-indicator-old=-", "--output-indicator-context= "};
    if (source.action != PatchAction::Stage)
        args << "-R";
    if (source.untracked)
        args << "--no-index" << "--" << "/dev/null" << ("./" + source.path);
    else {
        if (source.action == PatchAction::Unstage)
            args << "--cached";
        args << "--" << source.path;
    }
    bool large = false;
    preview.raw = diffBytes(boundGitCommand(target, executable, args), source.untracked, large);
    if (large || preview.raw.count('\n') > lineLimit) {
        preview.state = PatchPreview::State::Large;
        return preview;
    }
    if (preview.raw.contains("\nBinary files ") || preview.raw.contains("\nGIT binary patch")
        || preview.raw.contains('\0')) {
        preview.state = PatchPreview::State::Binary;
        return preview;
    }
    if (preview.raw.isEmpty() || !parsePatch(preview)) {
        // An empty-file add/delete has no text hunk, but the mode header is
        // still a valid whole-file diff.
        if (!preview.raw.startsWith("diff --git ") || preview.raw.count("\ndiff --git ") != 0
            || !(preview.raw.contains("\nnew file mode ") || preview.raw.contains("\ndeleted file mode ")
                 || (preview.raw.contains("\nold mode ") && preview.raw.contains("\nnew mode "))))
            return {};
        preview.hunks.clear();
        preview.header = preview.raw;
    }

    QCryptographicHash hash(QCryptographicHash::Sha256);
    hash.addData(indexEntry);
    hash.addData(preview.raw);
    if (source.action != PatchAction::Unstage && worktreeFile.exists()) {
        QFile file(worktreeFile.filePath());
        if (!file.open(QIODevice::ReadOnly))
            return {};
        const auto bytes = file.read(byteLimit + 1);
        if (bytes.size() > byteLimit || file.error() != QFileDevice::NoError)
            return {};
        hash.addData(bytes);
    }
    preview.guard = {source, hash.result()};
    preview.state = preview.header.contains("\nnew file mode ") || preview.header.contains("\ndeleted file mode ")
        || preview.header.contains("\nold mode ") ? PatchPreview::State::WholeFileOnly : PatchPreview::State::Text;
    return preview;
}

WritePlan patchPlan(const PatchPreview &preview, PatchLevel level, int hunk, const QVariantList &lines)
{
    if (preview.guard.fingerprint.isEmpty())
        return {};
    const auto bytes = assemble(preview, level, hunk, lines);
    if (bytes.isEmpty())
        return {};

    const auto &source = preview.guard.source;
    const bool discard = source.action == PatchAction::Discard;
    WritePlan plan;
    plan.summary = discard ? QObject::tr("Discard selected changes")
        : source.action == PatchAction::Stage ? QObject::tr("Stage selected changes") : QObject::tr("Unstage selected changes");
    plan.patchGuard = preview.guard;
    if (discard)
        plan.recovery.paths << source.path;

    if (source.untracked) {
        // Creation and removal use literal paths; selection is whole-file only.
        const QStringList args = discard ? QStringList{"--literal-pathspecs", "clean", "-f", "--", source.path}
                                         : QStringList{"--literal-pathspecs", "add", "--", source.path};
        plan.steps.push_back({args, discard ? Worktree : Index, {}});
    } else {
        QStringList args{"-c", "apply.ignoreWhitespace=no", "apply", "--whitespace=nowarn"};
        if (!discard)
            args << "--cached";
        args << "-";
        plan.steps.push_back({args, discard ? Worktree : Index, bytes});
    }
    return plan;
}

} // namespace gitlane
