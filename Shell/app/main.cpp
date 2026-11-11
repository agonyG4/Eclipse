#include "app/AstreaShellApplication.hpp"

#include <QGuiApplication>
#include <QSurfaceFormat>

int main(int argc, char **argv)
{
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
