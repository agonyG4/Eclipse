#pragma once

#include <QObject>
#include <QJsonObject>
#include <QString>
#include <QPointer>
#include <QUrl>
#include <QVariantList>
#include <QProcess>
#include <QTimer>
#include <functional>

// Optional Waywallen control plane. No renderer or daemon dependency is linked
// into Settings; the supported headless CLI is the protocol adapter.
class AnimatedWallpaperController final : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(bool available READ available NOTIFY changed)
    Q_PROPERTY(bool managedProvider READ managedProvider CONSTANT)
    Q_PROPERTY(QString error READ error NOTIFY changed)
    Q_PROPERTY(QVariantList wallpapers READ wallpapers NOTIFY changed)
    Q_PROPERTY(QVariantList displays READ displays NOTIFY changed)
    Q_PROPERTY(QString appliedName READ appliedName NOTIFY changed)
public:
    explicit AnimatedWallpaperController(QObject *parent = nullptr);
    bool busy() const { return m_busy; }
    bool available() const { return m_available; }
    bool managedProvider() const;
    QString error() const { return m_error; }
    QVariantList wallpapers() const { return m_wallpapers; }
    QVariantList displays() const { return m_displays; }
    QString appliedName() const { return m_appliedName; }
    Q_INVOKABLE void refresh(const QString &search = {});
    Q_INVOKABLE void releaseLibrary();
    Q_INVOKABLE void apply(const QString &wallpaperId, const QString &displayId);
    Q_INVOKABLE void stopAll();
    Q_INVOKABLE void resumeAll();
    Q_INVOKABLE void startProvider();
    Q_INVOKABLE void stopProvider();
signals:
    void changed();
private:
    using Reply = std::function<void(const QJsonObject &)>;
    QString executable();
    QString managedControl() const;
    void runManaged(const QString &action);
    QString m_cachedExecutable;
    QString m_cachedDaemonProcExe;
    QString m_cachedDaemonTarget;
    void run(const QStringList &arguments, Reply reply);
    void fail(const QString &message);
    void finish();
    void clearReleasedLibrary();
    bool m_releaseLibraryPending = false;
    QProcess m_process;
    QTimer m_timer;
    Reply m_reply;
    QByteArray m_output;
    bool m_busy = false;
    bool m_available = false;
    QString m_error;
    QString m_appliedName;
    QVariantList m_wallpapers;
    QVariantList m_displays;
};

