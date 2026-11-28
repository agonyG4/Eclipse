#pragma once

#include <QString>
#include <cstddef>

struct DesktopIdentityUtf16View {
    const ushort *data;
    std::size_t size;
};

extern "C" int astrea_desktop_identity_score(
    DesktopIdentityUtf16View cls, DesktopIdentityUtf16View initial,
    DesktopIdentityUtf16View title, DesktopIdentityUtf16View id,
    DesktopIdentityUtf16View name, DesktopIdentityUtf16View wmClass, bool quickshell);

inline DesktopIdentityUtf16View desktopIdentityView(const QString &value)
{
    return {value.utf16(), static_cast<std::size_t>(value.size())};
}
