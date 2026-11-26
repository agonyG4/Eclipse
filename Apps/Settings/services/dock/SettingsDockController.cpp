#include "services/dock/SettingsDockController.hpp"

#include "dock/DockConfigStore.hpp"

#include <QDir>
#include <QFileInfo>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusVariant>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QUrl>
#include <QVariantMap>

#include <QtMath>

namespace {

QString topbarOrderPath(const QString &dockConfigPath)
{
    const QString directory = QFileInfo(dockConfigPath).absolutePath() + QStringLiteral("/ui/");
    const QString taskbar = directory + QStringLiteral("taskbar-order.json");
    return QFileInfo::exists(taskbar) ? taskbar : directory + QStringLiteral("topbar-order.json");
}

QString statusItemLabel(const QString &key)
{
    if (key == QStringLiteral("builtin:network"))
        return QStringLiteral("network");
    if (key == QStringLiteral("builtin:bluetooth"))
        return QStringLiteral("bluetooth");
    if (key == QStringLiteral("builtin:volume"))
        return QStringLiteral("volume");
    // tray:<percent-encoded id>:<object path>
    if (key.startsWith(QStringLiteral("tray:"))) {
        const QString rest = key.mid(5);
        const QString id = rest.section(QLatin1Char(':'), 0, 0);
        return QUrl::fromPercentEncoding(id.toUtf8());
    }
    return key;
}

QDBusVariant dbusProperty(const QString &service, const QString &path,
                          const QString &interface, const QString &name)
{
    QDBusMessage call = QDBusMessage::createMethodCall(
        service, path, QStringLiteral("org.freedesktop.DBus.Properties"), QStringLiteral("Get"));
    call << interface << name;
    const QDBusMessage reply = QDBusConnection::sessionBus().call(call, QDBus::Block, 300);
    if (reply.type() != QDBusMessage::ReplyMessage || reply.arguments().isEmpty())
        return {};
    return reply.arguments().constFirst().value<QDBusVariant>();
}

// The tray apps registered right now, as the Bar's order keys
// ("tray:<encoded Id>:<object path>"), read from the shell's watcher.
QStringList liveTrayKeys()
{
    const QStringList registered = dbusProperty(
        QStringLiteral("org.kde.StatusNotifierWatcher"), QStringLiteral("/StatusNotifierWatcher"),
        QStringLiteral("org.kde.StatusNotifierWatcher"),
        QStringLiteral("RegisteredStatusNotifierItems")).variant().toStringList();
    QStringList keys;
    for (const QString &entry : registered) {
        const qsizetype slash = entry.indexOf(QLatin1Char('/'));
        const QString service = slash < 0 ? entry : entry.left(slash);
        const QString path = slash < 0 ? QStringLiteral("/StatusNotifierItem") : entry.mid(slash);
        const QString id = dbusProperty(service, path, QStringLiteral("org.kde.StatusNotifierItem"),
                                        QStringLiteral("Id")).variant().toString().trimmed();
        if (id.isEmpty())
            continue;
        keys.append(QStringLiteral("tray:") + QString::fromLatin1(QUrl::toPercentEncoding(id))
                    + QLatin1Char(':') + path);
    }
    return keys;
}

QString productionConfigPath()
{
    return QDir::homePath() + QStringLiteral("/.config/AstreaOS/dock.json");
}

bool equalReal(double left, double right)
{
    return qFuzzyCompare(left + 1.0, right + 1.0);
}

} // namespace

