#include "core/TyphonAnimationSpeeds.hpp"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>

#include <cmath>

namespace {

// Mirrors Typhon's animation_control::config bounds.
constexpr double kMinGlobalSpeed = 0.5;
constexpr double kMaxGlobalSpeed = 2.0;
constexpr double kMinSlotSpeed = 0.25;
constexpr double kMaxSlotSpeed = 4.0;
// Larger than any document Typhon writes (16 KiB cap there).
constexpr qint64 kMaxDocumentBytes = 64 * 1024;

double boundedSpeed(const QJsonValue &value, double minimum, double maximum)
{
    if (!value.isDouble())
        return 1.0;
    const double speed = value.toDouble();
    return std::isfinite(speed) && speed >= minimum && speed <= maximum ? speed : 1.0;
}

} // namespace

TyphonAnimationSpeeds::TyphonAnimationSpeeds(QObject *parent)
    : TyphonAnimationSpeeds(defaultConfigPath(), parent)
{
}

TyphonAnimationSpeeds::TyphonAnimationSpeeds(const QString &configPath, QObject *parent)
    : QObject(parent), m_configPath(QFileInfo(configPath).absoluteFilePath())
{
    // Typhon replaces the file atomically, so the directory is watched too.
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, &TyphonAnimationSpeeds::reload);
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, &TyphonAnimationSpeeds::reload);
    reload();
}

QString TyphonAnimationSpeeds::defaultConfigPath()
{
    return QDir(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation))
        .filePath(QStringLiteral("AstreaOS/typhon/animations.json"));
}

TyphonAnimationSpeeds::Values TyphonAnimationSpeeds::parse(const QByteArray &json)
{
    Values values;
    QJsonParseError error;
    const QJsonDocument document = QJsonDocument::fromJson(json, &error);
    if (error.error != QJsonParseError::NoError || !document.isObject())
        return values;
    const QJsonObject object = document.object();
    values.enabled = object.value(QStringLiteral("enabled")).toBool(true);
    const double global = boundedSpeed(object.value(QStringLiteral("speed")),
                                       kMinGlobalSpeed, kMaxGlobalSpeed);
    const QJsonObject slotSpeeds = object.value(QStringLiteral("slotSpeeds")).toObject();
    values.minimize = global * boundedSpeed(slotSpeeds.value(QStringLiteral("window.minimize")),
                                            kMinSlotSpeed, kMaxSlotSpeed);
    values.restore = global * boundedSpeed(slotSpeeds.value(QStringLiteral("window.restore")),
                                           kMinSlotSpeed, kMaxSlotSpeed);
    return values;
}

void TyphonAnimationSpeeds::reload()
{
    Values next;
    QFile file(m_configPath);
    if (file.open(QIODevice::ReadOnly) && file.size() <= kMaxDocumentBytes)
        next = parse(file.readAll());
    updateWatchPaths();
    if (next == m_values)
        return;
    m_values = next;
    emit changed();
}

void TyphonAnimationSpeeds::updateWatchPaths()
{
    const QString directory = QFileInfo(m_configPath).absolutePath();
    if (QFileInfo::exists(directory) && !m_watcher.directories().contains(directory))
        m_watcher.addPath(directory);
    if (QFileInfo::exists(m_configPath) && !m_watcher.files().contains(m_configPath))
        m_watcher.addPath(m_configPath);
}
