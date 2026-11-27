#include "apps/appidentity/ProcessInspector.hpp"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <cstddef>
#include <cstdint>

namespace {

struct RustProcBytes {
    const uint8_t *data;
    size_t size;
};

extern "C" int64_t astrea_inspect_process(RustProcBytes root, int64_t pid,
    void (*emitField)(void *, uint8_t, RustProcBytes, RustProcBytes), void *context);
extern "C" void astrea_process_ancestors(RustProcBytes root, int64_t pid, int32_t depth,
    void (*emitParent)(void *, int64_t), void *context);

RustProcBytes view(const QByteArray &bytes)
{
    return {reinterpret_cast<const uint8_t *>(bytes.constData()),
            static_cast<size_t>(bytes.size())};
}

QString text(RustProcBytes bytes)
{
    return QString::fromUtf8(reinterpret_cast<const char *>(bytes.data),
                             static_cast<qsizetype>(bytes.size));
}

void project(void *context, uint8_t event, RustProcBytes key, RustProcBytes value)
{
    auto &info = *static_cast<ProcessInspector::ProcInfo *>(context);
    switch (event) {
    case 0: info.cmdline = text(key).trimmed(); break;
    case 1: info.env.insert(text(key), text(value)); break;
    case 2:
        info.cwd = QDir::cleanPath(QFileInfo(QFile::decodeName(QByteArray(
            reinterpret_cast<const char *>(key.data), static_cast<qsizetype>(key.size))))
            .absoluteFilePath());
        break;
    default: break;
    }
}

} // namespace

ProcessInspector::ProcInfo ProcessInspector::inspectProcess(qint64 pid, const QString &procRoot)
{
    ProcInfo info;
    info.pid = pid;
    const QByteArray root = QFile::encodeName(procRoot.isEmpty() ? QStringLiteral("/") : procRoot);
    info.ppid = astrea_inspect_process(view(root), pid, project, &info);
    return info;
}

QVector<qint64> ProcessInspector::getAncestors(qint64 pid, int maxDepth, const QString &procRoot)
{
    QVector<qint64> result;
    const QByteArray root = QFile::encodeName(procRoot.isEmpty() ? QStringLiteral("/") : procRoot);
    const auto append = [](void *context, int64_t parent) {
        static_cast<QVector<qint64> *>(context)->append(parent);
    };
    astrea_process_ancestors(view(root), pid, maxDepth, append, &result);
    return result;
}