class SettingsWallpaperController final : public QObject
{
    Q_OBJECT
    Q_PROPERTY(AnimatedWallpaperController *animatedEngine READ animatedEngine CONSTANT)
    Q_PROPERTY(QString configuredSource READ configuredSource NOTIFY snapshotChanged)
    Q_PROPERTY(QString configuredId READ configuredId NOTIFY snapshotChanged)
    Q_PROPERTY(QString configuredFit READ configuredFit NOTIFY snapshotChanged)
    Q_PROPERTY(QString effectiveSource READ effectiveSource NOTIFY snapshotChanged)
    Q_PROPERTY(QUrl effectivePreviewUrl READ effectivePreviewUrl NOTIFY snapshotChanged)
    Q_PROPERTY(QString effectiveId READ effectiveId NOTIFY snapshotChanged)
    Q_PROPERTY(QString effectiveFit READ effectiveFit NOTIFY snapshotChanged)
    Q_PROPERTY(QString selectionFit READ selectionFit NOTIFY snapshotChanged)
    Q_PROPERTY(QString currentDisplayName READ currentDisplayName NOTIFY snapshotChanged)
    Q_PROPERTY(QString stateName READ stateName NOTIFY snapshotChanged)
    Q_PROPERTY(QString fallbackReason READ fallbackReason NOTIFY snapshotChanged)
    Q_PROPERTY(QString errorMessage READ errorMessage NOTIFY errorChanged)
    Q_PROPERTY(QString errorCode READ errorCode NOTIFY errorChanged)
    Q_PROPERTY(qulonglong generation READ generation NOTIFY snapshotChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(QString pendingAction READ pendingAction NOTIFY busyChanged)
    Q_PROPERTY(QVariantList wallpapers READ wallpapers NOTIFY snapshotChanged)
    Q_PROPERTY(QVariantList dynamicWallpapers READ dynamicWallpapers NOTIFY snapshotChanged)
    Q_PROPERTY(QVariantList userWallpapers READ userWallpapers NOTIFY snapshotChanged)
    Q_PROPERTY(QVariantList landscapeWallpapers READ landscapeWallpapers NOTIFY snapshotChanged)

public:
    explicit SettingsWallpaperController(QString endpoint = {}, QObject *parent = nullptr);

    AnimatedWallpaperController *animatedEngine();
    QString endpoint() const { return m_endpoint; }
    QString configuredSource() const { return m_configuredSource; }
    QString configuredId() const { return m_configuredId; }
    QString configuredFit() const { return m_configuredFit; }
    QString effectiveSource() const { return m_effectiveSource; }
    QUrl effectivePreviewUrl() const { return m_effectivePreviewUrl; }
    QString effectiveId() const { return m_effectiveId; }
    QString effectiveFit() const { return m_effectiveFit; }
    QString selectionFit() const;
    QString currentDisplayName() const { return m_currentDisplayName; }
    QString stateName() const { return m_stateName; }
    QString fallbackReason() const { return m_fallbackReason; }
    QString errorMessage() const { return m_errorMessage; }
    QString errorCode() const { return m_errorCode; }
    quint64 generation() const { return m_generation; }
    bool busy() const { return m_busy; }
    QString pendingAction() const { return m_pendingAction; }
    QVariantList wallpapers() const { return m_wallpapers; }
    QVariantList dynamicWallpapers() const { return m_dynamicWallpapers; }
    QVariantList userWallpapers() const { return m_userWallpapers; }
    QVariantList landscapeWallpapers() const { return m_landscapeWallpapers; }

    Q_INVOKABLE void refresh();
    Q_INVOKABLE void refreshLibrary();
    Q_INVOKABLE void setSource(const QString &source,
                               const QString &fit = QStringLiteral("cover"));
    Q_INVOKABLE void selectWallpaper(const QString &logicalId,
                                     const QString &fit = QStringLiteral("cover"));
    Q_INVOKABLE void importWallpaper(const QString &path,
                                     const QString &fit = QStringLiteral("cover"));
    Q_INVOKABLE void importAndSelectWallpaper(const QString &path,
                                              const QString &displayName,
                                              const QString &fit = QStringLiteral("cover"));
    Q_INVOKABLE void addUserWallpaper(const QString &path,
                                      const QString &displayName);
    Q_INVOKABLE void removeUserWallpaper(const QString &logicalId);
    Q_INVOKABLE void reset();
    Q_INVOKABLE void loadDefault();

signals:
    void snapshotChanged();
    void errorChanged();
    void busyChanged();

private:
    static QString defaultEndpoint();
    void startRequest(const QString &action, const QJsonObject &argument);
    void handleConnected(quint64 requestId, const QJsonObject &argument);
    void handleReadyRead(quint64 requestId);
    void finishResponse(quint64 requestId, const QByteArray &payload);
    void finishError(quint64 requestId, const QString &code, const QString &message);
    bool applyResponse(const QByteArray &payload);
    void setBusy(bool busy, const QString &action = {});
    static bool isSupportedFit(const QString &fit);

    QPointer<AnimatedWallpaperController> m_animatedEngine;
    bool m_animatedEngineResolved = false;
    QString m_endpoint;
    QString m_configuredSource;
    QString m_configuredId;
    QString m_configuredFit;
    QString m_effectiveSource;
    QUrl m_effectivePreviewUrl;
    QString m_effectiveId;
    QString m_effectiveFit;
    QString m_currentDisplayName;
    QString m_stateName;
    QString m_fallbackReason;
    QString m_errorCode;
    QString m_errorMessage;
    quint64 m_generation = 0;
    QPointer<class QLocalSocket> m_socket;
    class QTimer *m_timeout = nullptr;
    QByteArray m_readBuffer;
    quint64 m_requestId = 0;
    QString m_pendingAction;
    QVariantList m_wallpapers;
    QVariantList m_dynamicWallpapers;
    QVariantList m_userWallpapers;
    QVariantList m_landscapeWallpapers;
    bool m_busy = false;
};