SettingsDockController::SettingsDockController(const QString &configPath, QObject *parent)
    : QObject(parent)
    , m_configPath(QFileInfo(configPath.isEmpty() ? productionConfigPath() : configPath)
                       .absoluteFilePath())
    , m_config(DockConfig::defaults())
    , m_lastPersisted(m_config)
{
    m_refreshDebounce.setSingleShot(true);
    m_refreshDebounce.setInterval(100);
    connect(&m_refreshDebounce, &QTimer::timeout, this, &SettingsDockController::refresh);

    m_writeDebounce.setSingleShot(true);
    m_writeDebounce.setInterval(180);
    connect(&m_writeDebounce, &QTimer::timeout, this, &SettingsDockController::flush);

    m_restoreUndoTimer.setSingleShot(true);
    m_restoreUndoTimer.setInterval(4000);
    connect(&m_restoreUndoTimer, &QTimer::timeout,
            this, &SettingsDockController::clearUndoRestore);

    connect(&m_watcher, &QFileSystemWatcher::fileChanged, this,
            [this](const QString &) {
                addPathWithParents(m_configPath);
                m_refreshDebounce.start();
            });
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this,
            [this](const QString &) { m_refreshDebounce.start(); });

    addPathWithParents(m_configPath);
    refresh();
}

QByteArray SettingsDockController::livePreviewPayload() const
{
    return QJsonDocument(
        DockConfigCodec::patchKnownFields({}, m_config, false))
        .toJson(QJsonDocument::Compact);
}

SettingsDockController::~SettingsDockController()
{
    flush();
}

bool SettingsDockController::samePersonalization(const DockConfig &left,
                                                 const DockConfig &right)
{
    return left.iconSize == right.iconSize && left.panelPadding == right.panelPadding
        && left.itemSpacing == right.itemSpacing && left.hoverEffect == right.hoverEffect
        && equalReal(left.magnificationScale, right.magnificationScale)
        && equalReal(left.magnificationRadius, right.magnificationRadius)
        && left.edgeMargin == right.edgeMargin && left.position == right.position
        && left.floating == right.floating && left.cornerRadius == right.cornerRadius
        && left.autoHide == right.autoHide && left.indicatorStyle == right.indicatorStyle
        && left.indicatorSize == right.indicatorSize
        && left.hoverIndicator == right.hoverIndicator
        && left.hoverIndicatorStrength == right.hoverIndicatorStrength
        && left.pressEffect == right.pressEffect
        && left.pressEffectStrength == right.pressEffectStrength
        && left.minimizedThumbnailsEnabled == right.minimizedThumbnailsEnabled
        && left.windowPreviewsEnabled == right.windowPreviewsEnabled
        && left.minimizeToApplication == right.minimizeToApplication
        && left.separateUnpinnedApps == right.separateUnpinnedApps
        && left.showTrash == right.showTrash
        && left.style == right.style
        && left.taskbarHeight == right.taskbarHeight
        && left.taskbarIconSize == right.taskbarIconSize
        && left.taskbarAlignment == right.taskbarAlignment
        && left.taskbarClickAnimation == right.taskbarClickAnimation
        && left.taskbarLaunchAnimation == right.taskbarLaunchAnimation
        && left.startMenuStyle == right.startMenuStyle
        && left.startMenuExitToScreenEdge == right.startMenuExitToScreenEdge
        && left.startMenuShowRecommended == right.startMenuShowRecommended
        && left.startMenuTheme == right.startMenuTheme
        && left.launchpadBlurPasses == right.launchpadBlurPasses
        && left.taskbarShowClock == right.taskbarShowClock
        && left.taskbarShowDate == right.taskbarShowDate
        && left.taskbarShowStatus == right.taskbarShowStatus
        && left.taskbarShowWorkspaces == right.taskbarShowWorkspaces
        && left.taskbarHiddenStatus == right.taskbarHiddenStatus
        && left.animationsEnabled == right.animationsEnabled
        && equalReal(left.animationSpeed, right.animationSpeed);
}

bool SettingsDockController::sameConfig(const DockConfig &left, const DockConfig &right)
{
    return samePersonalization(left, right) && left.pins == right.pins;
}

