// SPDX-License-Identifier: MIT
#include "exporter.h"
#include "taskstore.h"

#include <KZip>

#include <QBuffer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QTimeZone>
#include <QXmlStreamReader>

using namespace Remindr;

class TestCore : public QObject
{
    Q_OBJECT

    static QDateTime t0() { return QDateTime(QDate(2026, 12, 1), QTime(9, 0), QTimeZone::UTC); }

private Q_SLOTS:
    void initTestCase()
    {
        qputenv("TZ", "UTC"); // deterministic local dates in history grouping
    }

    void addIgnoresBlank()
    {
        TaskStore s;
        QVERIFY(s.add(QStringLiteral("   ")).isEmpty());
        QVERIFY(!s.add(QStringLiteral("  buy  milk ")).isEmpty());
        QCOMPARE(s.all().size(), 1);
        QCOMPARE(s.all().first().text, QStringLiteral("buy milk"));
    }

    void sortingWithPins()
    {
        TaskStore s;
        const QString a = s.add(QStringLiteral("A"), t0());
        const QString b = s.add(QStringLiteral("B"), t0().addSecs(60));
        const QString c = s.add(QStringLiteral("C"), t0().addSecs(120));
        const QString d = s.add(QStringLiteral("D"), t0().addSecs(180));

        auto texts = [&](SortOrder o) {
            QStringList out;
            for (const Task &t : s.openTasks(o))
                out << t.text;
            return out.join(QString());
        };
        QCOMPARE(texts(SortOrder::OldestFirst), QStringLiteral("ABCD"));
        QCOMPARE(texts(SortOrder::NewestFirst), QStringLiteral("DCBA"));

        s.setPinned(c, true);
        s.setPinned(a, true);
        // Pinned always above unpinned; each group follows the sort order.
        QCOMPARE(texts(SortOrder::OldestFirst), QStringLiteral("ACBD"));
        QCOMPARE(texts(SortOrder::NewestFirst), QStringLiteral("CADB"));

        s.complete(b);
        s.remove(d);
        QCOMPARE(texts(SortOrder::OldestFirst), QStringLiteral("AC"));
        s.togglePinned(a);
        QCOMPARE(texts(SortOrder::OldestFirst), QStringLiteral("CA"));
    }

    void ageLabels_data()
    {
        QTest::addColumn<qint64>("secs");
        QTest::addColumn<QString>("days");
        QTest::addColumn<bool>("stale");
        QTest::newRow("just now") << qint64(5) << QStringLiteral("0d") << false;
        QTest::newRow("23h59") << qint64(86399) << QStringLiteral("0d") << false;
        QTest::newRow("1 day") << qint64(86400) << QStringLiteral("1d") << false;
        QTest::newRow("2d23h59") << qint64(3 * 86400 - 1) << QStringLiteral("2d") << false;
        QTest::newRow("exactly 3 days") << qint64(3 * 86400) << QStringLiteral("3d") << true;
        QTest::newRow("10 days") << qint64(10 * 86400 + 5) << QStringLiteral("10d") << true;
        QTest::newRow("clock skew") << qint64(-500) << QStringLiteral("0d") << false;
    }

    void ageLabels()
    {
        QFETCH(qint64, secs);
        QFETCH(QString, days);
        QFETCH(bool, stale);
        const QDateTime now = t0().addSecs(secs);
        QCOMPARE(ageLabel(t0(), now, AgeDisplay::Days), days);
        QCOMPARE(isStale(t0(), now), stale);
        const QString dt = ageLabel(t0(), now, AgeDisplay::DateTime);
        QVERIFY2(dt.contains(QStringLiteral("Dec")) && dt.contains(QStringLiteral("1")), qPrintable(dt));
        QVERIFY(!dt.contains(QStringLiteral("2026"))); // same year: no year shown
        QCOMPARE(ageLabel(t0(), now, AgeDisplay::Both), days + QStringLiteral(" · ") + dt);
    }

    void ageLabelShowsYearWhenDifferent()
    {
        const QDateTime now(QDate(2027, 1, 5), QTime(9, 0), QTimeZone::UTC);
        QVERIFY(ageLabel(t0(), now, AgeDisplay::DateTime).contains(QStringLiteral("2026")));
    }

