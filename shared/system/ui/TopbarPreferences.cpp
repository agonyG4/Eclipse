#include "TopbarPreferences.hpp"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>

TopbarPreferences::TopbarPreferences(QObject *parent)
    : QObject(parent)
    , m_configPath(defaultConfigPath())
{
    m_reloadDebounce.setSingleShot(true);
    m_reloadDebounce.setInterval(40);
    connect(&m_reloadDebounce, &QTimer::timeout, this, &TopbarPreferences::reload);
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, &m_reloadDebounce,
            qOverload<>(&QTimer::start));
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, &m_reloadDebounce,
            qOverload<>(&QTimer::start));
    reload();
}

QString TopbarPreferences::defaultConfigPath()
{
    return QDir::homePath() + QStringLiteral("/.config/AstreaOS/topbar.json");
}

QString TopbarPreferences::normalizedPopupStyle(const QString &style)
{
    return style.trimmed().compare(QStringLiteral("attached"), Qt::CaseInsensitive) == 0
        ? QStringLiteral("attached")
        : QStringLiteral("floating");
}

QString TopbarPreferences::normalizedMicrophoneColor(const QString &color)
{
    static const QRegularExpression hex(QStringLiteral("^#[0-9a-f]{6}$"));
    const auto normalized = color.trimmed().toLower();
    return hex.match(normalized).hasMatch() ? normalized : QStringLiteral("#ff9f0a");
}

void TopbarPreferences::setConfigPath(const QString &path)
{
    const QString resolved = path.isEmpty() ? defaultConfigPath() : path;
    if (m_configPath == resolved)
        return;
    m_configPath = resolved;
    emit configPathChanged();
    reload();
}

void TopbarPreferences::watch()
{
    if (!m_watcher.files().isEmpty())
        m_watcher.removePaths(m_watcher.files());
    if (!m_watcher.directories().isEmpty())
        m_watcher.removePaths(m_watcher.directories());
    const QFileInfo info(m_configPath);
    // QSaveFile replaces the file, which drops a file watch; the directory
    // watch catches the rename and re-arms it.
    QDir directory = info.absoluteDir();
    while (!directory.exists() && !directory.isRoot())
        directory = QFileInfo(directory.absolutePath()).absoluteDir();
    if (directory.exists())
        m_watcher.addPath(directory.absolutePath());
    if (info.exists())
        m_watcher.addPath(info.absoluteFilePath());
}

void TopbarPreferences::reload()
{
    watch();
    QFile file(m_configPath);
    QJsonObject root;
    if (file.exists()) {
        if (!file.open(QIODevice::ReadOnly)) {
            setLastError(file.errorString());
            return;
        }
        QJsonParseError parseError;
        const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &parseError);
        if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
            setLastError(parseError.error == QJsonParseError::NoError
                             ? QStringLiteral("Topbar preferences are not a JSON object")
                             : parseError.errorString());
            return;
        }
        root = document.object();
    }
    const auto style = normalizedPopupStyle(root.value(QStringLiteral("popupStyle")).toString());
    if (m_popupStyle != style) {
        m_popupStyle = style;
        emit popupStyleChanged();
    }
    const auto color = normalizedMicrophoneColor(root.value(QStringLiteral("microphoneColor")).toString());
    if (m_microphoneColor != color) {
        m_microphoneColor = color;
        emit microphoneColorChanged();
    }
    const bool alwaysVisible = root.value(QStringLiteral("microphoneAlwaysVisible")).toBool();
    if (m_microphoneAlwaysVisible != alwaysVisible) {
        m_microphoneAlwaysVisible = alwaysVisible;
        emit microphoneAlwaysVisibleChanged();
    }
    setLastError({});
}

void TopbarPreferences::setPopupStyle(const QString &style)
{
    const QString normalized = normalizedPopupStyle(style);
    if (m_popupStyle != normalized)
        persist(QStringLiteral("popupStyle"), normalized);
}

void TopbarPreferences::setMicrophoneColor(const QString &color)
{
    const auto normalized = normalizedMicrophoneColor(color);
    if (m_microphoneColor != normalized)
        persist(QStringLiteral("microphoneColor"), normalized);
}

void TopbarPreferences::setMicrophoneAlwaysVisible(bool alwaysVisible)
{
    if (m_microphoneAlwaysVisible != alwaysVisible)
        persist(QStringLiteral("microphoneAlwaysVisible"), alwaysVisible);
}

void TopbarPreferences::persist(const QString &key, const QJsonValue &value)
{
    const QFileInfo info(m_configPath);
    if (!QDir().mkpath(info.absolutePath())) {
        setLastError(QStringLiteral("Could not create the topbar configuration directory"));
        return;
    }

    QJsonObject root;
    QFile existing(m_configPath);
    if (existing.open(QIODevice::ReadOnly)) {
        const QJsonDocument document = QJsonDocument::fromJson(existing.readAll());
        if (document.isObject())
            root = document.object();
    }
    root.insert(key, value);

    QSaveFile file(m_configPath);
    if (!file.open(QIODevice::WriteOnly)) {
        setLastError(file.errorString());
        return;
    }
    const QByteArray payload = QJsonDocument(root).toJson(QJsonDocument::Indented);
    if (file.write(payload) != payload.size() || !file.commit()) {
        setLastError(file.errorString());
        return;
    }
    reload();
}

void TopbarPreferences::setLastError(const QString &error)
{
    if (m_lastError == error)
        return;
    m_lastError = error;
    emit lastErrorChanged();
}
