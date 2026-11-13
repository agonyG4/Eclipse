#include "apps/appidentity/ExecutableIconCache.hpp"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>

namespace {

constexpr int kIconSize = 256;
constexpr int kExtractTimeoutMs = 5000;

QString extractorPath()
{
    const QString found = QStandardPaths::findExecutable(QStringLiteral("astrea-file-icon"));
    if (!found.isEmpty())
        return found;
    // Session environments do not always carry ~/.local/bin in PATH.
    const QString local = QDir::homePath() + QStringLiteral("/.local/bin/astrea-file-icon");
    return QFileInfo(local).isExecutable() ? local : QString();
}

QString cacheKey(const QFileInfo &file, const QString &identity)
{
    const QByteArray material = identity.toUtf8() + '\n'
        + QByteArray::number(file.size()) + '\n'
        + QByteArray::number(file.lastModified().toMSecsSinceEpoch());
    return QString::fromLatin1(QCryptographicHash::hash(material, QCryptographicHash::Sha1).toHex());
}

} // namespace

QString ExecutableIconCache::cacheDirectory()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation)
        + QStringLiteral("/astrea/app-icons");
}

QString ExecutableIconCache::iconForExecutable(const QString &executable)
{
    const QFileInfo file(executable);
    if (!file.isFile() || !file.isReadable())
        return {};
    const QString directory = cacheDirectory();
    const QString key = cacheKey(file, file.canonicalFilePath());
    const QString icon = directory + QLatin1Char('/') + key + QStringLiteral(".png");
    const QString missing = directory + QLatin1Char('/') + key + QStringLiteral(".none");
    if (QFileInfo::exists(icon))
        return icon;
    if (QFileInfo::exists(missing))
        return {};

    const QString extractor = extractorPath();
    if (extractor.isEmpty() || !QDir().mkpath(directory))
        return {};
    const QString staging = icon + QStringLiteral(".part");
    QProcess process;
    process.setProcessChannelMode(QProcess::ForwardedErrorChannel);
    process.start(extractor, {QStringLiteral("-s"), QString::number(kIconSize),
                              file.canonicalFilePath(), staging});
    const bool finished = process.waitForFinished(kExtractTimeoutMs);
    if (!finished) {
        process.kill();
        process.waitForFinished(500);
    }
    if (finished && process.exitStatus() == QProcess::NormalExit && process.exitCode() == 0
        && QFile::rename(staging, icon)) {
        return icon;
    }
    QFile::remove(staging);
    // Remember only a definite "no icon", not a timeout or a crash.
    if (finished && process.exitStatus() == QProcess::NormalExit && process.exitCode() == 1) {
        QFile marker(missing);
        if (marker.open(QIODevice::WriteOnly))
            marker.close();
    }
    return {};
}

QString ExecutableIconCache::cacheIconFile(const QString &source, const QString &identity)
{
    const QFileInfo file(source);
    if (!file.isFile() || !file.isReadable() || file.size() > 8 * 1024 * 1024)
        return {};
    // .DirIcon carries no extension; tell PNG from SVG by content.
    QFile probe(file.canonicalFilePath());
    if (!probe.open(QIODevice::ReadOnly))
        return {};
    const QByteArray head = probe.read(512);
    probe.close();
    QString suffix;
    if (head.startsWith("\x89PNG\r\n\x1a\n"))
        suffix = QStringLiteral(".png");
    else if (head.contains("<svg") || head.trimmed().startsWith("<?xml"))
        suffix = QStringLiteral(".svg");
    else
        return {};
    const QString directory = cacheDirectory();
    const QString icon = directory + QLatin1Char('/') + cacheKey(file, identity) + suffix;
    if (QFileInfo::exists(icon))
        return icon;
    if (!QDir().mkpath(directory))
        return {};
    const QString staging = icon + QStringLiteral(".part");
    QFile::remove(staging);
    if (!QFile::copy(file.canonicalFilePath(), staging))
        return {};
    if (!QFile::rename(staging, icon)) {
        QFile::remove(staging);
        return QFileInfo::exists(icon) ? icon : QString();
    }
    return icon;
}
