pragma Singleton
import QtQuick

// The app theme components fall back to when no `theme` is passed in: one
// shared instance bound to the shell's ThemeController, so a component that is
// handed a theme (Settings does) never builds a palette of its own. Components
// hold it in an untyped `theme` property: QML does not convert a singleton
// instance to a typed object property.
AppTheme {}
