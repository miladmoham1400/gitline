#include "diff_model.h"

#include "file_diff.h"

#include <QBuffer>
#include <QFileInfo>
#include <QImage>
#include <QImageReader>
#include <QRegularExpression>
#include <QStringList>
#include <QThread>

#include <algorithm>
#include <array>
#include <utility>

namespace gitlane {
namespace {

struct PresentedDiff
{
    QString state;
    QVariantMap before;
    QVariantMap after;
    QVector<QVariantMap> rows;
    int columns = 0;
    bool truncated = false;
};

QString utf8(const std::string &text)
{
    return QString::fromUtf8(text.data(), static_cast<int>(text.size()));
}

QString escape(QString text)
{
    return text.toHtmlEscaped().replace(QLatin1Char(' '), QStringLiteral("&nbsp;"));
}

QVariantMap describeSide(const core::DiffSide &side)
{
    QString preview;
    if (!side.imageBytes.empty()) {
        auto bytes = QByteArray::fromRawData(side.imageBytes.data(), static_cast<int>(side.imageBytes.size()));
        QBuffer source(&bytes);
        source.open(QIODevice::ReadOnly);
        QImageReader reader(&source);
        const auto format = reader.format();
        if (format == "png" || format == "jpeg" || format == "gif" || format == "bmp") {
            const auto size = reader.size();
            if (size.isValid() && qint64(size.width()) * size.height() <= 16'000'000) {
                if (size.width() > 560 || size.height() > 420)
                    reader.setScaledSize(size.scaled(560, 420, Qt::KeepAspectRatio));
                const auto image = reader.read();
                if (!image.isNull()) {
                    QByteArray encoded;
                    QBuffer output(&encoded);
                    output.open(QIODevice::WriteOnly);
                    if (image.save(&output, "PNG"))
                        preview = QStringLiteral("data:image/png;base64,") + QString::fromLatin1(encoded.toBase64());
                }
            }
        }
    }
    return {
        {QStringLiteral("id"), QString::fromLatin1(side.id.c_str())},
        {QStringLiteral("size"), static_cast<qulonglong>(side.size)},
        {QStringLiteral("image"), preview},
    };
}

struct Tokens
{
    QStringList items;
    QVector<bool> changed;
};

Tokens tokenize(const QString &line)
{
    static const QRegularExpression token(QStringLiteral("\\w+|[^\\w\\s]|\\s+"),
                                          QRegularExpression::UseUnicodePropertiesOption);
    Tokens result;
    auto match = token.globalMatch(line);
    while (match.hasNext())
        result.items.append(match.next().captured());
    result.changed.fill(true, result.items.size());
    return result;
}

void markEqualWords(Tokens &before, Tokens &after)
{
    constexpr int limit = 80;
    const int a = before.items.size();
    const int b = after.items.size();
    if (a > limit || b > limit) {
        int start = 0;
        while (start < a && start < b && before.items[start] == after.items[start]) {
            before.changed[start] = false;
            after.changed[start] = false;
            ++start;
        }
        int i = a - 1;
        int j = b - 1;
        while (i >= start && j >= start && before.items[i] == after.items[j]) {
            before.changed[i--] = false;
            after.changed[j--] = false;
        }
        return;
    }
    std::array<std::array<unsigned char, limit + 1>, limit + 1> matches{};
    for (int i = a - 1; i >= 0; --i) {
        for (int j = b - 1; j >= 0; --j) {
            matches[i][j] = before.items[i] == after.items[j] ? 1 + matches[i + 1][j + 1]
                : qMax(matches[i + 1][j], matches[i][j + 1]);
        }
    }
    for (int i = 0, j = 0; i < a && j < b;) {
        if (before.items[i] == after.items[j]) {
            before.changed[i++] = false;
            after.changed[j++] = false;
        } else if (matches[i + 1][j] >= matches[i][j + 1]) {
            ++i;
        } else {
            ++j;
        }
    }
}

QString render(const Tokens &tokens, bool syntax, bool highlightChanges, bool added)
{
    static const QStringList keywords = QStringLiteral(
        "auto bool break case catch class const continue def else enum false fn for from function if import "
        "include int let namespace new null private public return self static struct switch template this throw "
        "true try type using var void while").split(QLatin1Char(' '));
    QString html;
    QChar quote;
    bool comment = false;
    bool escaped = false;
    for (int i = 0; i < tokens.items.size(); ++i) {
        const auto &token = tokens.items[i];
        const auto character = token[0];
        if (syntax && quote.isNull() && (character == '#' || (token == "/" && tokens.items.value(i + 1) == "/")))
            comment = true;

        QString color;
        if (syntax && comment)
            color = QStringLiteral("#668e80");
        else if (syntax && (!quote.isNull() || character == '\'' || character == '"'))
            color = QStringLiteral("#a47143");
        else if (syntax && (keywords.contains(token) || character.isDigit()))
            color = QStringLiteral("#8274d0");

        if (syntax && !comment && (character == '\'' || character == '"') && !escaped) {
            if (quote == character)
                quote = QChar();
            else if (quote.isNull())
                quote = character;
        }
        escaped = !escaped && token == "\\";

        QString text = escape(token);
        if (highlightChanges && tokens.changed[i]) {
            text = (added ? QStringLiteral("<span style='background-color:#306e52;color:#fff'>")
                          : QStringLiteral("<span style='background-color:#823e50;color:#fff'>"))
                + text + QStringLiteral("</span>");
        } else if (!color.isEmpty()) {
            text = QStringLiteral("<span style='color:%1'>").arg(color) + text + QStringLiteral("</span>");
        }
        html += text;
    }
    return html;
}

PresentedDiff present(core::FileDiff diff, const QString &path)
{
    PresentedDiff view;
    static const QStringList states{"unavailable", "text", "binary", "large"};
    view.state = states[int(diff.state)];
    view.before = describeSide(diff.before);
    view.after = describeSide(diff.after);
    view.truncated = diff.truncated;
    static const QStringList sources{"c", "cc", "cpp", "h", "hpp", "py", "js", "ts", "json", "qml",
                                     "rs", "go", "java", "sh", "cs", "css"};
    const bool syntax = sources.contains(QFileInfo(path).suffix().toLower());

    for (const auto &hunk : diff.hunks) {
        view.rows.append({{"header", utf8(hunk.header).trimmed()}});
        QVector<const core::DiffLine *> removed;
        QVector<const core::DiffLine *> added;
        auto append = [&](const core::DiffLine *oldLine, const core::DiffLine *newLine, bool context) {
            const auto oldText = oldLine ? utf8(oldLine->text).replace(QLatin1Char('\t'), QStringLiteral("    ")) : QString();
            const auto newText = newLine ? utf8(newLine->text).replace(QLatin1Char('\t'), QStringLiteral("    ")) : QString();
            view.columns = qMax(view.columns, qMax(oldText.size(), newText.size()));
            auto before = tokenize(oldText);
            if (context) {
                const auto text = render(before, syntax, false, false);
                view.rows.append({{"left", text}, {"right", text}, {"old", oldLine->oldNumber},
                                  {"next", newLine->newNumber}, {"context", true}});
                return;
            }

            auto after = tokenize(newText);
            const bool paired = oldLine && newLine;
            if (paired)
                markEqualWords(before, after);
            view.rows.append({{"left", render(before, syntax, paired, false)},
                              {"right", render(after, syntax, paired, true)},
                              {"old", oldLine ? oldLine->oldNumber : -1},
                              {"next", newLine ? newLine->newNumber : -1}, {"context", false}});
        };
        auto flush = [&] {
            for (int i = 0; i < qMax(removed.size(), added.size()); ++i)
                append(removed.value(i), added.value(i), false);
            removed.clear();
            added.clear();
        };
        for (const auto &line : hunk.lines) {
            if (line.origin == '-')
                removed.append(&line);
            else if (line.origin == '+')
                added.append(&line);
            else if (line.origin == ' ') {
                flush();
                append(&line, &line, true);
            } else {
                // Missing final newline markers belong after the surrounding change block.
                continue;
            }
        }
        flush();
        for (const auto &line : hunk.lines) {
            if (line.origin == '=' || line.origin == '<' || line.origin == '>') {
                view.rows.append({{"header", utf8(line.text).trimmed()}});
                break;
            }
        }
    }
    return view;
}

} // namespace

DiffModel::DiffModel(QObject *worker) : worker_(worker) {}

QString DiffModel::path() const
{
    return utf8(newPath_.empty() ? oldPath_ : newPath_);
}

QString DiffModel::previousPath() const
{
    return !oldPath_.empty() && !newPath_.empty() && oldPath_ != newPath_ ? utf8(oldPath_) : QString();
}

void DiffModel::open(const std::string &directory, const std::string &commit, const std::string &oldPath,
                     const std::string &newPath, const std::string &base)
{
    directory_ = directory;
    commit_ = commit;
    base_ = base;
    oldPath_ = oldPath;
    newPath_ = newPath;
    reload();
}

void DiffModel::clear()
{
    if (commit_.empty())
        return;
    ++*generation_;
    commit_.clear();
    base_.clear();
    oldPath_.clear();
    newPath_.clear();
    state_.clear();
    before_.clear();
    after_.clear();
    columns_ = 0;
    truncated_ = false;
    beginResetModel();
    rows_.clear();
    endResetModel();
    emit changed();
}

void DiffModel::setWhitespace(int value)
{
    if (value < 0 || value > 2 || value == whitespace_)
        return;
    whitespace_ = value;
    if (!commit_.empty())
        reload();
    else
        emit changed();
}

void DiffModel::reload()
{
    const auto generation = generation_;
    const auto request = ++*generation;
    state_ = QStringLiteral("loading");
    before_.clear();
    after_.clear();
    columns_ = 0;
    truncated_ = false;
    beginResetModel();
    rows_.clear();
    endResetModel();
    QMetaObject::invokeMethod(worker_, [this, generation, request, directory = directory_, commit = commit_,
                                       before = oldPath_, after = newPath_, base = base_, whitespace = whitespace_] {
        if (generation->load() != request || QThread::currentThread()->isInterruptionRequested())
            return;
        auto view = present(core::readFileDiff(directory, commit, before, after, core::Whitespace(whitespace), base),
                            utf8(after.empty() ? before : after));
        QMetaObject::invokeMethod(this, [this, generation, request, view = std::move(view)] {
            if (generation->load() != request)
                return;
            state_ = view.state;
            before_ = view.before;
            after_ = view.after;
            columns_ = view.columns;
            truncated_ = view.truncated;
            beginResetModel();
            rows_ = view.rows;
            endResetModel();
            emit changed();
        }, Qt::QueuedConnection);
    }, Qt::QueuedConnection);
    emit changed();
}

int DiffModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : rows_.size();
}

QVariant DiffModel::data(const QModelIndex &index, int role) const
{
    return role == Qt::UserRole + 1 && index.isValid() && index.row() < rows_.size()
        ? QVariant(rows_[index.row()]) : QVariant();
}

QHash<int, QByteArray> DiffModel::roleNames() const
{
    return {{Qt::UserRole + 1, "diffRow"}};
}

} // namespace gitlane