    void undoCompleteAndRemove()
    {
        TaskStore s;
        QSignalSpy spy(&s, &TaskStore::changed);
        const QString a = s.add(QStringLiteral("A"), t0());
        const QString b = s.add(QStringLiteral("B"), t0());
        QVERIFY(!s.canUndo());
        QVERIFY(s.complete(a, t0().addSecs(10)));
        QVERIFY(s.remove(b, t0().addSecs(20)));
        QVERIFY(!s.complete(a)); // already closed
        QCOMPARE(s.openTasks(SortOrder::OldestFirst).size(), 0);
        QCOMPARE(s.lastUndo()->kind, TaskStore::UndoKind::Remove);

        QVERIFY(s.undo()); // undo remove B
        QCOMPARE(s.find(b)->status, TaskStatus::Open);
        QVERIFY(!s.find(b)->removedAt.isValid());
        QCOMPARE(s.find(a)->status, TaskStatus::Completed);

        QVERIFY(s.undo()); // undo complete A
        QCOMPARE(s.find(a)->status, TaskStatus::Open);
        QVERIFY(!s.find(a)->completedAt.isValid());
        QVERIFY(!s.undo());
        QCOMPARE(spy.count(), 6);
    }

    void undoKeepsLaterEdits()
    {
        TaskStore s;
        const QString a = s.add(QStringLiteral("A"), t0());
        s.complete(a);
        s.edit(a, QStringLiteral("A2")); // edits are allowed on history items internally
        s.undo();
        QCOMPARE(s.find(a)->text, QStringLiteral("A2"));
        QVERIFY(s.find(a)->isOpen());
    }

    void editRules()
    {
        TaskStore s;
        const QString a = s.add(QStringLiteral("A"));
        QVERIFY(!s.edit(a, QStringLiteral("   ")));
        QVERIFY(!s.edit(a, QStringLiteral("A")));
        QVERIFY(s.edit(a, QStringLiteral("  new\ttext ")));
        QCOMPARE(s.find(a)->text, QStringLiteral("new text"));
        QVERIFY(!s.edit(QStringLiteral("nope"), QStringLiteral("x")));
    }

    void historyGrouping()
    {
        TaskStore s;
        const QString a = s.add(QStringLiteral("A"), t0());
        const QString b = s.add(QStringLiteral("B"), t0());
        const QString c = s.add(QStringLiteral("C"), t0());
        const QString d = s.add(QStringLiteral("D"), t0());
        s.complete(a, t0().addDays(1));                   // Dec 2 09:00
        s.remove(b, t0().addDays(1).addSecs(3600));       // Dec 2 10:00
        s.complete(c, t0().addDays(3));                   // Dec 4
        const QList<HistoryDay> h = s.history();
        QCOMPARE(h.size(), 2);
        QCOMPARE(h[0].date, QDate(2026, 12, 4));
        QCOMPARE(h[0].tasks.size(), 1);
        QCOMPARE(h[1].date, QDate(2026, 12, 2));
        QCOMPARE(h[1].tasks.size(), 2);
        QCOMPARE(h[1].tasks[0].text, QStringLiteral("B")); // newest first within the day
        QCOMPARE(h[1].tasks[1].text, QStringLiteral("A"));
        Q_UNUSED(d);
    }

    void jsonRoundTripAndSchema()
    {
        TaskStore s;
        const QString a = s.add(QStringLiteral("Write \"report\""), t0());
        const QString b = s.add(QStringLiteral("B"), t0().addSecs(5));
        s.setPinned(a, true);
        s.setColor(a, QStringLiteral("teal"));
        s.complete(b, t0().addSecs(100));

        const QJsonObject root = QJsonDocument::fromJson(s.toJson()).object();
        QCOMPARE(root.value(QStringLiteral("version")).toInt(), 2);
        const QJsonObject first = root.value(QStringLiteral("tasks")).toArray().at(0).toObject();
        for (const char *key : {"id", "text", "createdAt", "completedAt", "removedAt", "pinned", "color", "folderId", "status"})
            QVERIFY2(first.contains(QLatin1String(key)), key);
        QCOMPARE(first.value(QStringLiteral("createdAt")).toString(), QStringLiteral("2026-12-01T09:00:00.000Z"));
        QVERIFY(first.value(QStringLiteral("completedAt")).isNull());
        QCOMPARE(first.value(QStringLiteral("color")).toString(), QStringLiteral("teal"));
        QVERIFY(root.value(QStringLiteral("tasks")).toArray().at(1).toObject().value(QStringLiteral("color")).isNull());

        TaskStore s2;
        QVERIFY(s2.fromJson(s.toJson()));
        QCOMPARE(s2.all(), s.all());
    }