void SettingsDockController::applyLocalConfig(const DockConfig &config)
{
    const DockConfig previous = m_config;
    const bool previousIsDefault = m_isDefault;
    m_config = config;
    m_config.bottomMargin = m_config.edgeMargin;

    if (previous.iconSize != m_config.iconSize)
        emit iconSizeChanged();
    if (previous.panelPadding != m_config.panelPadding)
        emit panelPaddingChanged();
    if (previous.itemSpacing != m_config.itemSpacing)
        emit itemSpacingChanged();
    if (previous.hoverEffect != m_config.hoverEffect)
        emit hoverEffectChanged();
    if (!equalReal(previous.magnificationScale, m_config.magnificationScale))
        emit magnificationScaleChanged();
    if (!equalReal(previous.magnificationRadius, m_config.magnificationRadius))
        emit magnificationRadiusChanged();
    if (previous.edgeMargin != m_config.edgeMargin)
        emit edgeMarginChanged();
    if (previous.position != m_config.position)
        emit positionChanged();
    if (previous.floating != m_config.floating)
        emit floatingChanged();
    if (previous.cornerRadius != m_config.cornerRadius)
        emit cornerRadiusChanged();
    if (previous.autoHide != m_config.autoHide)
        emit autoHideChanged();
    if (previous.indicatorStyle != m_config.indicatorStyle)
        emit indicatorStyleChanged();
    if (previous.indicatorSize != m_config.indicatorSize)
        emit indicatorSizeChanged();
    if (previous.hoverIndicator != m_config.hoverIndicator)
        emit hoverIndicatorChanged();
    if (previous.hoverIndicatorStrength != m_config.hoverIndicatorStrength)
        emit hoverIndicatorStrengthChanged();
    if (previous.pressEffect != m_config.pressEffect)
        emit pressEffectChanged();
    if (previous.pressEffectStrength != m_config.pressEffectStrength)
        emit pressEffectStrengthChanged();
    if (previous.minimizedThumbnailsEnabled != m_config.minimizedThumbnailsEnabled)
        emit minimizedThumbnailsEnabledChanged();
    if (previous.windowPreviewsEnabled != m_config.windowPreviewsEnabled)
        emit windowPreviewsEnabledChanged();
    if (previous.minimizeToApplication != m_config.minimizeToApplication)
        emit minimizeToApplicationChanged();
    if (previous.separateUnpinnedApps != m_config.separateUnpinnedApps)
        emit separateUnpinnedAppsChanged();
    if (previous.showTrash != m_config.showTrash)
        emit showTrashChanged();
    if (previous.style != m_config.style)
        emit styleChanged();
    if (previous.taskbarHeight != m_config.taskbarHeight
        || previous.taskbarIconSize != m_config.taskbarIconSize
        || previous.taskbarAlignment != m_config.taskbarAlignment
        || previous.taskbarClickAnimation != m_config.taskbarClickAnimation
        || previous.taskbarLaunchAnimation != m_config.taskbarLaunchAnimation
        || previous.startMenuStyle != m_config.startMenuStyle
        || previous.startMenuExitToScreenEdge != m_config.startMenuExitToScreenEdge
        || previous.startMenuShowRecommended != m_config.startMenuShowRecommended
        || previous.launchpadBlurPasses != m_config.launchpadBlurPasses
        || previous.taskbarShowClock != m_config.taskbarShowClock
        || previous.taskbarShowDate != m_config.taskbarShowDate
        || previous.taskbarShowStatus != m_config.taskbarShowStatus
        || previous.taskbarShowWorkspaces != m_config.taskbarShowWorkspaces
        || previous.taskbarHiddenStatus != m_config.taskbarHiddenStatus)
        emit taskbarChanged();
    if (previous.animationsEnabled != m_config.animationsEnabled)
        emit animationsEnabledChanged();
    if (!equalReal(previous.animationSpeed, m_config.animationSpeed))
        emit animationSpeedChanged();
    m_isDefault = samePersonalization(m_config, DockConfig::defaults());
    if (previousIsDefault != m_isDefault)
        emit isDefaultChanged();
    if (!sameConfig(previous, m_config))
        emit configChanged();
}

void SettingsDockController::setLastError(const QString &error)
{
    const QString bounded = error.trimmed().left(512);
    if (m_lastError == bounded)
        return;
    m_lastError = bounded;
    emit lastErrorChanged();
}

