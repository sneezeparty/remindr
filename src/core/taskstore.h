// SPDX-License-Identifier: MIT
// Task model, persistence and undo. No GUI dependencies so it can be unit-tested.
#pragma once

#include <QDateTime>
#include <QList>
#include <QObject>
#include <QString>
#include <QStringList>

namespace Remindr {

enum class TaskStatus { Open, Completed, Removed };

struct Task {
    QString id;
    QString text;
    QDateTime createdAt;   // UTC
    QDateTime completedAt; // UTC, invalid unless status == Completed
    QDateTime removedAt;   // UTC, invalid unless status == Removed
    bool pinned = false;
    QString color;         // one of taskColorKeys(), or empty for none
    TaskStatus status = TaskStatus::Open;

    bool isOpen() const { return status == TaskStatus::Open; }
    QDateTime closedAt() const { return status == TaskStatus::Completed ? completedAt : removedAt; }
    bool operator==(const Task &o) const = default;
};

enum class SortOrder { OldestFirst, NewestFirst };
enum class AgeDisplay { Days, DateTime, Both };

struct HistoryDay {
    QDate date;          // local date the tasks were completed/removed
    QList<Task> tasks;   // newest first within the day
};

// Pure helpers (take "now" so they are deterministic in tests).
QString ageLabel(const QDateTime &createdAt, const QDateTime &now, AgeDisplay mode);
int ageInDays(const QDateTime &createdAt, const QDateTime &now);
bool isStale(const QDateTime &createdAt, const QDateTime &now);
constexpr int StaleAfterDays = 3;

// The 8 colors a task can be tagged with, in swatch order. Stored by name so the UI can pick shades per theme.
const QStringList &taskColorKeys();

QString statusToString(TaskStatus s);
TaskStatus statusFromString(const QString &s);

class TaskStore : public QObject
{
    Q_OBJECT
public:
    enum class UndoKind { Complete, Remove };
    struct UndoEntry {
        UndoKind kind;
        Task before;
    };

    explicit TaskStore(QObject *parent = nullptr);

    // Mutations. Each emits changed() on success.
    QString add(const QString &text, const QDateTime &now = QDateTime::currentDateTimeUtc());
    bool complete(const QString &id, const QDateTime &now = QDateTime::currentDateTimeUtc());
    bool remove(const QString &id, const QDateTime &now = QDateTime::currentDateTimeUtc());
    bool edit(const QString &id, const QString &text);
    bool setPinned(const QString &id, bool pinned);
    bool togglePinned(const QString &id);
    bool setColor(const QString &id, const QString &color); // empty clears; unknown names are rejected
    bool canUndo() const { return !m_undo.isEmpty(); }
    const UndoEntry *lastUndo() const { return m_undo.isEmpty() ? nullptr : &m_undo.last(); }
    bool undo(); // reverts the most recent complete/remove

    // Queries
    const QList<Task> &all() const { return m_tasks; }
    std::optional<Task> find(const QString &id) const;
    QList<Task> openTasks(SortOrder order) const;     // pinned first, then by createdAt
    QList<HistoryDay> history() const;                // grouped by local close date, newest day first

    // Persistence (tasks.json). save() is atomic and keeps tasks.json.bak.
    bool load(const QString &path, QString *error = nullptr);
    bool save(const QString &path, QString *error = nullptr) const;
    QByteArray toJson() const;
    bool fromJson(const QByteArray &json, QString *error = nullptr);

    static constexpr int MaxUndo = 50;

Q_SIGNALS:
    void changed();

private:
    int indexOf(const QString &id) const;
    void pushUndo(UndoKind kind, const Task &before);

    QList<Task> m_tasks;
    QList<UndoEntry> m_undo;
};

} // namespace Remindr
