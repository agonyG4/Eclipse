#pragma once

#include "platform/typhon/TyphonOverviewClient.hpp"
#include "platform/typhon/TyphonProtocolTypes.hpp"

#include <QHash>
#include <QObject>
#include <QRect>
#include <QString>
#include <QVariantList>

class AppIdentityResolver;

// Shell side of Mission Control and App Exposé. Typhon moves the live
// windows and owns input; this controller turns its published geometry into
// the chrome the overview surfaces draw: desktop names and thumbnails, the
// highlighted window's frame and title, and the backdrop.
class OverviewController final : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool surfaceVisible READ surfaceVisible NOTIFY surfaceVisibleChanged)
    Q_PROPERTY(bool closing READ closing NOTIFY stateChanged)
    Q_PROPERTY(bool application READ application NOTIFY stateChanged)
    Q_PROPERTY(int durationMs READ durationMs NOTIFY stateChanged)
    Q_PROPERTY(QRect output READ output NOTIFY stateChanged)
    Q_PROPERTY(bool barExpanded READ barExpanded NOTIFY stateChanged)
    Q_PROPERTY(int barDurationMs READ barDurationMs NOTIFY stateChanged)
    Q_PROPERTY(int barHeight READ barHeight NOTIFY stateChanged)
    Q_PROPERTY(QVariantList spaces READ spaces NOTIFY stateChanged)
    Q_PROPERTY(QVariantList windows READ windows NOTIFY stateChanged)
    Q_PROPERTY(QString wallpaperSource READ wallpaperSource NOTIFY wallpaperSourceChanged)

public:
    explicit OverviewController(TyphonOverviewClient *client,
                                AppIdentityResolver *identityResolver,
                                QObject *parent = nullptr);

    bool surfaceVisible() const { return m_surfaceVisible; }
    bool closing() const;
    bool application() const;
    int durationMs() const { return m_state.durationMs; }
    QRect output() const { return m_state.output; }
    bool barExpanded() const { return m_state.barExpanded; }
    int barDurationMs() const { return m_state.barDurationMs; }
    int barHeight() const { return m_state.barHeight; }
    QVariantList spaces() const { return m_spaces; }
    QVariantList windows() const { return m_windows; }
    QString wallpaperSource() const { return m_wallpaperSource; }

    void setWallpaperSource(const QString &source);
    void setToplevels(const Astrea::Typhon::Snapshot &snapshot);
    // Applies one Typhon batch; public for tests.
    void applyState(const TyphonOverviewState &state);

    Q_INVOKABLE bool toggleWorkspaces();
    Q_INVOKABLE bool toggleApplication();

signals:
    void surfaceVisibleChanged();
    void stateChanged();
    void wallpaperSourceChanged();

private:
    struct WindowInfo {
        QString title;
        QString appName;
        QString iconName;
        QString iconPath;
    };

    void rebuildWindows();
    WindowInfo windowInfo(const QString &identifier);

    TyphonOverviewClient *m_client = nullptr;
    AppIdentityResolver *m_identityResolver = nullptr;
    TyphonOverviewState m_state;
    QVariantList m_spaces;
    QVariantList m_windows;
    QString m_wallpaperSource;
    bool m_surfaceVisible = false;
    QHash<QString, Astrea::Typhon::Toplevel> m_toplevels;
    QHash<QString, WindowInfo> m_windowInfo;
};
