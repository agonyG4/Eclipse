#pragma once

#include <QObject>
#include <QPair>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QVariantList>

class QProcess;

namespace Astrea::System {

// Quick display controls shared by the menu bar and Settings:
//  - Brightness of external monitors over DDC/CI (VCP 0x10) through ddcutil.
//  - Typhon's adaptive sync (VRR) policy through `astreactl --json vrr`.
//
// Both tools are external commands. Only one ddcutil write runs at a time;
// values requested while it runs collapse into the latest one, so dragging a
// slider never queues a backlog of slow I2C transactions.
class DisplayControlService final : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool brightnessAvailable READ brightnessAvailable NOTIFY brightnessChanged)
    Q_PROPERTY(bool brightnessReady READ brightnessReady NOTIFY brightnessChanged)
    Q_PROPERTY(int brightness READ brightness NOTIFY brightnessChanged)
    Q_PROPERTY(QString brightnessConnector READ brightnessConnector NOTIFY brightnessChanged)
    Q_PROPERTY(QString brightnessError READ brightnessError NOTIFY brightnessChanged)
    Q_PROPERTY(QStringList brightnessConnectors READ brightnessConnectors NOTIFY brightnessChanged)
    Q_PROPERTY(QString targetConnector READ targetConnector WRITE setTargetConnector NOTIFY targetConnectorChanged)
    Q_PROPERTY(bool vrrAvailable READ vrrAvailable NOTIFY vrrChanged)
    Q_PROPERTY(QString vrrPolicy READ vrrPolicy NOTIFY vrrChanged)
    Q_PROPERTY(bool vrrEnabled READ vrrEnabled NOTIFY vrrChanged)
    Q_PROPERTY(bool vrrBusy READ vrrBusy NOTIFY vrrChanged)
    Q_PROPERTY(QString vrrError READ vrrError NOTIFY vrrChanged)

public:
    struct Monitor {
        int bus = -1;
        QString connector; // Typhon/DRM output name, e.g. "DP-1"
    };

    explicit DisplayControlService(QObject *parent = nullptr);
    ~DisplayControlService() override;

    bool brightnessAvailable() const { return m_brightnessAvailable; }
    bool brightnessReady() const { return m_brightnessReady; }
    int brightness() const { return m_brightness; }
    QString brightnessConnector() const;
    QString brightnessError() const { return m_brightnessError; }
    QStringList brightnessConnectors() const;
    QString targetConnector() const { return m_targetConnector; }
    void setTargetConnector(const QString &connector);

    bool vrrAvailable() const { return m_vrrAvailable; }
    QString vrrPolicy() const { return m_vrrPolicy; }
    bool vrrEnabled() const { return m_vrrAvailable && m_vrrPolicy != QStringLiteral("off"); }
    bool vrrBusy() const { return m_vrrProcess != nullptr; }
    QString vrrError() const { return m_vrrError; }

    // Re-reads both controls. Cheap to call whenever a control surface opens.
    Q_INVOKABLE void refresh();
    Q_INVOKABLE void refreshBrightness();
    Q_INVOKABLE void refreshVrr();
    Q_INVOKABLE void setBrightness(int percent);
    Q_INVOKABLE void adjustBrightness(int delta);
    Q_INVOKABLE void setVrrPolicy(const QString &policy);
    // On restores the last policy that was not off (auto when none was seen).
    Q_INVOKABLE void setVrrEnabled(bool enabled);

    // Parsers, public for tests.
    static QList<Monitor> parseDetect(const QString &output);
    // "VCP 10 C <current> <max>" -> {current, max}; {-1, -1} when invalid.
    static QPair<int, int> parseVcp(const QString &output);
    static QString normalizedVrrPolicy(const QString &policy);

signals:
    void brightnessChanged();
    void targetConnectorChanged();
    void vrrChanged();

private:
    const Monitor *targetMonitor() const;
    void startDetect();
    void startRead();
    void startWrite(int percent);
    void finishWrite();
    void setBrightnessError(const QString &message);
    void startVrr(const QStringList &arguments);
    void applyVrrSnapshot(const QByteArray &json);
    void setVrrError(const QString &message);

    QString m_ddcutil;
    QString m_astreactl;

    QList<Monitor> m_monitors;
    bool m_detected = false;
    QString m_targetConnector;
    bool m_brightnessAvailable = false;
    bool m_brightnessReady = false;
    int m_brightness = 0;
    int m_maximum = 100;
    QString m_brightnessError;
    QPointer<QProcess> m_detectProcess;
    QPointer<QProcess> m_readProcess;
    QPointer<QProcess> m_writeProcess;
    int m_pendingWrite = -1;
    bool m_readAfterDetect = false;

    bool m_vrrAvailable = false;
    QString m_vrrPolicy = QStringLiteral("auto");
    QString m_lastOnPolicy = QStringLiteral("auto");
    QString m_vrrError;
    QPointer<QProcess> m_vrrProcess;
    QStringList m_pendingVrr;
};

} // namespace Astrea::System
