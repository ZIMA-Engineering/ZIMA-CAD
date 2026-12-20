#pragma once

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QSet>
#include <functional>

namespace zima::app::folder_history {

inline constexpr auto timestamp = "yyyy-MM-dd_HH-mm-ss-zzz";
inline constexpr auto bucket = "0000-index/backup";
inline constexpr auto contents = QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot;

inline bool linked(const QFileInfo& item) { return item.isSymLink() || item.isJunction(); }

// Accept paths produced by the file tree only. Check every existing component
// even when the final file or a parent folder is missing.
inline bool safe_path(const QString& root, const QString& relative, bool allowMissing) {
    const QFileInfo base(root);
    if (!base.isDir() || linked(base) || base.canonicalFilePath() != root) return false;
    if (relative.isEmpty()) return true;
    if (relative.contains('\\') || relative.contains(':') ||
        ("/" + relative + "/").contains("/0000-index/backup/", Qt::CaseInsensitive)) return false;
    QString current = root;
    const auto parts = relative.split('/');
    for (qsizetype i = 0; i < parts.size(); ++i) {
        const auto& part = parts[i];
        if (part.isEmpty() || part == "." || part == "..") return false;
        current = QDir(current).filePath(part);
        const QFileInfo item(current);
        if (linked(item) || (!item.exists() && !allowMissing) ||
            (item.exists() && i + 1 < parts.size() && !item.isDir())) return false;
    }
    return true;
}

inline bool valid_stamp(const QString& name) {
    return !name.isEmpty() && QDateTime::fromString(name, timestamp).toString(timestamp) == name;
}

inline QString backup_root(const QString& project) {
    if (!safe_path(project, "0000-index", false)) return {};
    const QFileInfo dir(QDir(project).filePath(bucket));
    return dir.isDir() && !linked(dir) ? dir.absoluteFilePath() : QString{};
}

inline QStringList snapshots(const QString& project) {
    const auto root = backup_root(project);
    if (root.isEmpty()) return {};
    QStringList names;
    for (const auto& item : QDir(root).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name | QDir::Reversed))
        if (valid_stamp(item.fileName()) && !linked(item)) names.append(item.fileName());
    return names;
}

inline QString snapshot(const QString& project, const QString& name) {
    const auto root = backup_root(project);
    if (root.isEmpty() || !valid_stamp(name) || !safe_path(root, name, false)) return {};
    const QFileInfo folder(QDir(root).filePath(name));
    return folder.isDir() ? folder.absoluteFilePath() : QString{};
}

struct Change {
    QString relative;
    bool folder{}, existed{};
    QByteArray incoming, current;
    qint64 size{};
    QDateTime modified;
    bool operator==(const Change&) const = default;
};
struct Plan {
    QString version, selection, error;
    QList<Change> changes;
    int unchanged{};
    bool operator==(const Plan&) const = default;
};

inline QByteArray file_digest(const QString& path) {
    QFile f(path);
    QCryptographicHash hash(QCryptographicHash::Sha256);
    if (!f.open(QIODevice::ReadOnly) || !hash.addData(&f) || f.error() != QFileDevice::NoError)
        return {};
    return hash.result();
}

using Writable = std::function<bool(const QString&)>;

inline Plan compare(const QString& project, const QString& version, const QString& selection, const Writable& writable) {
    Plan plan{version, selection};
    const auto source = snapshot(project, version);
    QSet<QString> checked;
    const auto visit = [&](auto&& recurse, const QString& relative) -> bool {
        const auto path = QDir(project).filePath(relative);
        const auto fail = [&] {
            plan.error = QObject::tr("Cannot restore this item: %1").arg(QDir::toNativeSeparators(path));
            return false;
        };
        if (source.isEmpty() || !safe_path(source, relative, false) || !safe_path(project, relative, true))
            return fail();
        const QFileInfo from(QDir(source).filePath(relative)), to(path);
        if (!from.isReadable() || (!from.isDir() && !from.isFile()) ||
            (to.exists() && (from.isDir() != to.isDir() || from.isFile() != to.isFile()))) return fail();
        QString parent = to.isDir() ? path : to.absolutePath();
        while (!QFileInfo::exists(parent)) {
            const auto upper = QFileInfo(parent).absolutePath();
            if (upper == parent) return fail();
            parent = upper;
        }
        if (!checked.contains(parent)) {
            if (!writable(parent)) {
                plan.error = QObject::tr("The destination is read-only or protected.");
                return false;
            }
            checked.insert(parent);
        }

        Change change{relative, from.isDir(), to.exists()};
        if (from.isDir()) {
            if (!to.exists()) plan.changes.append(change);
            const auto children = QDir(from.absoluteFilePath()).entryInfoList(contents, QDir::DirsFirst | QDir::Name);
            for (const auto& child : children) {
                if (from.fileName().compare("0000-index",Qt::CaseInsensitive)==0 &&
                    child.fileName().compare("backup",Qt::CaseInsensitive)==0) continue;
                if (!recurse(recurse, relative.isEmpty() ? child.fileName() : relative + "/" + child.fileName()))
                    return false;
            }
            return true;
        }

        change.incoming = file_digest(from.absoluteFilePath());
        if (change.incoming.isEmpty()) return fail();
        if (to.exists()) {
            change.current = file_digest(path);
            if (change.current.isEmpty()) return fail();
            if (change.incoming == change.current) { ++plan.unchanged; return true; }
            if (!to.isWritable()) return fail();
            change.size = to.size();
            change.modified = to.lastModified();
        }
        plan.changes.append(change);
        return true;
    };
    if (!visit(visit, selection)) plan.changes.clear();
    return plan;
}

} // namespace zima::app::folder_history
