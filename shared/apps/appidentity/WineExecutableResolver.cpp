#include "apps/appidentity/WineExecutableResolver.hpp"

#include <QDir>
#include <QFile>
#include <cstddef>
#include <cstdint>

namespace {
struct RustWineBytes { const uint8_t *data; size_t size; };
using Emit = void (*)(void *, RustWineBytes);
extern "C" void astrea_wine_parse_stem(RustWineBytes cmdline, RustWineBytes className, Emit emitValue, void *context);
extern "C" int64_t astrea_wine_find_process(RustWineBytes root, RustWineBytes name, int64_t preferred);
extern "C" void astrea_wine_translate(RustWineBytes windowsPath, RustWineBytes prefix, Emit emitValue, void *context);
extern "C" void astrea_wine_host_path(RustWineBytes root, int64_t pid, RustWineBytes home, Emit emitValue, void *context);

RustWineBytes view(const QByteArray &bytes)
{
    return {reinterpret_cast<const uint8_t *>(bytes.constData()), static_cast<size_t>(bytes.size())};
}

void text(void *context, RustWineBytes bytes)
{
    *static_cast<QString *>(context) = QString::fromUtf8(
        reinterpret_cast<const char *>(bytes.data), static_cast<qsizetype>(bytes.size));
}

void path(void *context, RustWineBytes bytes)
{
    *static_cast<QString *>(context) = QFile::decodeName(QByteArray(
        reinterpret_cast<const char *>(bytes.data), static_cast<qsizetype>(bytes.size)));
}
} // namespace

QString WineExecutableResolver::parseExeStem(const QString &cmdline, const QString &className)
{
    QString result;
    astrea_wine_parse_stem(view(cmdline.toUtf8()), view(className.toUtf8()), text, &result);
    return result;
}

qint64 WineExecutableResolver::findProcessForExe(const QString &exeName, qint64 preferredPid,
                                                 const QString &procRoot)
{
    return astrea_wine_find_process(view(QFile::encodeName(procRoot)), view(exeName.toUtf8()), preferredPid);
}

QString WineExecutableResolver::translateWindowsPath(const QString &windowsPath, const QString &prefix)
{
    QString result;
    astrea_wine_translate(view(windowsPath.toUtf8()), view(QFile::encodeName(prefix)), path, &result);
    return result;
}

QString WineExecutableResolver::hostExecutablePath(qint64 pid, const QString &procRoot)
{
    QString result;
    astrea_wine_host_path(view(QFile::encodeName(procRoot)), pid,
        view(QFile::encodeName(QDir::homePath())), path, &result);
    return result;
}
