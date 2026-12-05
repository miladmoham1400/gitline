#include "productivity_settings.h"

#include <QCoreApplication>
#include <QJsonArray>
#include <QKeySequence>
#include <QSet>
#include <QVector>

namespace gitlane {

const QVector<ProductivityCommand> &productivityCommands()
{
    static const QVector<ProductivityCommand> commands{
        {"palette", QT_TRANSLATE_NOOP("Productivity", "Open command palette"), "command search actions", "Ctrl+Shift+P"},
        {"open", QT_TRANSLATE_NOOP("Productivity", "Open repository"), "folder path tab", "Ctrl+O"},
        {"close", QT_TRANSLATE_NOOP("Productivity", "Close repository tab"), "remove workspace tab", "Ctrl+W"},
        {"next", QT_TRANSLATE_NOOP("Productivity", "Next repository tab"), "switch cycle worktree", "Ctrl+Tab"},
        {"preferences", QT_TRANSLATE_NOOP("Productivity", "Open preferences"), "theme profile settings hotkeys", "Ctrl+,"},
        {"history", QT_TRANSLATE_NOOP("Productivity", "Show commit history"), "graph branches log", "Ctrl+1"},
        {"changes", QT_TRANSLATE_NOOP("Productivity", "Show working changes"), "index staging status commit", "Ctrl+2"},
        {"search", QT_TRANSLATE_NOOP("Productivity", "Search commit history"), "find log author sha path", "Ctrl+F"},
        {"older", QT_TRANSLATE_NOOP("Productivity", "Show older commits"), "graph previous page", ""},
        {"newer", QT_TRANSLATE_NOOP("Productivity", "Show newer commits"), "graph next page", ""},
        {"refs", QT_TRANSLATE_NOOP("Productivity", "Toggle repository sidebar"), "branches tags refs side panel", "Ctrl+Shift+B"},
        {"branch", QT_TRANSLATE_NOOP("Productivity", "Create branch"), "new ref", ""},
        {"tag", QT_TRANSLATE_NOOP("Productivity", "Create tag"), "new ref release", ""},
        {"commit-actions", QT_TRANSLATE_NOOP("Productivity", "Show selected commit actions"), "cherry pick revert reset compare base", ""},
        {"stage", QT_TRANSLATE_NOOP("Productivity", "Stage or unstage files"), "add index review patch hunk lines", ""},
        {"commit", QT_TRANSLATE_NOOP("Productivity", "Prepare a commit"), "commit message amend working changes", ""},
        {"rebase", QT_TRANSLATE_NOOP("Productivity", "Open rebase planner"), "interactive reorder reword squash fixup", ""},
        {"mark-base", QT_TRANSLATE_NOOP("Productivity", "Set selected commit as comparison base"), "range diff from commit", ""},
        {"compare-range", QT_TRANSLATE_NOOP("Productivity", "Compare from selected base"), "range diff combine changes", ""},
        {"undo-history", QT_TRANSLATE_NOOP("Productivity", "Undo last history operation"), "restore merge revert reset rebase", ""},
        {"file-history", QT_TRANSLATE_NOOP("Productivity", "Show file history"), "log rename follow path", ""},
        {"blame", QT_TRANSLATE_NOOP("Productivity", "Show file blame"), "line author attribution annotate", ""},
        {"flow", QT_TRANSLATE_NOOP("Productivity", "Open Git Flow"), "feature release hotfix develop finish", ""},
        {"conflicts", QT_TRANSLATE_NOOP("Productivity", "Open conflict editor"), "merge rebase resolve continue abort", ""},
        {"recovery", QT_TRANSLATE_NOOP("Productivity", "Open recovery journal"), "undo restore interrupted", ""},
        {"remote", QT_TRANSLATE_NOOP("Productivity", "Open remote operations"), "clone fetch pull push synchronization", ""},
        {"clone", QT_TRANSLATE_NOOP("Productivity", "Clone repository"), "remote url create checkout", ""},
        {"continue", QT_TRANSLATE_NOOP("Productivity", "Review or continue a Git operation"), "abort merge cherry pick rebase resolve", ""},
        {"stash", QT_TRANSLATE_NOOP("Productivity", "Open stash tools"), "push apply pop drop", ""},
        {"worktrees", QT_TRANSLATE_NOOP("Productivity", "Open worktree tools"), "add lock unlock linked checkout", ""},
        {"submodules", QT_TRANSLATE_NOOP("Productivity", "Open submodule tools"), "initialize update nested repository", ""},
        {"sparse", QT_TRANSLATE_NOOP("Productivity", "Open sparse checkout"), "cone directories index", ""},
        {"lfs", QT_TRANSLATE_NOOP("Productivity", "Open Git LFS tools"), "large files track untrack fetch", ""},
    };
    return commands;
}

bool validTheme(const QString &theme)
{
    return theme == "dark" || theme == "light" || theme == "high-contrast";
}

bool validProfileName(const QString &name)
{
    if (name.isEmpty() || name.size() > 40 || name.trimmed() != name)
        return false;
    for (const auto character : name)
        if (!character.isLetterOrNumber() && character != ' ' && character != '-' && character != '_')
            return false;
    return true;
}

QString normalizeShortcut(const QString &shortcut)
{
    const auto sequence = QKeySequence::fromString(shortcut.trimmed(), QKeySequence::PortableText);
    if (sequence.count() != 1 || sequence.isEmpty())
        return {};
    const int key = sequence[0] & ~int(Qt::KeyboardModifierMask);
    const int modifiers = sequence[0] & int(Qt::KeyboardModifierMask);
    if (key == Qt::Key_unknown || key == 0 || key == Qt::Key_Escape || key == Qt::Key_Return || key == Qt::Key_Enter
        || (!(modifiers & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier))
            && (key < Qt::Key_F1 || key > Qt::Key_F35)))
        return {};
    return sequence.toString(QKeySequence::PortableText);
}