    void colors()
    {
        QCOMPARE(taskColorKeys().size(), 8);
        TaskStore s;
        const QString a = s.add(QStringLiteral("A"), t0());
        QSignalSpy spy(&s, &TaskStore::changed);
        QVERIFY(s.setColor(a, QStringLiteral("blue")));
        QVERIFY(!s.setColor(a, QStringLiteral("blue")));       // no change, no signal
        QVERIFY(!s.setColor(a, QStringLiteral("chartreuse"))); // not one of the 8
        QVERIFY(!s.setColor(QStringLiteral("nope"), QStringLiteral("red")));
        QCOMPARE(s.find(a)->color, QStringLiteral("blue"));
        QCOMPARE(spy.count(), 1);
        s.complete(a, t0().addSecs(10));
        QVERIFY(s.undo());
        QCOMPARE(s.find(a)->color, QStringLiteral("blue")); // undo keeps the color
        QVERIFY(s.setColor(a, QString()));
        QVERIFY(s.find(a)->color.isEmpty());

        // Files from before colors existed, and unknown names, load as "no color".
        TaskStore old;
        QVERIFY(old.fromJson(R"([{"id":"1","text":"x","createdAt":"2026-12-01T09:00:00.000Z","status":"open"},
                                 {"id":"2","text":"y","createdAt":"2026-12-01T09:00:00.000Z","color":"mauve"},
                                 {"id":"3","text":"z","createdAt":"2026-12-01T09:00:00.000Z","color":"pink"}])"));
        QVERIFY(old.find(QStringLiteral("1"))->color.isEmpty());
        QVERIFY(old.find(QStringLiteral("2"))->color.isEmpty());
        QCOMPARE(old.find(QStringLiteral("3"))->color, QStringLiteral("pink"));
    }

    void folderColors()
    {
        TaskStore s;
        const QString f = s.addFolder(QStringLiteral("Work"));
        QSignalSpy spy(&s, &TaskStore::changed);
        QVERIFY(s.setFolderColor(f, QStringLiteral("green")));
        QVERIFY(!s.setFolderColor(f, QStringLiteral("green")));
        QVERIFY(!s.setFolderColor(f, QStringLiteral("chartreuse")));
        QVERIFY(!s.setFolderColor(QStringLiteral("nope"), QStringLiteral("red")));
        QCOMPARE(spy.count(), 1);
        QCOMPARE(s.findFolder(f)->color, QStringLiteral("green"));

        TaskStore copy;
        QVERIFY(copy.fromJson(s.toJson()));
        QCOMPARE(copy.findFolder(f)->color, QStringLiteral("green"));
        QVERIFY(s.setFolderColor(f, QString()));
        QVERIFY(QJsonDocument::fromJson(s.toJson()).object().value(QStringLiteral("folders")).toArray().first().toObject().value(QStringLiteral("color")).isNull());

        // Folders saved before folder colors, and unknown names, load without a color.
        TaskStore old;
        QVERIFY(old.fromJson(R"({"version":2,"folders":[{"id":"a","name":"A","collapsed":false},{"id":"b","name":"B","color":"mauve"}],"tasks":[]})"));
        QVERIFY(old.findFolder(QStringLiteral("a"))->color.isEmpty());
        QVERIFY(old.findFolder(QStringLiteral("b"))->color.isEmpty());
    }