void SettingsDockController::setFieldConfig(const DockConfig &config)
{
    if (sameConfig(m_config, config))
        return;
    applyLocalConfig(config);
    scheduleWrite();
}

void SettingsDockController::scheduleWrite()
{
    if (!m_pendingWrite) {
        m_pendingWrite = true;
        emit pendingWriteChanged();
    }
    m_writeDebounce.start();
}

void SettingsDockController::addPathWithParents(const QString &path)
{
    const QFileInfo fileInfo(path);
    if (fileInfo.exists()) {
        if (!m_watcher.files().contains(path))
            m_watcher.addPath(path);
    }

    QString directory = fileInfo.absolutePath();
    while (!directory.isEmpty() && !QDir(directory).exists()) {
        const QString parent = QFileInfo(directory).absolutePath();
        if (parent == directory)
            break;
        directory = parent;
    }
    if (!directory.isEmpty() && !m_watcher.directories().contains(directory))
        m_watcher.addPath(directory);
}

void SettingsDockController::refresh()
{
    if (m_pendingWrite) {
        return;
    }

    refreshFromDisk();
}

bool SettingsDockController::refreshFromDisk()
{
    const DockConfigCodec::JsonResult json = DockConfigCodec::readJsonObject(m_configPath);
    if (!json.error.isEmpty()) {
        setLastError(json.error);
        addPathWithParents(m_configPath);
        return false;
    }

    QStringList diagnostics;
    const DockConfig next = DockConfigCodec::parse(json.exists ? json.object : QJsonObject{},
                                                   &diagnostics);
    applyLocalConfig(next);
    m_lastPersisted = next;
    setLastError(diagnostics.join(QStringLiteral("; ")));
    addPathWithParents(m_configPath);
    return true;
}

bool SettingsDockController::flushPendingWrite()
{
    m_writeDebounce.stop();
    if (!m_pendingWrite)
        return true;

    DockConfigStore store(m_configPath);
    QString error;
    const bool wrote = store.writePersonalization(m_config, &error);

    m_pendingWrite = false;
    emit pendingWriteChanged();
    m_refreshDebounce.stop();

    if (wrote) {
        // Always converge the in-memory snapshot with the file that the store
        // actually wrote. This also imports pins changed by another writer.
        refreshFromDisk();
    } else {
        // A failed write must not leave the local draft selected. Prefer the
        // latest readable disk state, while retaining the bounded write error.
        if (!refreshFromDisk())
            applyLocalConfig(m_lastPersisted);
        setLastError(error);
    }

    addPathWithParents(m_configPath);
    return wrote;
}

void SettingsDockController::flush()
{
    flushPendingWrite();
}

void SettingsDockController::clearUndoRestore()
{
    m_restoreUndoTimer.stop();
    if (!m_canUndoRestore)
        return;
    m_canUndoRestore = false;
    emit canUndoRestoreChanged();
}

void SettingsDockController::restoreDefaults()
{
    if (m_isDefault)
        return;

    m_restoreSnapshot = m_config;
    DockConfig defaults = DockConfig::defaults();
    defaults.pins = m_config.pins;
    applyLocalConfig(defaults);
    scheduleWrite();

    if (flushPendingWrite()) {
        if (!m_canUndoRestore) {
            m_canUndoRestore = true;
            emit canUndoRestoreChanged();
        }
        m_restoreUndoTimer.start();
    } else {
        clearUndoRestore();
    }
}

void SettingsDockController::undoRestore()
{
    if (!m_canUndoRestore)
        return;

    DockConfig restored = m_restoreSnapshot;
    restored.pins = m_config.pins;
    applyLocalConfig(restored);
    scheduleWrite();
    if (flushPendingWrite())
        clearUndoRestore();
}

void SettingsDockController::setIconSize(int value)
{
    DockConfig next = m_config;
    next.iconSize = DockConfigCodec::parse(QJsonObject{{QStringLiteral("iconSize"), value}}).iconSize;
    setFieldConfig(next);
}

