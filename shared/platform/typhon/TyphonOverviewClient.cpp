#include "platform/typhon/TyphonOverviewClient.hpp"

#include "platform/typhon/TyphonSharedConnection.hpp"

#if ASTREA_HAVE_TYPHON_PROTOCOL
#include "astrea-overview-v1-client-protocol.h"

#include <wayland-client-core.h>
#endif

#include <algorithm>
#include <cmath>
#include <cstring>

struct TyphonOverviewClient::Private {
#if ASTREA_HAVE_TYPHON_PROTOCOL
    wl_registry *registry = nullptr;
    astrea_overview_manager_v1 *manager = nullptr;
    astrea_overview_v1 *overview = nullptr;
#endif
};

#if ASTREA_HAVE_TYPHON_PROTOCOL
struct TyphonOverviewCallbacks {
    static void state(void *data, astrea_overview_v1 *, uint32_t mode, uint32_t style,
                      uint32_t phase, uint32_t durationMs, int32_t x, int32_t y, int32_t width,
                      int32_t height)
    {
        auto *client = static_cast<TyphonOverviewClient *>(data);
        auto &pending = client->m_pending;
        pending.mode = mode <= 2 ? static_cast<TyphonOverviewState::Mode>(mode)
                                 : TyphonOverviewState::Mode::None;
        pending.style = style <= 2 ? static_cast<TyphonOverviewState::Style>(style)
                                   : TyphonOverviewState::Style::Fade;
        pending.phase = phase <= 2 ? static_cast<TyphonOverviewState::Phase>(phase)
                                   : TyphonOverviewState::Phase::Hidden;
        pending.durationMs = static_cast<int>(std::min<uint32_t>(durationMs, 5000));
        pending.output = QRect(x, y, width, height);
    }

    static void track(void *data, astrea_overview_v1 *, uint32_t which, int32_t start,
                      int32_t target, int32_t velocity, uint32_t startedAtHi,
                      uint32_t startedAtLo, uint32_t stiffness, uint32_t damping,
                      uint32_t displacementEpsilon, uint32_t velocityEpsilon)
    {
        auto &pending = static_cast<TyphonOverviewClient *>(data)->m_pending;
        TyphonOverviewTrack track;
        track.start = start / 1e6;
        track.target = target / 1e6;
        track.velocity = velocity / 1e6;
        track.startedAtNs = (quint64(startedAtHi) << 32) | startedAtLo;
        track.stiffness = stiffness / 1e3;
        track.damping = damping / 1e3;
        track.displacementEpsilon = displacementEpsilon / 1e6;
        track.velocityEpsilon = velocityEpsilon / 1e6;
        if (which == ASTREA_OVERVIEW_V1_TRACK_OPEN)
            pending.open = track;
        else if (which == ASTREA_OVERVIEW_V1_TRACK_BAR)
            pending.bar = track;
    }

    static void bar(void *data, astrea_overview_v1 *, uint32_t expanded, uint32_t durationMs,
                    int32_t height)
    {
        auto &pending = static_cast<TyphonOverviewClient *>(data)->m_pending;
        pending.barExpanded = expanded != 0;
        pending.barDurationMs = static_cast<int>(std::min<uint32_t>(durationMs, 5000));
        pending.barHeight = height;
    }

    static void space(void *data, astrea_overview_v1 *, uint32_t workspace, const char *name,
                      int32_t x, int32_t y, int32_t width, int32_t height, uint32_t flags)
    {
        auto &pending = static_cast<TyphonOverviewClient *>(data)->m_pending;
        TyphonOverviewSpace space;
        space.workspace = workspace;
        space.name = QString::fromUtf8(name ? name : "");
        space.rect = QRect(x, y, width, height);
        space.active = (flags & ASTREA_OVERVIEW_V1_SPACE_FLAGS_ACTIVE) != 0;
        space.highlighted = (flags & ASTREA_OVERVIEW_V1_SPACE_FLAGS_HIGHLIGHTED) != 0;
        space.isNew = (flags & ASTREA_OVERVIEW_V1_SPACE_FLAGS_NEW) != 0;
        space.fullscreen = (flags & ASTREA_OVERVIEW_V1_SPACE_FLAGS_FULLSCREEN) != 0;
        space.lifted = (flags & ASTREA_OVERVIEW_V1_SPACE_FLAGS_LIFTED) != 0;
        pending.spaces.append(space);
    }

