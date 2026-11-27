#include "app/AstreaShellApplication.hpp"

#include <QGuiApplication>
#include <QSurfaceFormat>
#include <QDebug>

#if defined(__GLIBC__)
#include <malloc.h>
#endif
#if defined(__linux__)
#include <sys/prctl.h>
#endif

int main(int argc, char **argv)
{
    // Opt-in, process-local allocator experiments; never alter host sysctls.
#if defined(__GLIBC__)
    bool arenasOk = false;
    const int arenas = qEnvironmentVariableIntValue("ASTREA_SHELL_MALLOC_ARENAS", &arenasOk);
    if (arenasOk && arenas > 0 && !mallopt(M_ARENA_MAX, arenas))
        qWarning("Could not set Astrea shell malloc arena limit");
#endif
#if defined(__linux__) && defined(PR_SET_THP_DISABLE)
    if (qEnvironmentVariableIntValue("ASTREA_SHELL_DISABLE_THP") == 1
        && prctl(PR_SET_THP_DISABLE, 1L, 0L, 0L, 0L) != 0)
        qWarning("Could not disable transparent huge pages for Astrea shell");
#endif
    // Qt Quick asks every window for a 24-bit depth buffer and uses it to
    // draw opaque items front to back. Shell UI is almost all translucent, so
    // it only costs VRAM: a full-output depth/stencil buffer is ~8 MiB. The
    // renderer must be told to stop relying on depth before the buffer is
    // dropped, or opaque items draw in the wrong order. Stencil stays for
    // non-rectangular clips; output-sized surfaces without them drop it too.
    if (!qEnvironmentVariableIsSet("QSG_NO_DEPTH_BUFFER"))
        qputenv("QSG_NO_DEPTH_BUFFER", "1");
    QSurfaceFormat format = QSurfaceFormat::defaultFormat();
    format.setDepthBufferSize(0);
    QSurfaceFormat::setDefaultFormat(format);

    QGuiApplication application(argc, argv);
    AstreaShellApplication shell(application);
    return shell.run();
}
