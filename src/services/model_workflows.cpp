#include "model_workflows.h"
#include "git_conflict.h"
#include "git_write_queue.h"

#include <QElapsedTimer>
#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QRegularExpression>
#include <QSet>

namespace gitlane {
namespace {

constexpr int contextLimit = 32 * 1024;
constexpr int readTimeout = 8000;

QString message(const char *text)
{
    return QCoreApplication::translate("ModelWorkflows", text);
}

std::optional<QByteArray> readGit(const WriteTarget &target, const QString &git,
                                  const QStringList &arguments, int limit, QString &error)
{
    if (git.isEmpty()) {
        error = message("Model workflows require a working Git executable.");
        return std::nullopt;
    }
    auto command = boundGitCommand(target, git,
        QStringList{"--no-optional-locks", "--no-replace-objects", "-c", "core.fsmonitor=false"} + arguments);
    command.environment.insert("GIT_ALLOW_PROTOCOL", "");
    command.environment.insert("GIT_NO_LAZY_FETCH", "1");
    command.environment.insert("GIT_TERMINAL_PROMPT", "0");
    for (const auto &name : command.environment.keys())
        if (name.startsWith("GIT_TRACE", Qt::CaseInsensitive) || name == "GIT_CURL_VERBOSE")
            command.environment.remove(name);
    QProcess process;
    process.setWorkingDirectory(command.workingDirectory);
    process.setProcessEnvironment(command.environment);
    process.setStandardErrorFile(QProcess::nullDevice());
    process.start(command.executable, command.arguments);
    process.closeWriteChannel();
    QByteArray data;
    QElapsedTimer clock;
    clock.start();
    while (process.state() != QProcess::NotRunning) {
        process.waitForReadyRead(100);
        data += process.readAllStandardOutput();
        if (data.size() > limit || clock.hasExpired(readTimeout)) {
            process.kill();
            process.waitForFinished(1000);
            error = data.size() > limit ? message("The Git context is too large to send.")
                                       : message("Reading the local Git context timed out.");
            return std::nullopt;
        }
    }
    data += process.readAllStandardOutput();
    if (data.size() > limit) {
        error = message("The Git context is too large to send.");
        return std::nullopt;
    }
    if (process.error() == QProcess::FailedToStart || process.exitStatus() != QProcess::NormalExit ||
        process.exitCode() != 0) {
        error = message("Could not read the selected context from the local repository.");
        return std::nullopt;
    }
    return data;
}

bool objectId(const QString &id)
{
    static const QRegularExpression pattern(QStringLiteral("\\A(?:[a-f0-9]{40}|[a-f0-9]{64})\\z"));
    return pattern.match(id).hasMatch();
}

QString branchId(const WriteTarget &target, const QString &git, const QString &branch,
                 const QString &remote, QString &error)
{
    // Do not accept revision expressions, option syntax, or ref ambiguity from input.
    if (branch.isEmpty() || branch.size() > 255 || branch.startsWith("refs/") ||
        branch.contains(QRegularExpression(QStringLiteral("[~^:?*\\[\\s\\\\]|@\\{|\\.\\.")))) {
        error = message("Enter a plain local branch name.");
        return {};
    }
    QStringList refs{"refs/heads/" + branch};
    if (!remote.isEmpty())
        refs << "refs/remotes/" + remote + '/' + branch;
    for (const auto &ref : refs) {
        const auto output = readGit(target, git, {"rev-parse", "--verify", "--end-of-options", ref + "^{commit}"}, 256, error);
        const auto id = output ? QString::fromLatin1(output->trimmed()) : QString{};
        if (objectId(id)) {
            error.clear();
            return id;
        }
    }
    error = message("Both branches must be available locally. Check the names and fetch first if needed.");
    return {};
}

} // namespace

ModelPrompt readModelPrompt(const WriteTarget &target, const QString &git, const QString &action,
                            const QVariantMap &options, const std::shared_ptr<const ConflictPreview> &conflict)
{
    ModelPrompt prompt;
    const auto commit = options.value("commit").toString();
    const QStringList diffOptions{"--no-color", "--no-ext-diff", "--no-textconv", "--no-renames"};
    QByteArray context;
    QStringList arguments;
    if (action == "message") {
        prompt.instruction = "Write a concise Git commit message for the staged diff. Return the message only.";
        arguments = QStringList{"diff", "--cached"} + diffOptions + QStringList{"--"};
    } else if (action == "explain" || action == "split") {
        if (!objectId(commit))
            return {{}, {}, message("Select a commit first.")};
        if (action == "split") {
            const auto paths = options.value("paths").toStringList();
            if (paths.size() < 2)
                return {{}, {}, message("This commit has too few files to split.")};
            prompt.instruction = "Group this commit into two coherent changes. Return one JSON object with exactly "
                                 "firstPaths (an array containing a nonempty proper subset of the listed paths), "
                                 "firstMessage and secondMessage (one-line strings). Use the exact listed paths.";
            const auto names = QJsonArray::fromStringList(paths);
            const QJsonObject items{{"type", "string"}, {"enum", names}};
            const QJsonObject selection{{"type", "array"}, {"items", items},
                                        {"minItems", 1}, {"maxItems", paths.size() - 1}};
            const QJsonObject subject{{"type", "string"}, {"minLength", 1}, {"maxLength", 120}};
            const QJsonObject properties{{"firstPaths", selection}, {"firstMessage", subject}, {"secondMessage", subject}};
            const QJsonObject schema{{"type", "object"}, {"properties", properties}, {"additionalProperties", false},
                                     {"required", QJsonArray{"firstPaths", "firstMessage", "secondMessage"}}};
            prompt.responseFormat = {{"type", "json_schema"},
                                     {"json_schema", QJsonObject{{"name", "commit_split"}, {"strict", true}, {"schema", schema}}}};
            context = "Eligible file paths: " + QJsonDocument(names).toJson(QJsonDocument::Compact) + '\n';
        } else {
            prompt.instruction = "Explain this commit's purpose and main changes concisely. Distinguish evidence from guesses.";
        }
        arguments = QStringList{"show", "--format=%B", "--patch", "--root", "--diff-merges=first-parent"}
            + diffOptions + QStringList{commit, "--"};
    } else if (action == "pull") {
        prompt.instruction = "Draft a pull request description from the branch diff. Summarize the changes "
                             "and list verification steps. Do not claim tests were run without evidence.";
        const auto remote = options.value("remote").toString();
        const auto base = branchId(target, git, options.value("base").toString(), remote, prompt.error);
        if (base.isEmpty())
            return prompt;
        const auto head = branchId(target, git, options.value("head").toString(), remote, prompt.error);
        if (head.isEmpty())
            return prompt;
        context = "Base: " + options.value("base").toString().toUtf8()
            + "\nHead: " + options.value("head").toString().toUtf8() + '\n';
        arguments = QStringList{"diff"} + diffOptions + QStringList{base + "..." + head, "--"};
    } else if (action == "conflict") {
        if (!conflict || !conflict->text || conflict->largeText || !conflict->error.isEmpty())
            return {{}, {}, message("Select a readable text conflict first.")};
        prompt.instruction = "Explain the conflicting changes and suggest a manual resolution and checks. "
                             "Return advice only. Do not produce executable instructions.";
        context = "File: " + conflict->path.toUtf8() + '\n';
        const char *labels[]{"Base", "Ours", "Theirs"};
        for (std::size_t i = 0; i != conflict->sides.size(); ++i) {
            const auto &bytes = conflict->sides[i].bytes;
            if (bytes.size() > contextLimit - context.size())
                return {{}, {}, message("The conflict is too large to send.")};
            context += QByteArray(labels[i]) + ":\n" + bytes + '\n';
        }
    } else {
        return {{}, {}, message("Choose a supported model workflow.")};
    }

    if (!arguments.isEmpty()) {
        if (context.size() >= contextLimit)
            return {{}, {}, message("The Git context is too large to send.")};
        const auto output = readGit(target, git, arguments, contextLimit - context.size(), prompt.error);
        if (!output)
            return prompt;
        if (output->trimmed().isEmpty())
            return {{}, {}, message("There are no changes in the selected context.")};
        context += *output;
    }
    if (context.size() > contextLimit)
        return {{}, {}, message("The Git context is too large to send.")};
    prompt.context = QString::fromUtf8(context);
    if (prompt.context.toUtf8() != context || context.contains('\0'))
        return {{}, {}, message("This workflow only sends valid UTF-8 text.")};
    return prompt;
}

QVariantMap parseModelSplit(const QString &response, const QStringList &paths)
{
    const auto result = QJsonDocument::fromJson(response.toUtf8()).object();
    const auto first = result.value("firstMessage").toString().trimmed();
    const auto second = result.value("secondMessage").toString().trimmed();
    const auto invalid = [](const QString &text) {
        return text.isEmpty() || text.size() > 500 || text.contains(QRegularExpression("[\\r\\n\\x00]"));
    };
    if (invalid(first) || invalid(second))
        return {};
    QStringList selection;
    QSet<QString> seen;
    const QSet<QString> eligible(paths.begin(), paths.end());
    for (const auto &value : result.value("firstPaths").toArray()) {
        const auto path = value.toString();
        if (!eligible.contains(path) || seen.contains(path))
            return {};
        seen.insert(path);
        selection << path;
    }
    if (selection.isEmpty() || selection.size() >= eligible.size())
        return {};
    return {{"firstPaths", selection}, {"firstMessage", first}, {"secondMessage", second}};
}

} // namespace gitlane
