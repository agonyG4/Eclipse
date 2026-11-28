#pragma once

// C ABI of AstreaSDK::Core for applications written in other languages
// (Rust apps built with CXX-Qt). It takes the application's own QQmlEngine
// (or QQmlApplicationEngine) as an opaque QObject pointer.

#include <AstreaSDK/Export.hpp>

#ifdef __cplusplus
extern "C" {
#endif

enum {
    ASTREA_SDK_ICONS = 1u << 0, /* image://astrea-icon and AstreaIconProvider */
    ASTREA_SDK_THEME = 1u << 1, /* live ThemeController context property */
};

/* Returns 1 on success. On failure, writes a NUL-terminated message into
 * error (when error_size > 0) and returns 0. Safe to repeat. */
ASTREA_SDK_EXPORT int astrea_sdk_initialize_qml_engine(void *engine, unsigned flags,
                                                       char *error, unsigned long error_size);

/* Keeps the application running with no visible window (1) or restores
 * Qt's default quit-on-last-window-closed behaviour (0). */
ASTREA_SDK_EXPORT void astrea_sdk_set_keep_running_without_windows(int keep_running);

#ifdef __cplusplus
}
#endif