void SettingsDockController::setPanelPadding(int value)
{
    DockConfig next = m_config;
    next.panelPadding = DockConfigCodec::parse(QJsonObject{{QStringLiteral("panelPadding"), value}})
                            .panelPadding;
    setFieldConfig(next);
}

void SettingsDockController::setItemSpacing(int value)
{
    DockConfig next = m_config;
    next.itemSpacing = DockConfigCodec::parse(QJsonObject{{QStringLiteral("itemSpacing"), value}})
                           .itemSpacing;
    setFieldConfig(next);
}

void SettingsDockController::setHoverEffect(const QString &value)
{
    DockConfig next = m_config;
    next.hoverEffect = DockConfigCodec::parse(
                           QJsonObject{{QStringLiteral("hoverEffect"), value}})
                           .hoverEffect;
    setFieldConfig(next);
}

void SettingsDockController::setMagnificationScale(double value)
{
    DockConfig next = m_config;
    next.magnificationScale = DockConfigCodec::parse(
                                  QJsonObject{{QStringLiteral("magnificationScale"), value}})
                                  .magnificationScale;
    setFieldConfig(next);
}

void SettingsDockController::setMagnificationRadius(double value)
{
    DockConfig next = m_config;
    next.magnificationRadius = DockConfigCodec::parse(
                                   QJsonObject{{QStringLiteral("magnificationRadius"), value}})
                                   .magnificationRadius;
    setFieldConfig(next);
}

void SettingsDockController::setEdgeMargin(int value)
{
    DockConfig next = m_config;
    next.edgeMargin = DockConfigCodec::parse(QJsonObject{{QStringLiteral("edgeMargin"), value}})
                          .edgeMargin;
    setFieldConfig(next);
}

QVariantList SettingsDockController::statusItems() const
{
    QVariantList items;
    for (const QString &key : m_statusOrder) {
        if (key == QStringLiteral("builtin:clock") || key == QStringLiteral("builtin:workspaces")
            || key == QStringLiteral("builtin:astrea") || key == QStringLiteral("builtin:apps")
            || key.startsWith(QStringLiteral("tray-fallback:")))
            continue;
        items.append(QVariantMap{
            {QStringLiteral("key"), key},
            {QStringLiteral("label"), statusItemLabel(key)},
            {QStringLiteral("builtin"), key.startsWith(QStringLiteral("builtin:"))},
        });
    }
    return items;
}

void SettingsDockController::refreshStatusItems()
{
    QStringList order{QStringLiteral("builtin:network"), QStringLiteral("builtin:bluetooth"),
                      QStringLiteral("builtin:volume")};
    const DockConfigCodec::JsonResult json
        = DockConfigCodec::readJsonObject(topbarOrderPath(m_configPath));
    const QJsonArray stored = json.object.value(QStringLiteral("items")).toArray();
    if (!stored.isEmpty()) {
        order.clear();
        for (const QJsonValue &value : stored) {
            const QString key = value.toString();
            if (!key.isEmpty() && !order.contains(key))
                order.append(key);
        }
    }
    // Tray apps running now that were never reordered join before the
    // system icons, where the Bar puts them.
    for (const QString &key : liveTrayKeys()) {
        if (order.contains(key))
            continue;
        const qsizetype firstBuiltin = order.indexOf(QStringLiteral("builtin:network"));
        order.insert(firstBuiltin < 0 ? order.size() : firstBuiltin, key);
    }
    // Hidden keys stay listed even when their app is gone, so they can be
    // shown again.
    for (const QString &key : m_config.taskbarHiddenStatus) {
        if (!order.contains(key))
            order.append(key);
    }
    if (order == m_statusOrder)
        return;
    m_statusOrder = order;
    emit statusItemsChanged();
}

void SettingsDockController::setTaskbarHeight(int value)
{
    DockConfig next = m_config;
    next.taskbarHeight = DockConfigCodec::parse(
        QJsonObject{{QStringLiteral("taskbarHeight"), value}}).taskbarHeight;
    setFieldConfig(next);
}

