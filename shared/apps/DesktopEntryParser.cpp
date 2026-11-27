#include "apps/DesktopEntryParser.hpp"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <cstddef>
#include <cstdint>
#include <utility>

namespace {

QString localeForKey(const QString &key, const QString &base)
{
    const QString prefix = base + QLatin1Char('[');
    if (!key.startsWith(prefix) || !key.endsWith(QLatin1Char(']')))
        return {};
    return key.mid(prefix.size(), key.size() - prefix.size() - 1);
}

void assignStringField(DesktopEntryRecord &record, const QString &key, const QString &value)
{
    if (key == QStringLiteral("Name")) {
        record.name = value;
    } else if (key == QStringLiteral("GenericName")) {
        record.genericName = value;
    } else if (key == QStringLiteral("Comment")) {
        record.comment = value;
    } else if (key == QStringLiteral("Icon")) {
        record.icon = value;
    } else if (key == QStringLiteral("Exec")) {
        record.exec = value;
    } else if (key == QStringLiteral("TryExec")) {
        record.tryExec = value;
    } else if (key == QStringLiteral("StartupWMClass")) {
        record.startupWmClass = value;
    }
}

void assignActionField(DesktopEntryAction &action, const QString &key, const QString &value)
{
    if (key == QStringLiteral("Name"))
        action.name = value;
    else if (key == QStringLiteral("Icon"))
        action.icon = value;
    else if (key == QStringLiteral("Exec"))
        action.exec = value;
    else if (const QString locale = localeForKey(key, QStringLiteral("Name")); !locale.isNull())
        action.localizedNames.insert(locale, value);
}

struct RustDesktopText {
    const uint8_t *data;
    size_t size;
};

extern "C" bool astrea_parse_desktop_entry(const uint16_t *data, size_t size,
    void (*emitField)(void *, uint8_t, RustDesktopText, RustDesktopText), void *context);

QString fromRust(RustDesktopText text)
{
    return QString::fromUtf8(reinterpret_cast<const char *>(text.data),
                            static_cast<qsizetype>(text.size));
}

QStringList *listField(DesktopEntryRecord &record, const QString &key)
{
    if (key == QStringLiteral("Keywords")) return &record.keywords;
    if (key == QStringLiteral("Categories")) return &record.categories;
    if (key == QStringLiteral("OnlyShowIn")) return &record.onlyShowIn;
    if (key == QStringLiteral("NotShowIn")) return &record.notShowIn;
    const QString locale = localeForKey(key, QStringLiteral("Keywords"));
    return locale.isNull() ? nullptr : &record.localizedKeywords[locale];
}

void projectField(void *context, uint8_t event, RustDesktopText keyText, RustDesktopText valueText)
{
    auto &record = *static_cast<DesktopEntryRecord *>(context);
    const QString key = fromRust(keyText);
    const QString value = fromRust(valueText);
    switch (event) {
    case 0:
        if (key == QStringLiteral("Terminal")) record.terminal = value == QStringLiteral("true");
        else if (key == QStringLiteral("NoDisplay")) record.noDisplay = value == QStringLiteral("true");
        else if (key == QStringLiteral("Hidden")) record.hidden = value == QStringLiteral("true");
        else if (const QString locale = localeForKey(key, QStringLiteral("Name")); !locale.isNull())
            record.localizedNames.insert(locale, value);
        else if (const QString locale = localeForKey(key, QStringLiteral("GenericName")); !locale.isNull())
            record.localizedGenericNames.insert(locale, value);
        else if (const QString locale = localeForKey(key, QStringLiteral("Comment")); !locale.isNull())
            record.localizedComments.insert(locale, value);
        else
            assignStringField(record, key, value);
        break;
    case 1:
        if (auto *list = listField(record, key)) list->clear();
        break;
    case 2:
        if (auto *list = listField(record, key)) list->append(value);
        break;
    case 3: {
        DesktopEntryAction action;
        action.id = key;
        record.actions.append(std::move(action));
        break;
    }
    case 4:
        if (!record.actions.isEmpty())
            assignActionField(record.actions.last(), key, value);
        break;
    default:
        break;
    }
}

} // namespace

namespace DesktopEntryParser {

std::optional<DesktopEntryRecord> parse(const QString &sourceFilePath,
                                         const QString &applicationRoot)
{
    QFile file(sourceFilePath);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
        return std::nullopt;

    const QString absoluteSource = QFileInfo(sourceFilePath).absoluteFilePath();
    const QString absoluteRoot = QFileInfo(applicationRoot).absoluteFilePath();
    QString relativePath = QDir(absoluteRoot).relativeFilePath(absoluteSource);
    relativePath = QDir::cleanPath(relativePath);
    if (relativePath.isEmpty() || relativePath == QStringLiteral("."))
        return std::nullopt;

    const QString desktopSuffix = QStringLiteral(".desktop");
    if (!relativePath.endsWith(desktopSuffix))
        return std::nullopt;

    DesktopEntryRecord record;
    record.sourceFilePath = absoluteSource;
    record.desktopFileName = relativePath;
    record.desktopFileName.replace(QLatin1Char('/'), QLatin1Char('-'));
    record.id = record.desktopFileName.left(record.desktopFileName.size() - desktopSuffix.size());

    const QString text = QString::fromUtf8(file.readAll());
    if (!astrea_parse_desktop_entry(text.utf16(), static_cast<size_t>(text.size()),
                                    projectField, &record))
        return std::nullopt;
    return record;
}

} // namespace DesktopEntryParser