    static void window(void *data, astrea_overview_v1 *, const char *identifier, int32_t x,
                       int32_t y, int32_t width, int32_t height, uint32_t flags,
                       int32_t sourceX, int32_t sourceY, int32_t sourceWidth,
                       int32_t sourceHeight)
    {
        auto &pending = static_cast<TyphonOverviewClient *>(data)->m_pending;
        TyphonOverviewWindow window;
        window.identifier = QString::fromUtf8(identifier ? identifier : "");
        window.rect = QRect(x, y, width, height);
        window.highlighted = (flags & ASTREA_OVERVIEW_V1_WINDOW_FLAGS_HIGHLIGHTED) != 0;
        window.source = QRect(sourceX, sourceY, sourceWidth, sourceHeight);
        pending.windows.append(window);
    }

    static void menu(void *data, astrea_overview_v1 *, uint32_t workspace, int32_t x, int32_t y)
    {
        emit static_cast<TyphonOverviewClient *>(data)->menuRequested(workspace, QPoint(x, y));
    }

    static void done(void *data, astrea_overview_v1 *)
    {
        static_cast<TyphonOverviewClient *>(data)->commit();
    }

    static void registryGlobal(void *data, wl_registry *registry, uint32_t name,
                               const char *interface, uint32_t version)
    {
        auto *client = static_cast<TyphonOverviewClient *>(data);
        if (std::strcmp(interface, astrea_overview_manager_v1_interface.name) != 0
            || client->m_private->manager)
            return;
        client->m_private->manager = static_cast<astrea_overview_manager_v1 *>(wl_registry_bind(
            registry, name, &astrea_overview_manager_v1_interface, std::min(version, 1u)));
        client->m_private->overview =
            astrea_overview_manager_v1_get_overview(client->m_private->manager);
        astrea_overview_v1_add_listener(client->m_private->overview, &kOverviewListener, client);
    }

    static void registryGlobalRemove(void *, wl_registry *, uint32_t) {}

    static const astrea_overview_v1_listener kOverviewListener;
    static const wl_registry_listener kRegistryListener;
};

const astrea_overview_v1_listener TyphonOverviewCallbacks::kOverviewListener{
    &TyphonOverviewCallbacks::state,
    &TyphonOverviewCallbacks::track,
    &TyphonOverviewCallbacks::bar,
    &TyphonOverviewCallbacks::space,
    &TyphonOverviewCallbacks::window,
    &TyphonOverviewCallbacks::menu,
    &TyphonOverviewCallbacks::done,
};

const wl_registry_listener TyphonOverviewCallbacks::kRegistryListener{
    &TyphonOverviewCallbacks::registryGlobal,
    &TyphonOverviewCallbacks::registryGlobalRemove,
};
#endif

// Port of Typhon's spring_scalar and sample_slide_motion
// (presentation_animation/curve.rs, workspace_presentation.rs).
TyphonOverviewTrack::Sample TyphonOverviewTrack::sample(quint64 atNs) const
{
    if (stiffness <= 0.0 || damping <= 0.0)
        return {std::clamp(target, 0.0, 1.0), true};
    const double elapsed =
        atNs > startedAtNs ? double(atNs - startedAtNs) / 1e9 : 0.0;
    const double displacement0 = start - target;
    const double alpha = damping / 2.0;
    const double discriminant = alpha * alpha - stiffness;
    double displacement = 0.0;
    double speed = 0.0;
    if (discriminant < -1e-12) {
        const double omega = std::sqrt(-discriminant);
        const double a = displacement0;
        const double b = (velocity + alpha * displacement0) / omega;
        const double decay = std::exp(-alpha * elapsed);
        const double base = a * std::cos(omega * elapsed) + b * std::sin(omega * elapsed);
        const double derivative = -a * omega * std::sin(omega * elapsed)
                                  + b * omega * std::cos(omega * elapsed);
        displacement = decay * base;
        speed = decay * (derivative - alpha * base);
    } else if (std::abs(discriminant) <= 1e-12) {
        const double b = velocity + alpha * displacement0;
        const double decay = std::exp(-alpha * elapsed);
        const double base = displacement0 + b * elapsed;
        displacement = decay * base;
        speed = decay * (b - alpha * base);
    } else {
        const double root = std::sqrt(discriminant);
        const double r1 = -alpha + root;
        const double r2 = -alpha - root;
        const double c1 = (velocity - r2 * displacement0) / (r1 - r2);
        const double c2 = displacement0 - c1;
        const double first = c1 * std::exp(r1 * elapsed);
        const double second = c2 * std::exp(r2 * elapsed);
        displacement = first + second;
        speed = r1 * first + r2 * second;
    }
    const double position = target + displacement;
    const bool settled = std::abs(displacement) <= displacementEpsilon
                         && std::abs(speed) <= velocityEpsilon;
    const bool crossed = target > start   ? position >= target
                         : target < start ? position <= target
                                          : true;
    if (settled || crossed)
        return {std::clamp(target, 0.0, 1.0), true};
    return {std::clamp(position, 0.0, 1.0), false};
}