void SettingsDockController::setTaskbarIconSize(int value)
{
    DockConfig next = m_config;
    next.taskbarIconSize = DockConfigCodec::parse(
        QJsonObject{{QStringLiteral("taskbarIconSize"), value}}).taskbarIconSize;
    setFieldConfig(next);
}

void SettingsDockController::setTaskbarAlignment(const QString &value)
{
    DockConfig next = m_config;
    next.taskbarAlignment = DockConfigCodec::parse(
        QJsonObject{{QStringLiteral("taskbarAlignment"), value}}).taskbarAlignment;
    setFieldConfig(next);
}

void SettingsDockController::setTaskbarClickAnimation(const QString &value)
{
    DockConfig next = m_config;
    next.taskbarClickAnimation = DockConfigCodec::parse(
        QJsonObject{{QStringLiteral("taskbarClickAnimation"), value}}).taskbarClickAnimation;
    setFieldConfig(next);
}

void SettingsDockController::setTaskbarLaunchAnimation(const QString &value)
{
    DockConfig next = m_config;
    next.taskbarLaunchAnimation = DockConfigCodec::parse(
        QJsonObject{{QStringLiteral("taskbarLaunchAnimation"), value}}).taskbarLaunchAnimation;
    setFieldConfig(next);
}

void SettingsDockController::setStartMenuStyle(const QString &value)
{
    DockConfig next = m_config;
    next.startMenuStyle = DockConfigCodec::parse(
        QJsonObject{{QStringLiteral("startMenuStyle"), value}}).startMenuStyle;
    setFieldConfig(next);
}

void SettingsDockController::setStartMenuExitToScreenEdge(bool value)
{
    DockConfig next = m_config;
    next.startMenuExitToScreenEdge = value;
    setFieldConfig(next);
}

void SettingsDockController::setStartMenuShowRecommended(bool value)
{
    DockConfig next = m_config;
    next.startMenuShowRecommended = value;
    setFieldConfig(next);
}

void SettingsDockController::setLaunchpadBlurPasses(int value)
{
    DockConfig next = m_config;
    next.launchpadBlurPasses = qBound(1, value, 6);
    setFieldConfig(next);
}

void SettingsDockController::setTaskbarShowClock(bool value)
{
    DockConfig next = m_config;
    next.taskbarShowClock = value;
    setFieldConfig(next);
}

void SettingsDockController::setTaskbarShowDate(bool value)
{
    DockConfig next = m_config;
    next.taskbarShowDate = value;
    setFieldConfig(next);
}

void SettingsDockController::setTaskbarShowWorkspaces(bool value)
{
    DockConfig next = m_config;
    next.taskbarShowWorkspaces = value;
    setFieldConfig(next);
}

void SettingsDockController::setTaskbarShowStatus(bool value)
{
    DockConfig next = m_config;
    next.taskbarShowStatus = value;
    setFieldConfig(next);
}

void SettingsDockController::setStatusItemHidden(const QString &key, bool hidden)
{
    if (key.isEmpty() || key.size() > 512)
        return;
    DockConfig next = m_config;
    next.taskbarHiddenStatus.removeAll(key);
    if (hidden && next.taskbarHiddenStatus.size() < DockConfigCodec::kMaximumHiddenStatus)
        next.taskbarHiddenStatus.append(key);
    setFieldConfig(next);
    flush();
}

void SettingsDockController::setStyle(const QString &value)
{
    DockConfig next = m_config;
    next.style = DockConfigCodec::parse(QJsonObject{{QStringLiteral("style"), value}}).style;
    setFieldConfig(next);
}

void SettingsDockController::setPosition(const QString &value)
{
    DockConfig next = m_config;
    next.position = DockConfigCodec::parse(QJsonObject{{QStringLiteral("position"), value}})
                        .position;
    setFieldConfig(next);
}

void SettingsDockController::setFloating(bool value)
{
    DockConfig next = m_config;
    next.floating = DockConfigCodec::parse(QJsonObject{{QStringLiteral("floating"), value}})
                        .floating;
    setFieldConfig(next);
}

