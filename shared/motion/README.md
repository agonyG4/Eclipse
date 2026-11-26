# Eclipse motion configuration

Eclipse reads \`$XDG_CONFIG_HOME/AstreaOS/ui/animations.json\` (normally
\`~/.config/AstreaOS/ui/animations.json\`). The embedded schema/defaults are
in [defaults.json](defaults.json). Missing fields inherit defaults; the first
use creates a user template. Theme-aware entries use a null duration to
inherit the existing theme token. Explicit numeric duration overrides the
token. The default theme itself remains unchanged.

Edit and save for hot reload, or use Settings → Appearance → Animations →
Eclipse Shell. The Settings editor writes the same file using QSaveFile and
a lock, detects concurrent edits, and can load defaults into the draft before
applying. Invalid JSON retains the last valid runtime snapshot.

Durations are in milliseconds; the top-level speed (0.25–4) divides duration. componentSpeeds provides an additional multiplier (0.25–4) for each component.
Enabled false makes migrated transitions immediate and stops infinite
decorative animations. Taskbar and Dock also respect their existing local
enable and speed controls; effects and selection remain in dock.json.
Screenshot preferences remain in screenshot.json; its entry/exit durations
are scaled by the shell speed. Typhon's animations.json is untouched.

An entry accepts duration, easing (named Qt easing), or curve
[x1, y1, x2, y2] (x in [0,1], y in [-4,4]); a valid curve takes precedence.
Overshoot controls Back easing. Component entries expose additional numeric
parameters where applicable. Shared timing families (e.g. dock.timing.ms220)
group related transitions; curves.* controls shared easing roles. QML uses
Shared.Motion.duration(key), curve(key), number(key, field), or
adjust(duration) for dynamically calculated shell timings.

Compositor-synchronized Overview geometry and Genie handoff retain the
compositor's timing contract. Topbar springs expose stiffness, damping and epsilon; their physics is not expressed as a fixed duration. Operational timers, pointer physics and input
debounce are not decorative animations. No new external dependencies.