QJsonObject effectiveProductivity(const QJsonObject &global, const QJsonObject &repository)
{
    const auto profiles = global.value("profiles").toObject();
    const auto known = [&](const QString &profile) { return profile == "Default" || profiles.value(profile).isObject(); };
    auto active = global.value("activeProfile").toString("Default");
    if (!known(active))
        active = "Default";
    const auto override = repository.value("profile").toString();
    const auto profile = known(override) ? override : active;
    const auto base = profiles.value(profile).toObject();
    const auto preferredTheme = repository.value("theme").toString(base.value("theme").toString("dark"));
    const auto primary = repository.value("primaryBranch").toString(base.value("primaryBranch").toString("main"));
    const auto develop = repository.value("developmentBranch").toString(base.value("developmentBranch").toString("develop"));

    QJsonObject shortcuts;
    QJsonArray conflicts;
    QSet<QString> claimed;
    const auto perRepo = repository.value("shortcuts").toObject();
    const auto bindings = base.value("shortcuts").toObject();
    for (const bool overridden : {true, false})
        for (const auto &command : productivityCommands()) {
            const QString id = QString::fromLatin1(command.id);
            if (perRepo.contains(id) != overridden)
                continue;
            const auto shortcut = normalizeShortcut(overridden ? perRepo.value(id).toString()
                : bindings.value(id).toString(QString::fromLatin1(command.shortcut)));
            if (!shortcut.isEmpty() && claimed.contains(shortcut)) {
                shortcuts.insert(id, QStringLiteral(""));
                conflicts.append(shortcut);
            } else {
                shortcuts.insert(id, shortcut);
                if (!shortcut.isEmpty())
                    claimed.insert(shortcut);
            }
        }
    auto names = profiles.keys();
    names.removeAll("Default");
    names.prepend("Default");
    return {{"profile", profile}, {"profiles", QJsonArray::fromStringList(names)}, {"repositoryProfile", override},
        {"theme", validTheme(preferredTheme) ? preferredTheme : QStringLiteral("dark")},
        {"primaryBranch", primary}, {"developmentBranch", develop},
        {"shortcuts", shortcuts}, {"shortcutConflicts", conflicts}};
}

QString shortcutOwner(const QJsonObject &effective, const QString &shortcut, const QString &except)
{
    if (shortcut.isEmpty())
        return {};
    const auto bindings = effective.value("shortcuts").toObject();
    for (auto it = bindings.constBegin(); it != bindings.constEnd(); ++it)
        if (it.key() != except && it.value().toString() == shortcut)
            return it.key();
    return {};
}

int commandMatch(const QString &haystack, const QString &query)
{
    const auto text = haystack.toCaseFolded();
    auto needle = query.simplified().toCaseFolded();
    needle.remove(' ');
    if (needle.isEmpty())
        return 0;
    int position = -1;
    int score = 0;
    for (const auto character : needle) {
        const auto next = text.indexOf(character, position + 1);
        if (next < 0)
            return -1;
        score += next == position + 1 ? 12 : 4;
        if (next == 0 || !text.at(next - 1).isLetterOrNumber())
            score += 14;
        score -= qMin(3, next - position - 1);
        position = next;
    }
    return qMax(0, score);
}

} // namespace gitlane
