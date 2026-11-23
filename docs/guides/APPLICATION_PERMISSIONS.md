# Application permissions

Apps → select an application → Privacy & access now manages:

- Flatpak network, IPC, display/audio sockets, full bus access, and devices.
- Direct filesystem grants (deny, read-only, read/write, create) and additional
  folder grants. Individual grants can overlap with parent paths and portals.
- Existing session/system D-Bus policies (deny, communicate, own).
- Camera, notification and non-interactive screenshot portal decisions where
  supported. Screenshot supports always asking; default removes the
  saved app-specific decision and follows the portal's policy.
- Saved screencast/remote-desktop authorization revocation.

Flatpak changes use per-user overrides, even for a system-installed app, and
require restarting the app. Restoring defaults removes **all per-user overrides**
for that app, including custom environment variables. Package defaults and
system-wide overrides still apply. Portal decisions are kept separately.

Native apps are not sandboxed by this page. Their supported portal controls are
shown only after a portal has stored a decision under the desktop app identity.
Direct resource access can bypass portals. In particular, audio server access may
include microphone recording, and broad device access may include camera access.

Portal support is discovered on the current session. This does not implement
KDE-specific preauthorization policies. The permission store is accessed over
D-Bus independently of the Flatpak CLI. Revoking a saved capture authorization
prevents future restoration; it does not close active streams. Restore data is
backend-specific. The page groups saved authorizations in a collapsed list with
numbered entries; opaque restore tokens stay internal. Explanations are available
under About these permissions.

Implementation: `ApplicationPermissions` owns parsing and external operations;
`ApplicationsBackend` resolves identities through the installed desktop catalog;
`SettingsApplicationsController` performs mutations asynchronously and rereads
state. QML uses the existing Settings SDK controls and performs no IPC. Errors
are visible, and failed mutations keep the last confirmed state.

Validation includes isolated Flatpak overrides, fake external process boundaries,
a real D-Bus round trip on a private bus, and narrow/wide QML interaction tests.


## Discord microphone requests

Eclipse can ask for consent before WirePlumber connects a native Discord
recording stream to an audio source. Use **Allow once** for the current
request, **Always allow** to remember consent, or **Deny** to block future
requests. Closing the prompt or letting it expire rejects the pending request.
With the policy active, **Apps → Discord → Privacy & access → Microphone**
lets you change the saved decision. Selecting **Deny** also closes matching
recording streams.

The policy is opt-in and requires WirePlumber 0.5 and PipeWire's PulseAudio
compatibility server. Eclipse installs the policy script in
`share/wireplumber/scripts`. Copy the packaged
`share/astrea/wireplumber/90-astrea-microphone.conf` to
`~/.config/wireplumber/wireplumber.conf.d/`, then restart WirePlumber and
open Discord again. Removing that drop-in and restarting WirePlumber
disables the policy.

This policy governs normal audio routing for Discord's native executable
through WirePlumber. It matches the stream's process binary property and
uses session PipeWire metadata for decisions. Direct ALSA device access,
manual graph links, and apps able to modify session metadata are outside
this boundary.