void SettingsDockController::setCornerRadius(int value)
{
    DockConfig next = m_config;
    next.cornerRadius = DockConfigCodec::parse(QJsonObject{{QStringLiteral("cornerRadius"), value}})
                            .cornerRadius;
    setFieldConfig(next);
}

void SettingsDockController::setAutoHide(const QString &value)
{
    DockConfig next = m_config;
    next.autoHide = DockConfigCodec::parse(QJsonObject{{QStringLiteral("autoHide"), value}})
                        .autoHide;
    setFieldConfig(next);
}

void SettingsDockController::setHoverIndicator(const QString &value)
{
    DockConfig next = m_config;
    next.hoverIndicator = DockConfigCodec::parse(
                   QJsonObject{{QStringLiteral("hoverIndicator"), value}})
                   .hoverIndicator;
    setFieldConfig(next);
}

void SettingsDockController::setHoverIndicatorStrength(int value)
{
    DockConfig next = m_config;
    next.hoverIndicatorStrength = DockConfigCodec::parse(
                   QJsonObject{{QStringLiteral("hoverIndicatorStrength"), value}})
                   .hoverIndicatorStrength;
    setFieldConfig(next);
}

void SettingsDockController::setPressEffect(const QString &value)
{
    DockConfig next = m_config;
    next.pressEffect = DockConfigCodec::parse(
                   QJsonObject{{QStringLiteral("pressEffect"), value}})
                   .pressEffect;
    setFieldConfig(next);
}

void SettingsDockController::setPressEffectStrength(int value)
{
    DockConfig next = m_config;
    next.pressEffectStrength = DockConfigCodec::parse(
                   QJsonObject{{QStringLiteral("pressEffectStrength"), value}})
                   .pressEffectStrength;
    setFieldConfig(next);
}

void SettingsDockController::setIndicatorStyle(const QString &value)
{
    DockConfig next = m_config;
    next.indicatorStyle = DockConfigCodec::parse(
                              QJsonObject{{QStringLiteral("indicatorStyle"), value}})
                              .indicatorStyle;
    setFieldConfig(next);
}

void SettingsDockController::setIndicatorSize(int value)
{
    DockConfig next = m_config;
    next.indicatorSize = DockConfigCodec::parse(
                             QJsonObject{{QStringLiteral("indicatorSize"), value}})
                             .indicatorSize;
    setFieldConfig(next);
}

void SettingsDockController::setAnimationsEnabled(bool value)
{
    DockConfig next = m_config;
    next.animationsEnabled = DockConfigCodec::parse(
                                 QJsonObject{{QStringLiteral("animationsEnabled"), value}})
                                 .animationsEnabled;
    setFieldConfig(next);
}

void SettingsDockController::setAnimationSpeed(double value)
{
    DockConfig next = m_config;
    next.animationSpeed = DockConfigCodec::parse(
                              QJsonObject{{QStringLiteral("animationSpeed"), value}})
                              .animationSpeed;
    setFieldConfig(next);
}

void SettingsDockController::setMinimizedThumbnailsEnabled(bool value)
{
    DockConfig next = m_config;
    next.minimizedThumbnailsEnabled = value;
    setFieldConfig(next);
}

void SettingsDockController::setWindowPreviewsEnabled(bool value)
{
    DockConfig next = m_config;
    next.windowPreviewsEnabled = value;
    setFieldConfig(next);
}

void SettingsDockController::setMinimizeToApplication(bool value)
{
    DockConfig next = m_config;
    next.minimizeToApplication = value;
    setFieldConfig(next);
}

void SettingsDockController::setSeparateUnpinnedApps(bool value)
{
    DockConfig next = m_config;
    next.separateUnpinnedApps = value;
    setFieldConfig(next);
}

void SettingsDockController::setShowTrash(bool value)
{
    DockConfig next = m_config;
    next.showTrash = value;
    setFieldConfig(next);
}
