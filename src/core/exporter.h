// SPDX-License-Identifier: MIT
// Renders the ongoing Remindr.md / Remindr.docx files.
#pragma once

#include "taskstore.h"

#include <QByteArray>
#include <QString>

namespace Remindr {

enum class ExportFormats { Markdown = 1, Docx = 2, Both = 3 };

QString renderMarkdown(const TaskStore &store, SortOrder order, const QDateTime &now = QDateTime::currentDateTimeUtc());
QByteArray renderDocx(const TaskStore &store, SortOrder order, const QDateTime &now = QDateTime::currentDateTimeUtc());
QByteArray renderDocxDocumentXml(const TaskStore &store, SortOrder order, const QDateTime &now);

// Writes the selected formats atomically into folder. Returns false (with a message) on any failure;
// callers just retry on the next change.
bool writeExports(const QString &folder, ExportFormats formats, const TaskStore &store, SortOrder order, QString *error = nullptr);

} // namespace Remindr
