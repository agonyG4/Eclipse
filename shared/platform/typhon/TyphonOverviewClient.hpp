#pragma once

#include <QObject>
#include <QPoint>
#include <QRect>
#include <QString>
#include <QVector>

#include <cstdint>
#include <memory>

class TyphonSharedConnection;

#if ASTREA_HAVE_TYPHON_PROTOCOL
struct astrea_overview_v1;
struct wl_registry;
#endif

struct TyphonOverviewSpace {
    quint32 workspace = 0;
    // The user's name for the desktop; empty for the default.
    QString name;
    QRect rect;
    bool active = false;
    bool highlighted = false;
    bool isNew = false;
    // A fullscreen Space; name is then its window's toplevel identifier.
    bool fullscreen = false;
    bool lifted = false;
};

struct TyphonOverviewWindow {
    QString identifier;
    QRect rect;
    bool highlighted = false;
    // Where the window sits on its desktop, output-local.
    QRect source;
};

// One of Typhon's overview springs (astrea_overview_v1.track). sample()
// reproduces Typhon's value at a CLOCK_MONOTONIC time, so shell chrome moves
// with the windows frame for frame.
struct TyphonOverviewTrack {
    double start = 0.0;
    double target = 0.0;
    double velocity = 0.0;
    quint64 startedAtNs = 0;
    double stiffness = 0.0;
    double damping = 0.0;
    double displacementEpsilon = 0.0;
    double velocityEpsilon = 0.0;

    struct Sample {
        double value = 0.0;
        bool settled = true;
    };
    Sample sample(quint64 atNs) const;
};

// One committed astrea_overview_v1 batch. Rectangles are output-local.
struct TyphonOverviewState {
    enum class Mode { None = 0, Workspaces = 1, Application = 2 };
    enum class Phase { Hidden = 0, Opening = 1, Closing = 2 };
    enum class Style { None = 0, Fade = 1, Motion = 2 };

    Mode mode = Mode::None;
    Style style = Style::Fade;
    Phase phase = Phase::Hidden;
    TyphonOverviewTrack open;
    TyphonOverviewTrack bar;
    int durationMs = 0;
    QRect output;
    bool barExpanded = false;
    int barDurationMs = 0;
    int barHeight = 0;
    QVector<TyphonOverviewSpace> spaces;
    QVector<TyphonOverviewWindow> windows;
};

// Observes Typhon's workspace overview (Mission Control / App Exposé) over
// the authenticated shell connection. Typhon animates the windows; this
// client only reports the geometry the shell draws its chrome from.
class TyphonOverviewClient final : public QObject {
    Q_OBJECT

public:
    explicit TyphonOverviewClient(TyphonSharedConnection *sharedConnection,
                                  QObject *parent = nullptr);
    ~TyphonOverviewClient() override;

    void start();
    void stop();

    const TyphonOverviewState &state() const { return m_state; }
    bool available() const;
    bool toggle(TyphonOverviewState::Mode mode);
    bool rename(quint32 workspace, const QString &name);

signals:
    void stateChanged(TyphonOverviewState state);
    // Secondary click on a desktop card, at an output-local position.
    void menuRequested(quint32 workspace, QPoint position);

private:
#if ASTREA_HAVE_TYPHON_PROTOCOL
    friend struct TyphonOverviewCallbacks;
    void destroyProtocolObjects();
#endif
    struct Private;

    void beginGeneration(std::uint64_t generation);
    void clearGeneration(std::uint64_t generation);
    void commit();

    std::unique_ptr<Private> m_private;
    TyphonSharedConnection *m_sharedConnection = nullptr;
    TyphonOverviewState m_state;
    TyphonOverviewState m_pending;
    std::uint64_t m_generation = 0;
    bool m_started = false;
};

Q_DECLARE_METATYPE(TyphonOverviewState)
