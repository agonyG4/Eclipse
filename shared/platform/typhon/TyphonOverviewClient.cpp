#include "platform/typhon/TyphonOverviewClient.hpp"

#include "platform/typhon/TyphonSharedConnection.hpp"

#if ASTREA_HAVE_TYPHON_PROTOCOL
#include "astrea-overview-v1-client-protocol.h"

#include <wayland-client-core.h>
#endif

#include <algorithm>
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
    static void state(void *data, astrea_overview_v1 *, uint32_t mode, uint32_t phase,
                      uint32_t durationMs, int32_t x, int32_t y, int32_t width, int32_t height)
    {
        auto *client = static_cast<TyphonOverviewClient *>(data);
        auto &pending = client->m_pending;
        pending.mode = mode <= 2 ? static_cast<TyphonOverviewState::Mode>(mode)
                                 : TyphonOverviewState::Mode::None;
        pending.phase = phase <= 2 ? static_cast<TyphonOverviewState::Phase>(phase)
                                   : TyphonOverviewState::Phase::Hidden;
        pending.durationMs = static_cast<int>(std::min<uint32_t>(durationMs, 5000));
        pending.output = QRect(x, y, width, height);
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
        pending.spaces.append(space);
    }

    static void window(void *data, astrea_overview_v1 *, const char *identifier, int32_t x,
                       int32_t y, int32_t width, int32_t height, uint32_t flags)
    {
        auto &pending = static_cast<TyphonOverviewClient *>(data)->m_pending;
        TyphonOverviewWindow window;
        window.identifier = QString::fromUtf8(identifier ? identifier : "");
        window.rect = QRect(x, y, width, height);
        window.highlighted = (flags & ASTREA_OVERVIEW_V1_WINDOW_FLAGS_HIGHLIGHTED) != 0;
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
