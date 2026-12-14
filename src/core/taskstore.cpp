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
    m_undo.append({kind, before});
    while (m_undo.size() > MaxUndo)
        m_undo.removeFirst();
}

QString TaskStore::add(const QString &text, const QDateTime &now)
{
    const QString t = text.simplified();
    if (t.isEmpty())
        return {};
    Task task;
    task.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    task.text = t;
    task.createdAt = now.toUTC();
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
        o[QStringLiteral("status")] = statusToString(t.status);
        arr.append(o);
    }
    QJsonObject root;
    root[QStringLiteral("version")] = 1;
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
    // Accept either {"version":1,"tasks":[...]} or a bare array.
    const QJsonArray arr = doc.isArray() ? doc.array() : doc.object().value(QStringLiteral("tasks")).toArray();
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
        if (o.contains(QStringLiteral("status")))
            t.status = statusFromString(o.value(QStringLiteral("status")).toString());
        else
            t.status = t.removedAt.isValid() ? TaskStatus::Removed : t.completedAt.isValid() ? TaskStatus::Completed : TaskStatus::Open;
        tasks.append(t);
    }
    m_tasks = tasks;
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
