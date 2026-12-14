// SPDX-License-Identifier: MIT
#include "exporter.h"

#include <KZip>

#include <QBuffer>
#include <QDir>
#include <QLocale>
#include <QSaveFile>

namespace Remindr {

namespace {

QString localDateTime(const QDateTime &dt)
{
    return dt.toLocalTime().toString(QStringLiteral("yyyy-MM-dd HH:mm"));
}

QString localTime(const QDateTime &dt)
{
    return dt.toLocalTime().toString(QStringLiteral("HH:mm"));
}

QString dayHeading(const QDate &d)
{
    // ISO date first so it sorts and links nicely in Obsidian, then a readable weekday.
    return d.toString(Qt::ISODate) + QStringLiteral(" (") + QLocale::c().toString(d, QStringLiteral("dddd")) + QLatin1Char(')');
}

QString mdEscape(QString s)
{
    // Keep task text literal; only neutralise characters that would change the list structure.
    s.replace(QLatin1Char('\n'), QLatin1Char(' '));
    if (s.startsWith(QLatin1Char('#')) || s.startsWith(QLatin1Char('>')))
        s.prepend(QLatin1Char('\\'));
    return s;
}

QString xmlEscape(const QString &s)
{
    QString out = s.toHtmlEscaped(); // & < > "
    out.replace(QLatin1Char('\''), QStringLiteral("&apos;"));
    // Strip control characters that are invalid in XML 1.0.
    QString clean;
    clean.reserve(out.size());
    for (QChar c : std::as_const(out))
        if (c.unicode() >= 0x20 || c == QLatin1Char('\t'))
            clean.append(c);
    return clean;
}

// Open tasks in display order: those outside folders first, then each folder that has any.
struct OpenGroup {
    QString heading; // empty for tasks outside folders
    QList<Task> tasks;
};

QList<OpenGroup> openGroups(const TaskStore &store, SortOrder order)
{
    QList<OpenGroup> groups;
    const QList<Task> loose = store.openTasks(order, QString());
    if (!loose.isEmpty())
        groups.append({QString(), loose});
    for (const Folder &f : store.folders()) {
        const QList<Task> tasks = store.openTasks(order, f.id);
        if (!tasks.isEmpty())
            groups.append({f.name, tasks});
    }
    return groups;
}

// " (Work)" after a history entry that was in a folder.
QString folderSuffix(const TaskStore &store, const Task &t)
{
    const auto f = store.findFolder(t.folderId);
    return f ? QStringLiteral(" (%1)").arg(f->name) : QString();
}

} // namespace

QString renderMarkdown(const TaskStore &store, SortOrder order, const QDateTime &now)
{
    QString md;
    md += QStringLiteral("# Remindr\n\n");
    md += QStringLiteral("_Updated automatically by Remindr on %1. Edits made here are overwritten._\n\n").arg(localDateTime(now));
    md += QStringLiteral("## Open tasks\n\n");
    const QList<OpenGroup> groups = openGroups(store, order);
    if (groups.isEmpty())
        md += QStringLiteral("_No open tasks._\n");
    for (int g = 0; g < groups.size(); ++g) {
        if (!groups[g].heading.isEmpty())
            md += QStringLiteral("%1### %2\n\n").arg(g > 0 ? QStringLiteral("\n") : QString(), mdEscape(groups[g].heading));
        for (const Task &t : groups[g].tasks) {
            md += QStringLiteral("- [ ] ");
            if (t.pinned)
                md += QStringLiteral("📌 ");
            md += mdEscape(t.text);
            md += QStringLiteral(" — added %1\n").arg(localDateTime(t.createdAt));
        }
    }
    md += QStringLiteral("\n## History\n");
    const QList<HistoryDay> days = store.history();
    if (days.isEmpty())
        md += QStringLiteral("\n_Nothing completed or removed yet._\n");
    for (const HistoryDay &day : days) {
        md += QStringLiteral("\n### %1\n\n").arg(dayHeading(day.date));
        for (const Task &t : day.tasks) {
            if (t.status == TaskStatus::Completed)
                md += QStringLiteral("- [x] %1 — completed %2%3\n").arg(mdEscape(t.text), localTime(t.completedAt), mdEscape(folderSuffix(store, t)));
            else
                md += QStringLiteral("- [-] ~~%1~~ — removed %2%3\n").arg(mdEscape(t.text), localTime(t.removedAt), mdEscape(folderSuffix(store, t)));
        }
    }
    return md;
}

namespace {

QString para(const QString &text, const QString &style = {}, bool strike = false, bool italic = false)
{
    QString p = QStringLiteral("<w:p>");
    if (!style.isEmpty())
        p += QStringLiteral("<w:pPr><w:pStyle w:val=\"%1\"/></w:pPr>").arg(style);
    p += QStringLiteral("<w:r>");
    if (strike || italic) {
        p += QStringLiteral("<w:rPr>");
        if (italic)
            p += QStringLiteral("<w:i/>");
        if (strike)
            p += QStringLiteral("<w:strike/>");
        p += QStringLiteral("</w:rPr>");
    }
    p += QStringLiteral("<w:t xml:space=\"preserve\">%1</w:t></w:r></w:p>").arg(xmlEscape(text));
    return p;
}

// A task line: box + text (optionally struck through) + grey suffix.
QString taskPara(const QString &box, const QString &text, const QString &suffix, bool strike)
{
    QString p = QStringLiteral("<w:p><w:pPr><w:pStyle w:val=\"TaskItem\"/></w:pPr>");
    p += QStringLiteral("<w:r><w:t xml:space=\"preserve\">%1 </w:t></w:r>").arg(xmlEscape(box));
    p += QStringLiteral("<w:r>%1<w:t xml:space=\"preserve\">%2</w:t></w:r>")
             .arg(strike ? QStringLiteral("<w:rPr><w:strike/></w:rPr>") : QString(), xmlEscape(text));
    p += QStringLiteral("<w:r><w:rPr><w:color w:val=\"7F8C8D\"/></w:rPr><w:t xml:space=\"preserve\">%1</w:t></w:r>").arg(xmlEscape(suffix));
    p += QStringLiteral("</w:p>");
    return p;
}

const char *kContentTypes =
    "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
    "<Types xmlns=\"http://schemas.openxmlformats.org/package/2006/content-types\">"
    "<Default Extension=\"rels\" ContentType=\"application/vnd.openxmlformats-package.relationships+xml\"/>"
    "<Default Extension=\"xml\" ContentType=\"application/xml\"/>"
    "<Override PartName=\"/word/document.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.wordprocessingml.document.main+xml\"/>"
    "<Override PartName=\"/word/styles.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.wordprocessingml.styles+xml\"/>"
    "</Types>";

const char *kRootRels =
    "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
    "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">"
    "<Relationship Id=\"rId1\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/officeDocument\" Target=\"word/document.xml\"/>"
    "</Relationships>";

const char *kDocRels =
    "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
    "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">"
    "<Relationship Id=\"rId1\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/styles\" Target=\"styles.xml\"/>"
    "</Relationships>";

const char *kStyles =
    "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
    "<w:styles xmlns:w=\"http://schemas.openxmlformats.org/wordprocessingml/2006/main\">"
    "<w:docDefaults><w:rPrDefault><w:rPr><w:rFonts w:ascii=\"Calibri\" w:hAnsi=\"Calibri\" w:eastAsia=\"Calibri\" w:cs=\"Calibri\"/>"
    "<w:sz w:val=\"22\"/><w:szCs w:val=\"22\"/></w:rPr></w:rPrDefault>"
    "<w:pPrDefault><w:pPr><w:spacing w:after=\"80\" w:line=\"264\" w:lineRule=\"auto\"/></w:pPr></w:pPrDefault></w:docDefaults>"
    "<w:style w:type=\"paragraph\" w:default=\"1\" w:styleId=\"Normal\"><w:name w:val=\"Normal\"/><w:qFormat/></w:style>"
    "<w:style w:type=\"paragraph\" w:styleId=\"Title\"><w:name w:val=\"Title\"/><w:basedOn w:val=\"Normal\"/><w:next w:val=\"Normal\"/><w:qFormat/>"
    "<w:pPr><w:spacing w:after=\"120\"/></w:pPr><w:rPr><w:b/><w:sz w:val=\"48\"/><w:szCs w:val=\"48\"/></w:rPr></w:style>"
    "<w:style w:type=\"paragraph\" w:styleId=\"Heading1\"><w:name w:val=\"heading 1\"/><w:basedOn w:val=\"Normal\"/><w:next w:val=\"Normal\"/><w:qFormat/>"
    "<w:pPr><w:keepNext/><w:spacing w:before=\"320\" w:after=\"120\"/><w:outlineLvl w:val=\"0\"/></w:pPr><w:rPr><w:b/><w:sz w:val=\"32\"/><w:szCs w:val=\"32\"/></w:rPr></w:style>"
    "<w:style w:type=\"paragraph\" w:styleId=\"Heading2\"><w:name w:val=\"heading 2\"/><w:basedOn w:val=\"Normal\"/><w:next w:val=\"Normal\"/><w:qFormat/>"
    "<w:pPr><w:keepNext/><w:spacing w:before=\"240\" w:after=\"80\"/><w:outlineLvl w:val=\"1\"/></w:pPr><w:rPr><w:b/><w:sz w:val=\"26\"/><w:szCs w:val=\"26\"/></w:rPr></w:style>"
    "<w:style w:type=\"paragraph\" w:customStyle=\"1\" w:styleId=\"TaskItem\"><w:name w:val=\"Task Item\"/><w:basedOn w:val=\"Normal\"/>"
    "<w:pPr><w:ind w:left=\"360\" w:hanging=\"360\"/></w:pPr></w:style>"
    "</w:styles>";

} // namespace

QByteArray renderDocxDocumentXml(const TaskStore &store, SortOrder order, const QDateTime &now)
{
    QString body;
    body += para(QStringLiteral("Remindr"), QStringLiteral("Title"));
    body += para(QStringLiteral("Updated automatically by Remindr on %1. Edits made here are overwritten.").arg(localDateTime(now)), {}, false, true);
    body += para(QStringLiteral("Open tasks"), QStringLiteral("Heading1"));
    const QList<OpenGroup> groups = openGroups(store, order);
    if (groups.isEmpty())
        body += para(QStringLiteral("No open tasks."), {}, false, true);
    for (const OpenGroup &g : groups) {
        if (!g.heading.isEmpty())
            body += para(g.heading, QStringLiteral("Heading2"));
        for (const Task &t : g.tasks) {
            const QString text = (t.pinned ? QStringLiteral("📌 ") : QString()) + t.text;
            body += taskPara(QStringLiteral("☐"), text,
                             QStringLiteral(" — added %1").arg(localDateTime(t.createdAt)), false);
        }
    }
    body += para(QStringLiteral("History"), QStringLiteral("Heading1"));
    const QList<HistoryDay> days = store.history();
    if (days.isEmpty())
        body += para(QStringLiteral("Nothing completed or removed yet."), {}, false, true);
    for (const HistoryDay &day : days) {
        body += para(dayHeading(day.date), QStringLiteral("Heading2"));
        for (const Task &t : day.tasks) {
            if (t.status == TaskStatus::Completed)
                body += taskPara(QStringLiteral("☑"), t.text, QStringLiteral(" — completed %1%2").arg(localTime(t.completedAt), folderSuffix(store, t)), false);
            else
                body += taskPara(QStringLiteral("☒"), t.text, QStringLiteral(" — removed %1%2").arg(localTime(t.removedAt), folderSuffix(store, t)), true);
        }
    }
    QString doc = QStringLiteral(
        "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
        "<w:document xmlns:w=\"http://schemas.openxmlformats.org/wordprocessingml/2006/main\" "
        "xmlns:r=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships\">"
        "<w:body>%1<w:sectPr><w:pgSz w:w=\"12240\" w:h=\"15840\"/>"
        "<w:pgMar w:top=\"1440\" w:right=\"1440\" w:bottom=\"1440\" w:left=\"1440\" w:header=\"720\" w:footer=\"720\" w:gutter=\"0\"/>"
        "</w:sectPr></w:body></w:document>")
                      .arg(body);
    return doc.toUtf8();
}

QByteArray renderDocx(const TaskStore &store, SortOrder order, const QDateTime &now)
{
    QBuffer buf;
    buf.open(QIODevice::ReadWrite);
    KZip zip(&buf);
    if (!zip.open(QIODevice::WriteOnly))
        return {};
    zip.setCompression(KZip::DeflateCompression);
    const QDateTime mtime = now.toLocalTime();
    auto add = [&](const QString &name, const QByteArray &data) {
        zip.writeFile(name, data, 0100644, QString(), QString(), mtime, mtime, mtime);
    };
    add(QStringLiteral("[Content_Types].xml"), kContentTypes);
    add(QStringLiteral("_rels/.rels"), kRootRels);
    add(QStringLiteral("word/_rels/document.xml.rels"), kDocRels);
    add(QStringLiteral("word/styles.xml"), kStyles);
    add(QStringLiteral("word/document.xml"), renderDocxDocumentXml(store, order, now));
    zip.close();
    return buf.data();
}

static bool writeAtomic(const QString &path, const QByteArray &data, QString *error)
{
    QSaveFile f(path); // writes a temp file in the same folder, then rename()s over the target
    if (!f.open(QIODevice::WriteOnly) || f.write(data) != data.size() || !f.commit()) {
        if (error)
            *error = QStringLiteral("%1: %2").arg(path, f.errorString());
        return false;
    }
    return true;
}

bool writeExports(const QString &folder, ExportFormats formats, const TaskStore &store, SortOrder order, QString *error)
{
    if (folder.isEmpty() || !QDir().mkpath(folder)) {
        if (error)
            *error = QStringLiteral("Cannot create folder %1").arg(folder);
        return false;
    }
    const QDateTime now = QDateTime::currentDateTimeUtc();
    const QDir dir(folder);
    bool ok = true;
    if (int(formats) & int(ExportFormats::Markdown))
        ok = writeAtomic(dir.filePath(QStringLiteral("Remindr.md")), renderMarkdown(store, order, now).toUtf8(), error) && ok;
    if (int(formats) & int(ExportFormats::Docx)) {
        const QByteArray docx = renderDocx(store, order, now);
        ok = (!docx.isEmpty() && writeAtomic(dir.filePath(QStringLiteral("Remindr.docx")), docx, error)) && ok;
    }
    return ok;
}

} // namespace Remindr
