// SPDX-License-Identifier: MIT
#include "taskstore.h"

#include <QFile>
#include <QFileInfo>
#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QSaveFile>
#include <QSet>
#include <QUuid>
#include <algorithm>

namespace Remindr {

int ageInDays(const QDateTime &createdAt, const QDateTime &now)
{
    const qint64 secs = createdAt.secsTo(now);
    return secs <= 0 ? 0 : int(secs / 86400);
}

bool isStale(const QDateTime &createdAt, const QDateTime &now)
{
    return ageInDays(createdAt, now) >= StaleAfterDays;
}

QString ageLabel(const QDateTime &createdAt, const QDateTime &now, AgeDisplay mode)
{
    const QString days = QStringLiteral("%1d").arg(ageInDays(createdAt, now));
    const QLocale locale;
    const QDateTime local = createdAt.toLocalTime();
    // Short, locale-aware: "Dec 10, 14:32" (year added when not the current year).
    QString fmt = (local.date().year() == now.toLocalTime().date().year()) ? QStringLiteral("MMM d, ") : QStringLiteral("MMM d yyyy, ");
    fmt += locale.timeFormat(QLocale::ShortFormat);
    const QString when = locale.toString(local, fmt);
    switch (mode) {
    case AgeDisplay::Days:
        return days;
    case AgeDisplay::DateTime:
        return when;
    case AgeDisplay::Both:
        return days + QStringLiteral(" · ") + when;
    }
    return days;
}

QString statusToString(TaskStatus s)
{
    switch (s) {
    case TaskStatus::Open:
        return QStringLiteral("open");
    case TaskStatus::Completed:
        return QStringLiteral("completed");
    case TaskStatus::Removed:
        return QStringLiteral("removed");
    }
    return QStringLiteral("open");
}

TaskStatus statusFromString(const QString &s)
{
    if (s == QLatin1String("completed"))
        return TaskStatus::Completed;
    if (s == QLatin1String("removed"))
        return TaskStatus::Removed;
    return TaskStatus::Open;
}

TaskStore::TaskStore(QObject *parent)
    : QObject(parent)
{
}

int TaskStore::indexOf(const QString &id) const
{
    for (int i = 0; i < m_tasks.size(); ++i)
        if (m_tasks[i].id == id)
            return i;
    return -1;
}

std::optional<Task> TaskStore::find(const QString &id) const
{
    const int i = indexOf(id);
    if (i < 0)
        return std::nullopt;
    return m_tasks[i];
}

void TaskStore::pushUndo(UndoKind kind, const Task &before)
{
    UndoEntry e;
    e.kind = kind;
    e.before = before;
    pushUndo(e);
}

void TaskStore::pushUndo(const UndoEntry &entry)
{
    m_undo.append(entry);
    while (m_undo.size() > MaxUndo)
        m_undo.removeFirst();
}

QString TaskStore::add(const QString &text, const QDateTime &now, const QString &folderId)
{
    const QString t = text.simplified();
    if (t.isEmpty())
        return {};
    Task task;
    task.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    task.text = t;
    task.createdAt = now.toUTC();
    if (folderIndex(folderId) >= 0)
        task.folderId = folderId;
    m_tasks.append(task);
    Q_EMIT changed();
    return task.id;
}

bool TaskStore::complete(const QString &id, const QDateTime &now)
{
    const int i = indexOf(id);
    if (i < 0 || !m_tasks[i].isOpen())
        return false;
    pushUndo(UndoKind::Complete, m_tasks[i]);
    m_tasks[i].status = TaskStatus::Completed;
    m_tasks[i].completedAt = now.toUTC();
    Q_EMIT changed();
    return true;
}

bool TaskStore::remove(const QString &id, const QDateTime &now)
{
    const int i = indexOf(id);
    if (i < 0 || !m_tasks[i].isOpen())
        return false;
    pushUndo(UndoKind::Remove, m_tasks[i]);
    m_tasks[i].status = TaskStatus::Removed;
    m_tasks[i].removedAt = now.toUTC();
    Q_EMIT changed();
    return true;
}

bool TaskStore::edit(const QString &id, const QString &text)
{
    const int i = indexOf(id);
    const QString t = text.simplified();
    if (i < 0 || t.isEmpty() || m_tasks[i].text == t)
        return false;
    m_tasks[i].text = t;
    Q_EMIT changed();
    return true;
}

bool TaskStore::setPinned(const QString &id, bool pinned)
{
    const int i = indexOf(id);
    if (i < 0 || m_tasks[i].pinned == pinned)
        return false;
    m_tasks[i].pinned = pinned;
    Q_EMIT changed();
    return true;
}

const QStringList &taskColorKeys()
{
    static const QStringList keys = {
        QStringLiteral("red"),  QStringLiteral("orange"), QStringLiteral("yellow"), QStringLiteral("green"),
        QStringLiteral("teal"), QStringLiteral("blue"),   QStringLiteral("purple"), QStringLiteral("pink"),
    };
    return keys;
}

bool TaskStore::setColor(const QString &id, const QString &color)
{
    const int i = indexOf(id);
    if (i < 0 || m_tasks[i].color == color || (!color.isEmpty() && !taskColorKeys().contains(color)))
        return false;
    m_tasks[i].color = color;
    Q_EMIT changed();
    return true;
}

bool TaskStore::togglePinned(const QString &id)
{
    const int i = indexOf(id);
    return i >= 0 && setPinned(id, !m_tasks[i].pinned);
}

bool TaskStore::undo()
{
    while (!m_undo.isEmpty()) {
        const UndoEntry e = m_undo.takeLast();
        if (e.kind == UndoKind::DeleteFolder) {
            if (folderIndex(e.folder.id) >= 0)
                continue;
            m_folders.insert(qBound(0, e.folderIndex, int(m_folders.size())), e.folder);
            // Put back the tasks that haven't been moved into another folder since.
            for (const QString &tid : e.taskIds) {
                const int ti = indexOf(tid);
                if (ti >= 0 && m_tasks[ti].folderId.isEmpty())
                    m_tasks[ti].folderId = e.folder.id;
            }
            Q_EMIT changed();
            return true;
        }
        const int i = indexOf(e.before.id);
        if (i < 0)
            continue;
        // Restore the pre-action state but keep any edits/pins made since.
        Task restored = m_tasks[i];
        restored.status = TaskStatus::Open;
        restored.completedAt = {};
        restored.removedAt = {};
        m_tasks[i] = restored;
        Q_EMIT changed();
        return true;
    }
    return false;
}

QList<Task> TaskStore::openTasks(SortOrder order, const QString &folderId) const
{
    QList<Task> out;
    for (const Task &t : openTasks(order))
        if (t.folderId == folderId)
            out.append(t);
    return out;
}

int TaskStore::folderIndex(const QString &id) const
{
    if (id.isEmpty())
        return -1;
    for (int i = 0; i < m_folders.size(); ++i)
        if (m_folders[i].id == id)
            return i;
    return -1;
}

std::optional<Folder> TaskStore::findFolder(const QString &id) const
{
    const int i = folderIndex(id);
    return i < 0 ? std::nullopt : std::optional<Folder>(m_folders[i]);
}

QString TaskStore::addFolder(const QString &name)
{
    const QString n = name.simplified();
    if (n.isEmpty())
        return {};
    Folder f;
    f.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    f.name = n;
    m_folders.append(f);
    Q_EMIT changed();
    return f.id;
}

bool TaskStore::renameFolder(const QString &id, const QString &name)
{
    const int i = folderIndex(id);
    const QString n = name.simplified();
    if (i < 0 || n.isEmpty() || m_folders[i].name == n)
        return false;
    m_folders[i].name = n;
    Q_EMIT changed();
    return true;
}

bool TaskStore::deleteFolder(const QString &id)
{
    const int i = folderIndex(id);
    if (i < 0)
        return false;
    UndoEntry e;
    e.kind = UndoKind::DeleteFolder;
    e.folder = m_folders[i];
    e.folderIndex = i;
    for (Task &t : m_tasks) {
        if (t.folderId == id) {
            e.taskIds.append(t.id);
            t.folderId.clear();
        }
    }
    m_folders.removeAt(i);
    pushUndo(e);
    Q_EMIT changed();
    return true;
}

bool TaskStore::setFolderCollapsed(const QString &id, bool collapsed)
{
    const int i = folderIndex(id);
    if (i < 0 || m_folders[i].collapsed == collapsed)
        return false;
    m_folders[i].collapsed = collapsed;
    Q_EMIT changed();
    return true;
}

bool TaskStore::setFolderColor(const QString &id, const QString &color)
{
    const int i = folderIndex(id);
    if (i < 0 || m_folders[i].color == color || (!color.isEmpty() && !taskColorKeys().contains(color)))
        return false;
    m_folders[i].color = color;
    Q_EMIT changed();
    return true;
}

bool TaskStore::moveFolder(const QString &id, int delta)
{
    const int i = folderIndex(id);
    const int to = i + delta;
    if (i < 0 || delta == 0 || to < 0 || to >= m_folders.size())
        return false;
    m_folders.move(i, to);
    Q_EMIT changed();
    return true;
}

bool TaskStore::setTaskFolder(const QString &taskId, const QString &folderId)
{
    const int i = indexOf(taskId);
    if (i < 0 || m_tasks[i].folderId == folderId || (!folderId.isEmpty() && folderIndex(folderId) < 0))
        return false;
    m_tasks[i].folderId = folderId;
    Q_EMIT changed();
    return true;
}

QList<Task> TaskStore::openTasks(SortOrder order) const
{
    QList<Task> open;
    for (const Task &t : m_tasks)
        if (t.isOpen())
            open.append(t);
    std::stable_sort(open.begin(), open.end(), [order](const Task &a, const Task &b) {
        if (a.pinned != b.pinned)
            return a.pinned; // pinned always above unpinned
        return order == SortOrder::OldestFirst ? a.createdAt < b.createdAt : a.createdAt > b.createdAt;
    });
    return open;
}

QList<HistoryDay> TaskStore::history() const
{
    QList<Task> closed;
    for (const Task &t : m_tasks)
        if (!t.isOpen() && t.closedAt().isValid())
            closed.append(t);
    std::stable_sort(closed.begin(), closed.end(), [](const Task &a, const Task &b) {
        return a.closedAt() > b.closedAt();
    });
    QList<HistoryDay> days;
    for (const Task &t : closed) {
        const QDate d = t.closedAt().toLocalTime().date();
        if (days.isEmpty() || days.last().date != d)
            days.append({d, {}});
        days.last().tasks.append(t);
    }
    return days;
}

static QJsonValue dateToJson(const QDateTime &dt)
{
    return dt.isValid() ? QJsonValue(dt.toUTC().toString(Qt::ISODateWithMs)) : QJsonValue(QJsonValue::Null);
}

static QDateTime dateFromJson(const QJsonValue &v)
{
    if (!v.isString())
        return {};
    QDateTime dt = QDateTime::fromString(v.toString(), Qt::ISODateWithMs);
    if (!dt.isValid())
        dt = QDateTime::fromString(v.toString(), Qt::ISODate);
    return dt.isValid() ? dt.toUTC() : QDateTime();
}

QByteArray TaskStore::toJson() const
{
    QJsonArray arr;
    for (const Task &t : m_tasks) {
        QJsonObject o;
        o[QStringLiteral("id")] = t.id;
        o[QStringLiteral("text")] = t.text;
        o[QStringLiteral("createdAt")] = dateToJson(t.createdAt);
        o[QStringLiteral("completedAt")] = dateToJson(t.completedAt);
        o[QStringLiteral("removedAt")] = dateToJson(t.removedAt);
        o[QStringLiteral("pinned")] = t.pinned;
        o[QStringLiteral("color")] = t.color.isEmpty() ? QJsonValue(QJsonValue::Null) : QJsonValue(t.color);
        o[QStringLiteral("folderId")] = t.folderId.isEmpty() ? QJsonValue(QJsonValue::Null) : QJsonValue(t.folderId);
        o[QStringLiteral("status")] = statusToString(t.status);
        arr.append(o);
    }
    QJsonArray folders;
    for (const Folder &f : m_folders) {
        QJsonObject o;
        o[QStringLiteral("id")] = f.id;
        o[QStringLiteral("name")] = f.name;
        o[QStringLiteral("collapsed")] = f.collapsed;
        o[QStringLiteral("color")] = f.color.isEmpty() ? QJsonValue(QJsonValue::Null) : QJsonValue(f.color);
        folders.append(o);
    }
    QJsonObject root;
    root[QStringLiteral("version")] = 2;
    root[QStringLiteral("folders")] = folders;
    root[QStringLiteral("tasks")] = arr;
    return QJsonDocument(root).toJson(QJsonDocument::Indented);
}

bool TaskStore::fromJson(const QByteArray &json, QString *error)
{
    QJsonParseError pe;
    const QJsonDocument doc = QJsonDocument::fromJson(json, &pe);
    if (pe.error != QJsonParseError::NoError) {
        if (error)
            *error = pe.errorString();
        return false;
    }
    // Accept {"version":2,"folders":[...],"tasks":[...]}, version 1 (no folders) or a bare array of tasks.
    const QJsonArray arr = doc.isArray() ? doc.array() : doc.object().value(QStringLiteral("tasks")).toArray();
    QList<Folder> folders;
    QSet<QString> folderIds;
    for (const QJsonValue &v : doc.object().value(QStringLiteral("folders")).toArray()) {
        const QJsonObject o = v.toObject();
        Folder f;
        f.id = o.value(QStringLiteral("id")).toString();
        f.name = o.value(QStringLiteral("name")).toString().simplified();
        f.collapsed = o.value(QStringLiteral("collapsed")).toBool();
        f.color = o.value(QStringLiteral("color")).toString();
        if (!taskColorKeys().contains(f.color))
            f.color.clear();
        if (f.id.isEmpty() || f.name.isEmpty() || folderIds.contains(f.id))
            continue;
        folderIds.insert(f.id);
        folders.append(f);
    }
    QList<Task> tasks;
    for (const QJsonValue &v : arr) {
        const QJsonObject o = v.toObject();
        Task t;
        t.id = o.value(QStringLiteral("id")).toString();
        t.text = o.value(QStringLiteral("text")).toString();
        if (t.id.isEmpty() || t.text.isEmpty())
            continue;
        t.createdAt = dateFromJson(o.value(QStringLiteral("createdAt")));
        if (!t.createdAt.isValid())
            t.createdAt = QDateTime::currentDateTimeUtc();
        t.completedAt = dateFromJson(o.value(QStringLiteral("completedAt")));
        t.removedAt = dateFromJson(o.value(QStringLiteral("removedAt")));
        t.pinned = o.value(QStringLiteral("pinned")).toBool();
        t.color = o.value(QStringLiteral("color")).toString();
        if (!taskColorKeys().contains(t.color))
            t.color.clear(); // missing (older files) or unknown: no color
        t.folderId = o.value(QStringLiteral("folderId")).toString();
        if (!folderIds.contains(t.folderId))
            t.folderId.clear();
        if (o.contains(QStringLiteral("status")))
            t.status = statusFromString(o.value(QStringLiteral("status")).toString());
        else
            t.status = t.removedAt.isValid() ? TaskStatus::Removed : t.completedAt.isValid() ? TaskStatus::Completed : TaskStatus::Open;
        tasks.append(t);
    }
    m_tasks = tasks;
    m_folders = folders;
    m_undo.clear();
    Q_EMIT changed();
    return true;
}

bool TaskStore::load(const QString &path, QString *error)
{
    QFile f(path);
    if (!f.exists()) {
        m_tasks.clear();
        m_undo.clear();
        return true;
    }
    if (!f.open(QIODevice::ReadOnly)) {
        if (error)
            *error = f.errorString();
        return false;
    }
    if (fromJson(f.readAll(), error))
        return true;
    // Corrupt main file: fall back to the backup.
    QFile bak(path + QStringLiteral(".bak"));
    if (bak.open(QIODevice::ReadOnly))
        return fromJson(bak.readAll(), error);
    return false;
}

bool TaskStore::save(const QString &path, QString *error) const
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    const QByteArray data = toJson();
    // Keep the previous version as tasks.json.bak.
    if (QFile::exists(path)) {
        const QString bakPath = path + QStringLiteral(".bak");
        QFile old(path);
        if (old.open(QIODevice::ReadOnly)) {
            QSaveFile bak(bakPath);
            if (bak.open(QIODevice::WriteOnly)) {
                bak.write(old.readAll());
                bak.commit();
            }
        }
    }
    QSaveFile f(path); // temp file + rename
    if (!f.open(QIODevice::WriteOnly) || f.write(data) != data.size() || !f.commit()) {
        if (error)
            *error = f.errorString();
        return false;
    }
    return true;
}

} // namespace Remindr