TyphonOverviewClient::TyphonOverviewClient(TyphonSharedConnection *sharedConnection,
                                           QObject *parent)
    : QObject(parent), m_private(std::make_unique<Private>()), m_sharedConnection(sharedConnection)
{
    qRegisterMetaType<TyphonOverviewState>();
    if (!m_sharedConnection)
        return;
    connect(m_sharedConnection, &TyphonSharedConnection::ready, this,
            [this](std::uint64_t generation) { beginGeneration(generation); });
    connect(m_sharedConnection, &TyphonSharedConnection::disconnected, this,
            [this](std::uint64_t generation) { clearGeneration(generation); });
}

TyphonOverviewClient::~TyphonOverviewClient()
{
    stop();
}

void TyphonOverviewClient::start()
{
    if (m_started)
        return;
    m_started = true;
    if (m_sharedConnection && m_sharedConnection->isReady())
        beginGeneration(m_sharedConnection->connectionGeneration());
}

void TyphonOverviewClient::stop()
{
    if (!m_started)
        return;
    m_started = false;
#if ASTREA_HAVE_TYPHON_PROTOCOL
    destroyProtocolObjects();
#endif
    clearGeneration(m_generation);
}

bool TyphonOverviewClient::available() const
{
#if ASTREA_HAVE_TYPHON_PROTOCOL
    return m_started && m_private->overview;
#else
    return false;
#endif
}

bool TyphonOverviewClient::toggle(TyphonOverviewState::Mode mode)
{
#if ASTREA_HAVE_TYPHON_PROTOCOL
    if (!available())
        return false;
    astrea_overview_v1_toggle(m_private->overview, static_cast<uint32_t>(mode));
    return m_sharedConnection->flush();
#else
    Q_UNUSED(mode)
    return false;
#endif
}

bool TyphonOverviewClient::rename(quint32 workspace, const QString &name)
{
#if ASTREA_HAVE_TYPHON_PROTOCOL
    if (!available())
        return false;
    astrea_overview_v1_rename(m_private->overview, workspace, name.toUtf8().constData());
    return m_sharedConnection->flush();
#else
    Q_UNUSED(workspace)
    Q_UNUSED(name)
    return false;
#endif
}

void TyphonOverviewClient::beginGeneration(std::uint64_t generation)
{
    if (!m_started || generation == 0)
        return;
#if ASTREA_HAVE_TYPHON_PROTOCOL
    destroyProtocolObjects();
#endif
    clearGeneration(m_generation);
    m_generation = generation;
#if ASTREA_HAVE_TYPHON_PROTOCOL
    if (!m_sharedConnection->nativeDisplay())
        return;
    m_private->registry = wl_display_get_registry(m_sharedConnection->nativeDisplay());
    wl_registry_add_listener(m_private->registry, &TyphonOverviewCallbacks::kRegistryListener,
                             this);
    m_sharedConnection->flush();
#endif
}

void TyphonOverviewClient::clearGeneration(std::uint64_t generation)
{
    if (generation == 0 || generation != m_generation)
        return;
#if ASTREA_HAVE_TYPHON_PROTOCOL
    // The display is gone with its generation; the proxies died with it.
    m_private->overview = nullptr;
    m_private->manager = nullptr;
    m_private->registry = nullptr;
#endif
    m_pending = {};
    if (m_state.phase != TyphonOverviewState::Phase::Hidden) {
        m_state = {};
        emit stateChanged(m_state);
    }
}

#if ASTREA_HAVE_TYPHON_PROTOCOL
void TyphonOverviewClient::destroyProtocolObjects()
{
    if (m_private->overview)
        astrea_overview_v1_destroy(m_private->overview);
    if (m_private->manager)
        astrea_overview_manager_v1_destroy(m_private->manager);
    if (m_private->registry)
        wl_registry_destroy(m_private->registry);
    m_private->overview = nullptr;
    m_private->manager = nullptr;
    m_private->registry = nullptr;
}
#endif

void TyphonOverviewClient::commit()
{
    m_state = m_pending;
    m_pending = {};
    emit stateChanged(m_state);
}