    void folders()
    {
        TaskStore s;
        QVERIFY(s.addFolder(QStringLiteral("   ")).isEmpty());
        const QString work = s.addFolder(QStringLiteral("  Work  "));
        const QString home = s.addFolder(QStringLiteral("Home"));
        QCOMPARE(s.findFolder(work)->name, QStringLiteral("Work"));

        const QString a = s.add(QStringLiteral("loose"), t0());
        const QString b = s.add(QStringLiteral("in work"), t0().addSecs(1), work);
        const QString c = s.add(QStringLiteral("bogus folder"), t0().addSecs(2), QStringLiteral("nope"));
        QCOMPARE(s.find(b)->folderId, work);
        QVERIFY(s.find(c)->folderId.isEmpty()); // unknown folder: added outside folders
        QCOMPARE(s.openTasks(SortOrder::OldestFirst, QString()).size(), 2);
        QCOMPARE(s.openTasks(SortOrder::OldestFirst, work).value(0).id, b);
        QCOMPARE(s.openTasks(SortOrder::OldestFirst).size(), 3); // the overall list still has everything

        QVERIFY(s.setTaskFolder(a, home));
        QVERIFY(!s.setTaskFolder(a, home));
        QVERIFY(!s.setTaskFolder(a, QStringLiteral("nope")));
        QVERIFY(s.renameFolder(home, QStringLiteral("House")));
        QVERIFY(!s.renameFolder(home, QStringLiteral(" ")));
        QVERIFY(s.setFolderCollapsed(home, true));
        QVERIFY(!s.setFolderCollapsed(home, true));
        QVERIFY(!s.moveFolder(work, -1)); // already first
        QVERIFY(s.moveFolder(work, 1));
        QCOMPARE(s.folders().value(0).id, home);

        // Deleting a folder moves its tasks (open and closed) out, and undo puts everything back.
        s.complete(a, t0().addSecs(50));
        const QString d = s.add(QStringLiteral("also house"), t0().addSecs(3), home);
        QVERIFY(s.deleteFolder(home));
        QVERIFY(!s.findFolder(home));
        QVERIFY(s.find(a)->folderId.isEmpty());
        QVERIFY(s.find(d)->folderId.isEmpty());
        QVERIFY(s.setTaskFolder(d, work)); // moved elsewhere before the undo: stays there
        QVERIFY(s.undo());
        QCOMPARE(s.folders().value(0).id, home); // back in its old place
        QCOMPARE(s.findFolder(home)->name, QStringLiteral("House"));
        QVERIFY(s.findFolder(home)->collapsed);
        QCOMPARE(s.find(a)->folderId, home);
        QCOMPARE(s.find(d)->folderId, work);

        // Round trip, and files from before folders existed.
        TaskStore s2;
        QVERIFY(s2.fromJson(s.toJson()));
        QCOMPARE(s2.folders(), s.folders());
        QCOMPARE(s2.all(), s.all());
        TaskStore v1;
        QVERIFY(v1.fromJson(R"({"version":1,"tasks":[{"id":"1","text":"x","createdAt":"2026-12-01T09:00:00.000Z","status":"open"}]})"));
        QVERIFY(v1.folders().isEmpty());
        QVERIFY(v1.find(QStringLiteral("1"))->folderId.isEmpty());
        TaskStore dangling;
        QVERIFY(dangling.fromJson(R"({"version":2,"folders":[{"id":"f","name":"F"}],
            "tasks":[{"id":"1","text":"x","createdAt":"2026-12-01T09:00:00.000Z","folderId":"gone"},
                     {"id":"2","text":"y","createdAt":"2026-12-01T09:00:00.000Z","folderId":"f"}]})"));
        QVERIFY(dangling.find(QStringLiteral("1"))->folderId.isEmpty());
        QCOMPARE(dangling.find(QStringLiteral("2"))->folderId, QStringLiteral("f"));
    }

    void markdownGroupsByFolder()
    {
        TaskStore s;
        const QString work = s.addFolder(QStringLiteral("Work"));
        s.addFolder(QStringLiteral("Empty"));
        s.add(QStringLiteral("loose task"), t0());
        s.add(QStringLiteral("work task"), t0().addSecs(1), work);
        const QString done = s.add(QStringLiteral("finished"), t0().addSecs(2), work);
        s.complete(done, t0().addSecs(60));
        const QString md = renderMarkdown(s, SortOrder::OldestFirst, t0().addDays(1));
        const int loose = md.indexOf(QStringLiteral("- [ ] loose task"));
        const int heading = md.indexOf(QStringLiteral("\n### Work\n\n- [ ] work task"));
        QVERIFY2(loose > 0 && heading > loose, qPrintable(md));
        QVERIFY(!md.contains(QStringLiteral("### Empty"))); // folders without open tasks are left out
        QVERIFY(md.contains(QStringLiteral("- [x] finished — completed ")));
        QVERIFY(md.contains(QStringLiteral(" (Work)\n")));
        const QString xml = QString::fromUtf8(renderDocxDocumentXml(s, SortOrder::OldestFirst, t0().addDays(1)));
        QVERIFY(xml.contains(QStringLiteral("<w:pStyle w:val=\"Heading2\"/></w:pPr><w:r><w:t xml:space=\"preserve\">Work</w:t>")));
    }

