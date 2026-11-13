#include "apps/appidentity/WineExecutableResolver.hpp"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>

#include <algorithm>

QString WineExecutableResolver::parseExeStem(const QString &cmdline, const QString &className) {
    if (className.endsWith(QStringLiteral(".exe"), Qt::CaseInsensitive))
        return QFileInfo(className).completeBaseName();

    static const QRegularExpression re(QStringLiteral("(?:^|\\s|/|\\\\)([^\\s/\\\\]+\\.exe)(?:$|\\s|\\\"|\\')"), QRegularExpression::CaseInsensitiveOption);
    auto matches = re.globalMatch(cmdline);
    QString bestExe;
    while (matches.hasNext()) {
        auto match = matches.next();
        QString exe = match.captured(1);
        if (exe.toLower() != QStringLiteral("wine.exe")
            && exe.toLower() != QStringLiteral("wine64.exe")
            && exe.toLower() != QStringLiteral("steam.exe")) {
            bestExe = exe;
        }
    }
    if (!bestExe.isEmpty())
        return QFileInfo(bestExe).completeBaseName();
    return {};
}

namespace {

QByteArray readProcFile(const QString &path, qint64 limit)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    return file.read(limit);
}

QString argvZero(qint64 pid, const QString &procRoot)
{
    const QByteArray cmdline = readProcFile(procRoot + QLatin1Char('/') + QString::number(pid)
                                                + QStringLiteral("/cmdline"),
                                            4096);
    const int end = cmdline.indexOf('\0');
    return QString::fromUtf8(end < 0 ? cmdline : cmdline.left(end));
}

QString baseName(const QString &path)
{
    const int slash = std::max(path.lastIndexOf(QLatin1Char('/')), path.lastIndexOf(QLatin1Char('\\')));
    return path.mid(slash + 1);
}

QString environmentValue(qint64 pid, const QString &procRoot, const QByteArray &key)
{
    const QByteArray environ = readProcFile(procRoot + QLatin1Char('/') + QString::number(pid)
                                                + QStringLiteral("/environ"),
                                            256 * 1024);
    const QByteArray prefix = key + '=';
    for (const QByteArray &entry : environ.split('\0')) {
        if (entry.startsWith(prefix))
            return QString::fromUtf8(entry.mid(prefix.size()));
    }
    return {};
}

} // namespace

qint64 WineExecutableResolver::findProcessForExe(const QString &exeName, qint64 preferredPid,
                                                 const QString &procRoot)
{
    const QString wanted = baseName(exeName);
    if (wanted.isEmpty())
        return 0;
    const auto matches = [&](qint64 pid) {
        return baseName(argvZero(pid, procRoot)).compare(wanted, Qt::CaseInsensitive) == 0;
    };
    if (preferredPid > 0 && matches(preferredPid))
        return preferredPid;
    qint64 best = 0;
    const QStringList entries = QDir(procRoot).entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QString &entry : entries) {
        bool numeric = false;
        const qint64 pid = entry.toLongLong(&numeric);
        // Highest pid: the most recently started instance.
        if (numeric && pid > best && matches(pid))
            best = pid;
    }
    return best;
}

QString WineExecutableResolver::translateWindowsPath(const QString &windowsPath, const QString &prefix)
{
    static const QRegularExpression drive(QStringLiteral("^([A-Za-z]):[\\\\/](.*)$"));
    const auto match = drive.match(windowsPath);
    if (!match.hasMatch() || prefix.isEmpty())
        return {};
    QString rest = match.captured(2);
    rest.replace(QLatin1Char('\\'), QLatin1Char('/'));
    return prefix + QStringLiteral("/dosdevices/") + match.captured(1).toLower()
        + QStringLiteral(":/") + rest;
}

QString WineExecutableResolver::hostExecutablePath(qint64 pid, const QString &procRoot)
{
    const QString executable = argvZero(pid, procRoot);
    if (executable.isEmpty())
        return {};
    QString candidate;
    if (executable.startsWith(QLatin1Char('/'))) {
        candidate = executable;
    } else {
        QString prefix = environmentValue(pid, procRoot, "WINEPREFIX");
        if (prefix.isEmpty())
            prefix = QDir::homePath() + QStringLiteral("/.wine");
        candidate = translateWindowsPath(executable, prefix);
        if (candidate.isEmpty()) {
            // Relative to the process's working directory.
            const QFileInfo cwd(procRoot + QLatin1Char('/') + QString::number(pid) + QStringLiteral("/cwd"));
            QString relative = executable;
            relative.replace(QLatin1Char('\\'), QLatin1Char('/'));
            candidate = cwd.symLinkTarget() + QLatin1Char('/') + relative;
        }
    }
    const QFileInfo file(candidate);
    return file.isFile() ? file.canonicalFilePath() : QString();
}
