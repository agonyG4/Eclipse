#pragma once

#include <QPointer>
#include <QSet>

#include "platform/typhon/TyphonOverviewClient.hpp"
#include "platform/typhon/TyphonProtocolTypes.hpp"

#include <QHash>
#include <QObject>
#include <QPoint>
#include <QRect>
#include <QString>
#include <QVariantList>

class AppIdentityResolver;
class DockWindowPreviewService;
namespace Astrea::Shell { class ContextMenuController; }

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
    // workspace.overview effect: "none", "fade" or "motion". With motion the
    // surfaces sample Typhon's springs every frame (sampleOpen/sampleBar).
    Q_PROPERTY(QString style READ style NOTIFY stateChanged)
    Q_PROPERTY(QRect output READ output NOTIFY stateChanged)
    Q_PROPERTY(bool barExpanded READ barExpanded NOTIFY stateChanged)
    Q_PROPERTY(int barDurationMs READ barDurationMs NOTIFY stateChanged)
    Q_PROPERTY(int barHeight READ barHeight NOTIFY stateChanged)
    Q_PROPERTY(QVariantList spaces READ spaces NOTIFY stateChanged)
    Q_PROPERTY(QVariantList windows READ windows NOTIFY stateChanged)
    Q_PROPERTY(QString wallpaperSource READ wallpaperSource NOTIFY wallpaperSourceChanged)
    // The desktop menu opened by a secondary click on a card.
    Q_PROPERTY(bool menuVisible READ menuVisible NOTIFY menuChanged)
    Q_PROPERTY(bool menuEditing READ menuEditing NOTIFY menuChanged)
    Q_PROPERTY(int menuWorkspace READ menuWorkspace NOTIFY menuChanged)
    Q_PROPERTY(QPoint menuPosition READ menuPosition NOTIFY menuChanged)
    Q_PROPERTY(QString menuName READ menuName NOTIFY menuChanged)
    Q_PROPERTY(QRect menuCard READ menuCard NOTIFY menuChanged)
    // The shown desktop's windows at their place on it, drawn as captures in
    // its Spaces card; kept while the overview closes.
    Q_PROPERTY(QVariantList cardWindows READ cardWindows NOTIFY cardWindowsChanged)

public:
    explicit OverviewController(TyphonOverviewClient *client,
                                AppIdentityResolver *identityResolver,
                                QObject *parent = nullptr);

    bool surfaceVisible() const { return m_surfaceVisible; }
    bool closing() const;
    bool application() const;
    int durationMs() const { return m_state.durationMs; }
    QString style() const;
    QRect output() const { return m_state.output; }
    bool barExpanded() const { return m_state.barExpanded; }
    int barDurationMs() const { return m_state.barDurationMs; }
    int barHeight() const { return m_state.barHeight; }
    QVariantList spaces() const { return m_spaces; }
    QVariantList windows() const { return m_windows; }
    QVariantList cardWindows() const { return m_cardWindows; }
    QString wallpaperSource() const { return m_wallpaperSource; }
    bool menuVisible() const { return m_menuWorkspace != 0; }
    bool menuEditing() const { return m_menuEditing; }
    int menuWorkspace() const { return static_cast<int>(m_menuWorkspace); }
    QPoint menuPosition() const { return m_menuPosition; }
    QString menuName() const;
    QRect menuCard() const;

    void setWallpaperSource(const QString &source);
    void setPreviewService(DockWindowPreviewService *service);
    void setToplevels(const Astrea::Typhon::Snapshot &snapshot);
    // Applies one Typhon batch; public for tests.
    void applyState(const TyphonOverviewState &state);
    // Public for tests.
    void openMenu(quint32 workspace, QPoint position);
    bool presentContextMenu(Astrea::Shell::ContextMenuController *menu, const QString &outputKey);

    // [value, settled] of Typhon's open/bar track, leadMs after now: a frame
    // drawn now reaches the screen about one refresh later, when Typhon
    // presents the windows sampled for that same instant.
    Q_INVOKABLE QVariantList sampleOpen(qreal leadMs) const;
    Q_INVOKABLE QVariantList sampleBar(qreal leadMs) const;
    static quint64 monotonicNowNs();

    Q_INVOKABLE bool toggleWorkspaces();
    Q_INVOKABLE bool toggleApplication();
    // Renames the menu's desktop; an empty name restores the default.
    Q_INVOKABLE bool renameMenuWorkspace(const QString &name);
    Q_INVOKABLE void closeMenu();

signals:
    void surfaceVisibleChanged();
    void stateChanged();
    void wallpaperSourceChanged();
    void menuChanged();
    void menuOpened();
    void cardWindowsChanged();

private:
    struct WindowInfo {
        QString title;
        QString appName;
        QString iconName;
        QString iconPath;
    };

    void rebuildWindows();
    void rebuildCardWindows();
    const TyphonOverviewSpace *space(quint32 workspace) const;
    WindowInfo windowInfo(const QString &identifier);
    QString defaultDesktopName(quint32 workspace) const;

    TyphonOverviewClient *m_client = nullptr;
    AppIdentityResolver *m_identityResolver = nullptr;
    TyphonOverviewState m_state;
    QVariantList m_spaces;
    QVariantList m_windows;
    QVariantList m_cardWindows;
    QPointer<DockWindowPreviewService> m_previewService;
    // Windows captured since the overview opened; each opening recaptures.
    QSet<QString> m_capturedWindows;
    QString m_wallpaperSource;
    bool m_surfaceVisible = false;
    quint32 m_menuWorkspace = 0;
    bool m_menuEditing = false;
    QPoint m_menuPosition;
    QHash<QString, Astrea::Typhon::Toplevel> m_toplevels;
    QHash<QString, WindowInfo> m_windowInfo;
};