    void saveKeepsBackupAndRecovers()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("sub/tasks.json"));
        TaskStore s;
        s.add(QStringLiteral("first"));
        QVERIFY(s.save(path));
        QVERIFY(!QFile::exists(path + QStringLiteral(".bak")));
        s.add(QStringLiteral("second"));
        QVERIFY(s.save(path));
        QVERIFY(QFile::exists(path + QStringLiteral(".bak")));

        TaskStore fromBak;
        QVERIFY(fromBak.load(path + QStringLiteral(".bak")));
        QCOMPARE(fromBak.all().size(), 1);

        // Corrupt main file -> load falls back to .bak
        QFile f(path);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("{not json");
        f.close();
        TaskStore recovered;
        QVERIFY(recovered.load(path));
        QCOMPARE(recovered.all().size(), 1);
    }

    void markdownOutput()
    {
        TaskStore s;
        const QString a = s.add(QStringLiteral("Open one"), t0());
        const QString p = s.add(QStringLiteral("Pinned one"), t0().addSecs(60));
        const QString c = s.add(QStringLiteral("Done one"), t0());
        const QString r = s.add(QStringLiteral("Gone one"), t0());
        s.setPinned(p, true);
        s.complete(c, t0().addDays(1));
        s.remove(r, t0().addDays(2));
        const QString md = renderMarkdown(s, SortOrder::OldestFirst, t0().addDays(4));

        QVERIFY(md.startsWith(QStringLiteral("# Remindr\n")));
        const qsizetype openIdx = md.indexOf(QStringLiteral("## Open tasks"));
        const qsizetype histIdx = md.indexOf(QStringLiteral("## History"));
        QVERIFY(openIdx > 0 && histIdx > openIdx);
        // Pinned first, open tasks before history.
        const qsizetype pinIdx = md.indexOf(QStringLiteral("- [ ] 📌 Pinned one"));
        const qsizetype openOneIdx = md.indexOf(QStringLiteral("- [ ] Open one — added 2026-12-01 09:00"));
        QVERIFY(pinIdx > openIdx && openOneIdx > pinIdx && openOneIdx < histIdx);
        QVERIFY(md.contains(QStringLiteral("### 2026-12-03 (Thursday)\n\n- [-] ~~Gone one~~ — removed 09:00")));
        QVERIFY(md.contains(QStringLiteral("### 2026-12-02 (Wednesday)\n\n- [x] Done one — completed 09:00")));
        QVERIFY(md.indexOf(QStringLiteral("2026-12-03 (")) < md.indexOf(QStringLiteral("2026-12-02 ("))); // newest day first
        Q_UNUSED(a);
    }

    void docxOutput()
    {
        TaskStore s;
        s.add(QStringLiteral("Tom & Jerry <script>"), t0());
        const QString c = s.add(QStringLiteral("Finished"), t0());
        s.complete(c, t0().addDays(1));
        const QByteArray docx = renderDocx(s, SortOrder::OldestFirst, t0().addDays(2));
        QVERIFY(docx.startsWith("PK"));

        QBuffer buf;
        buf.setData(docx);
        KZip zip(&buf);
        QVERIFY(zip.open(QIODevice::ReadOnly));
        for (const char *name : {"[Content_Types].xml", "_rels/.rels", "word/document.xml", "word/styles.xml", "word/_rels/document.xml.rels"})
            QVERIFY2(zip.directory()->file(QLatin1String(name)), name);
        const QByteArray xml = zip.directory()->file(QStringLiteral("word/document.xml"))->data();
        QVERIFY(xml.contains("Tom &amp; Jerry &lt;script&gt;"));
        QVERIFY(xml.contains("Open tasks"));
        QVERIFY(xml.contains("History"));
        QVERIFY(xml.indexOf("Open tasks") < xml.indexOf("Finished"));
        QVERIFY(xml.contains("2026-12-02 (Wednesday)"));
        // Well-formed XML
        QXmlStreamReader r(xml);
        while (!r.atEnd())
            r.readNext();
        QVERIFY2(!r.hasError(), qPrintable(r.errorString()));
    }

    void writeExportsAtomically()
    {
        QTemporaryDir dir;
        TaskStore s;
        s.add(QStringLiteral("x"));
        const QString folder = dir.filePath(QStringLiteral("Remindr"));
        QVERIFY(writeExports(folder, ExportFormats::Both, s, SortOrder::OldestFirst));
        QVERIFY(QFile::exists(folder + QStringLiteral("/Remindr.md")));
        QVERIFY(QFile::exists(folder + QStringLiteral("/Remindr.docx")));
        QCOMPARE(QDir(folder).entryList(QDir::Files).size(), 2); // no temp files left behind

        QVERIFY(QFile::remove(folder + QStringLiteral("/Remindr.docx")));
        QVERIFY(writeExports(folder, ExportFormats::Markdown, s, SortOrder::OldestFirst));
        QVERIFY(!QFile::exists(folder + QStringLiteral("/Remindr.docx")));

        // Unwritable folder: fails cleanly, no crash.
        QString err;
        QVERIFY(!writeExports(QStringLiteral("/proc/remindr-nope"), ExportFormats::Both, s, SortOrder::OldestFirst, &err));
        QVERIFY(!err.isEmpty());
    }
};

QTEST_GUILESS_MAIN(TestCore)
#include "test_core.moc"
