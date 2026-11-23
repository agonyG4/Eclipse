import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "../../components" as Components
import "../../components/controls" as Controls
import "../../components/form" as Form

Form.FormCard {
    id: root
    property var application: null
    property string appId: ""
    property bool detailsExpanded: false
    property bool sessionsExpanded: false
    onAppIdChanged: {
        detailsExpanded = false
        sessionsExpanded = false
    }
    required property var controller
    readonly property bool ready: application !== null && !controller.busy
    readonly property var portalItems: application ? (application.portalItems || []) : []
    readonly property var sessions: application ? (application.portalSessions || []) : []
    readonly property bool flatpak: application ? !!application.canEditFlatpak : false
    readonly property var fileModes: ["none", "ro", "rw", "create"]
    readonly property var busModes: ["none", "talk", "own"]

    function modeLabel(mode) {
        const labels = {
            "default": I18n.tr("settings.apps.permission_default", "Default"),
            "yes": I18n.tr("settings.apps.permission_allow", "Allow"),
            "no": I18n.tr("settings.apps.permission_deny", "Deny"),
            "ask": I18n.tr("settings.apps.permission_ask", "Always ask"),
            "none": I18n.tr("settings.apps.permission_no_access", "No access"),
            "ro": I18n.tr("settings.apps.permission_read_only", "Read only"),
            "rw": I18n.tr("settings.apps.permission_read_write", "Read and write"),
            "create": I18n.tr("settings.apps.permission_create", "Read, write and create"),
            "talk": I18n.tr("settings.apps.permission_talk", "Communicate"),
            "own": I18n.tr("settings.apps.permission_own", "Own service name")
        }
        return labels[mode] || I18n.tr("settings.apps.permission_custom", "Custom value")
    }
    function safeName(key) { return key.replace(/[^A-Za-z0-9]/g, "_") }

    component Note: Text {
        Layout.fillWidth: true
        textFormat: Text.PlainText
        wrapMode: Text.Wrap
        color: Components.Theme.textSecondary
        font.family: Components.Theme.typography.role("caption").family
        font.pixelSize: Components.Theme.typography.role("caption").pixelSize
        font.weight: Components.Theme.typography.role("caption").weight
        lineHeight: Components.Theme.typography.role("caption").lineHeight
        lineHeightMode: Text.ProportionalHeight
    }
    component Heading: Note {
        color: Components.Theme.textPrimary
        font.pixelSize: Components.Theme.typography.role("body").pixelSize
        font.weight: Components.Theme.fontWeightMedium
        Layout.topMargin: 8
    }

    Dialog {
        id: restoreDialog
        objectName: "restoreFlatpakPermissionsDialog"
        property string targetId: ""
        property string targetName: ""
        anchors.centerIn: Overlay.overlay
        modal: true
        width: Math.max(280, Math.min(440, root.width - 16))
        contentWidth: availableWidth
        implicitHeight: header.implicitHeight + contentItem.implicitHeight + footer.implicitHeight + topPadding + bottomPadding

        padding: 18
        background: Rectangle {
            color: Components.Theme.popupBg
            radius: Components.Theme.cornerRadius
            border { width: 1; color: Components.Theme.cardBorder }
        }
        header: Text {
            text: I18n.tr("settings.apps.restore_access_title", "Restore Flatpak defaults?") + " — " + restoreDialog.targetName
            textFormat: Text.PlainText
            wrapMode: Text.Wrap
            padding: 18
            color: Components.Theme.textPrimary
            font.family: Components.Theme.fontFamily
            font.pixelSize: Components.Theme.typography.role("title").pixelSize
        }
        contentItem: Text {
            text: I18n.tr("settings.apps.restore_access_description", "Removes all per-user overrides for this app, including custom environment settings. Package defaults and system-wide overrides still apply. Portal decisions are kept. Restart the app afterward.")
            wrapMode: Text.Wrap
            textFormat: Text.PlainText
            color: Components.Theme.textSecondary
            font.family: Components.Theme.fontFamily
            font.pixelSize: Components.Theme.typography.role("body").pixelSize
        }
        footer: Item {
            implicitHeight: 56
            RowLayout {
                anchors { fill: parent; margins: 12 }
                Item { Layout.fillWidth: true }
                Controls.ButtonCapsule {
                    objectName: "cancelRestoreFlatpakPermissionsButton"
                    label: I18n.tr("settings.apps.cancel", "Cancel")
                    onClicked: restoreDialog.reject()
                }
                Controls.ButtonCapsule {
                    objectName: "confirmRestoreFlatpakPermissionsButton"
                    label: I18n.tr("settings.apps.restore_access", "Restore defaults")
                    enabled: root.ready && root.flatpak && root.appId === restoreDialog.targetId
                    onClicked: restoreDialog.accept()
                }
            }
        }
        onAccepted: {
            if (root.ready && root.flatpak && root.appId === targetId)
                root.controller.resetFlatpakPermissions(targetId)
        }
    }

    Item {
        Layout.fillWidth: true
        implicitHeight: content.implicitHeight + 44
        ColumnLayout {
            id: content
            anchors { top: parent.top; left: parent.left; right: parent.right; margins: 22 }
            spacing: 12
            RowLayout {
                Layout.fillWidth: true
                Heading {
                    text: I18n.tr("settings.apps.privacy_access", "Privacy & access")
                    font.pixelSize: Components.Theme.typography.role("title").pixelSize
                    Layout.topMargin: 0
                }
                Controls.Button {
                    objectName: "refreshApplicationPermissionsButton"
                    label: I18n.tr("settings.apps.permission_refresh", "Refresh")
                    enabled: root.ready
                    onClicked: root.controller.select(root.appId)
                }
            }
            Note {
                text: root.application ? (root.application.isFlatpak
                    ? I18n.tr("settings.apps.flatpak_restart_summary", "Restart the app to apply Flatpak changes.")
                    : I18n.tr("settings.apps.native_access_summary", "Some native app access cannot be controlled here."))
                    : I18n.tr("settings.apps.checking_sandbox_permissions", "Checking sandbox permissions…")
            }
            Note {
                visible: root.detailsExpanded
                text: root.application ? (root.application.isFlatpak
                    ? I18n.tr("settings.apps.flatpak_access_note", "Flatpak changes apply after restarting the app. Audio server access may include microphones; broad device access may bypass camera portal decisions.")
                    : I18n.tr("settings.apps.native_access_note", "Native apps are not isolated per application. Portal decisions apply only when the app uses that portal; direct system access may remain."))
                    : I18n.tr("settings.apps.checking_sandbox_permissions", "Checking sandbox permissions…")
            }
            Note {
                visible: !!text
                color: Components.Theme.errorColor
                text: root.application ? (root.application.flatpakError || "") : ""
            }
            Form.SettingRow {
                id: microphoneRow
                readonly property string mode: root.application ? (root.application.microphonePolicy || "") : ""
                readonly property var modes: ["ask", "always", "deny", "off"]
                visible: mode !== ""
                label: I18n.tr("settings.apps.microphone_recording", "Microphone")
                sublabel: I18n.tr("settings.apps.microphone_recording_scope", "Audio capture through the session audio server.")
                isLast: true
                Controls.SelectButton {
                    implicitWidth: 190
                    enabled: root.ready
                    options: [
                        I18n.tr("settings.apps.microphone_ask", "Ask"),
                        I18n.tr("settings.apps.microphone_always", "Always allow"),
                        root.modeLabel("no"),
                        I18n.tr("settings.apps.microphone_control_off", "Control off")
                    ]
                    selectedIndex: microphoneRow.modes.indexOf(microphoneRow.mode)
                    label: options[selectedIndex] || ""
                    onSelected: index => {
                        if (index >= 0 && index < microphoneRow.modes.length)
                            root.controller.setMicrophonePolicy(root.appId, microphoneRow.modes[index])
                    }
                }
            }
            Heading {
                visible: root.portalItems.length > 0
                text: I18n.tr("settings.apps.portal_access", "Portal access")
            }
            Note {
                visible: root.detailsExpanded && root.portalItems.length > 0
                text: I18n.tr("settings.apps.portal_scope", "These decisions apply to requests made through desktop portals. Default follows the portal's policy; asking may save your decision. Screenshot decisions cover non-interactive requests.")
            }
            Repeater {
                model: root.portalItems
                delegate: Form.SettingRow {
                    required property var modelData
                    label: I18n.tr("settings.apps.portal_" + modelData.key, modelData.name)
                    labelTextFormat: Text.PlainText
                    isLast: true
                    Controls.SelectButton {
                        objectName: "portalPermission_" + modelData.key
                        implicitWidth: 168
                        enabled: root.ready
                        options: modelData.modes.map(mode => root.modeLabel(mode))
                        selectedIndex: modelData.modes.indexOf(modelData.mode)
                        label: root.modeLabel(modelData.mode)
                        onSelected: index => {
                            if (index >= 0 && index < modelData.modes.length)
                                root.controller.setPortalPermission(root.appId, modelData.key, modelData.modes[index])
                        }
                    }
                }
            }
            Note {
                visible: !!text
                color: Components.Theme.errorColor
                text: root.application ? (root.application.portalError || "") : ""
            }
            Note {
                visible: root.detailsExpanded && root.application !== null && !!root.application.portalAvailable && root.portalItems.length === 0
                text: I18n.tr("settings.apps.no_portal_controls", "No applicable portal decisions for this app. Native app controls appear when a supported portal records a decision under the app's identity.")
            }
            Controls.SelectButton {
                objectName: "savedAuthorizationsButton"
                Layout.fillWidth: true
                visible: root.sessions.length > 0
                isButton: true
                showButtonIcon: false
                Accessible.expanded: root.sessionsExpanded
                label: I18n.tr("settings.apps.saved_authorizations", "Saved authorizations")
                    + " (" + root.sessions.length + ") " + (root.sessionsExpanded ? "⌃" : "⌄")
                onSelected: root.sessionsExpanded = !root.sessionsExpanded
            }
            Repeater {
                model: root.sessionsExpanded ? root.sessions : []
                delegate: ColumnLayout {
                    required property var modelData
                    required property int index
                    Layout.fillWidth: true
                    spacing: 6
                    RowLayout {
                        Layout.fillWidth: true
                        Heading {
                            text: (modelData.table === "screencast"
                                ? I18n.tr("settings.apps.saved_screen_sharing", "Screen sharing")
                                : I18n.tr("settings.apps.saved_remote_control", "Remote control")) + " " + (index + 1)
                        }
                        Controls.Button {
                            objectName: "revokePortalSession_" + root.safeName(modelData.id)
                            label: I18n.tr("settings.apps.revoke_access", "Revoke")
                            enabled: root.ready
                            onClicked: root.controller.revokePortalSession(root.appId, modelData.table, modelData.id)
                        }
                    }
                }
            }
            Note {
                visible: root.sessionsExpanded && root.sessions.length > 0
                text: I18n.tr("settings.apps.saved_access_summary", "Revoking removes saved access for future sessions. Active sessions continue.")
            }
            Heading {
                visible: root.flatpak
                text: I18n.tr("settings.apps.flatpak_access", "Flatpak access")
            }
            Repeater {
                model: root.application ? (root.application.flatpakItems || []) : []
                delegate: Form.SettingRow {
                    id: capabilityRow
                    required property var modelData
                    label: I18n.tr("settings.apps.capability_" + root.safeName(modelData.key), modelData.name)
                    sublabel: modelData.editable
                        ? I18n.tr("settings.apps.capability_description_" + root.safeName(modelData.key), modelData.description)
                        : I18n.tr("settings.apps.all_devices_overrides", "Included in All devices. Turn off that grant to control individual devices.")
                    labelTextFormat: Text.PlainText
                    sublabelTextFormat: Text.PlainText
                    isLast: true
                    Controls.ToggleSwitch {
                        objectName: "flatpakPermission_" + root.safeName(modelData.key)
                        accessibleName: capabilityRow.label
                        checked: modelData.enabled
                        enabled: root.ready && modelData.editable
                        onToggled: checked => root.controller.setFlatpakPermission(root.appId, modelData.key, checked ? "true" : "false")
                    }
                }
            }
            Heading {
                visible: root.flatpak
                text: I18n.tr("settings.apps.filesystem_access", "Files and folders")
            }
            Note {
                visible: root.detailsExpanded && root.flatpak
                text: I18n.tr("settings.apps.filesystem_scope", "These are direct sandbox grants. Access inherited from a parent folder or files selected through a portal may remain.")
            }
            Repeater {
                model: root.application ? (root.application.filesystemItems || []) : []
                delegate: ColumnLayout {
                    required property var modelData
                    Layout.fillWidth: true
                    spacing: 6
                    Note { text: modelData.key; color: Components.Theme.textPrimary }
                    Controls.SelectButton {
                        objectName: "flatpakFilesystem_" + root.safeName(modelData.key)
                        Layout.fillWidth: true
                        enabled: root.ready && modelData.editable
                        options: root.fileModes.map(mode => root.modeLabel(mode))
                        selectedIndex: root.fileModes.indexOf(modelData.mode)
                        label: root.modeLabel(modelData.mode)
                        onSelected: index => {
                            if (index >= 0 && index < root.fileModes.length)
                                root.controller.setFlatpakPermission(root.appId, "filesystem:" + modelData.key, root.fileModes[index])
                        }
                    }
                }
            }
            ColumnLayout {
                visible: root.flatpak
                Layout.fillWidth: true
                Controls.FormTextField {
                    id: folder
                    objectName: "flatpakFilesystemInput"
                    Layout.fillWidth: true
                    enabled: root.ready
                    placeholderText: I18n.tr("settings.apps.filesystem_placeholder", "Folder path, home or xdg-download")
                    Accessible.name: I18n.tr("settings.apps.filesystem_new", "New folder access")
                }
                RowLayout {
                    Layout.fillWidth: true
                    Controls.SelectButton {
                        id: folderMode
                        property int mode: 0
                        Layout.fillWidth: true
                        options: [root.modeLabel("ro"), root.modeLabel("rw")]
                        selectedIndex: mode
                        label: options[mode]
                        enabled: root.ready
                        onSelected: index => mode = index
                    }
                    Controls.Button {
                        objectName: "addFlatpakFilesystemButton"
                        label: I18n.tr("settings.apps.filesystem_add", "Add folder")
                        enabled: root.ready && folder.text.trim() !== ""
                        onClicked: root.controller.setFlatpakPermission(root.appId, "filesystem:" + folder.text.trim(), folderMode.mode === 0 ? "ro" : "rw")
                    }
                }
            }
            Heading {
                visible: root.application !== null && (root.application.busItems || []).length > 0
                text: I18n.tr("settings.apps.bus_access", "Service access")
            }
            Repeater {
                model: root.application ? (root.application.busItems || []) : []
                delegate: ColumnLayout {
                    required property var modelData
                    Layout.fillWidth: true
                    Note { text: modelData.name; color: Components.Theme.textPrimary }
                    Note {
                        text: modelData.bus === "session"
                            ? I18n.tr("settings.apps.session_bus", "Session bus")
                            : I18n.tr("settings.apps.system_bus", "System bus")
                    }
                    Controls.SelectButton {
                        objectName: "flatpakService_" + root.safeName(modelData.key)
                        Layout.fillWidth: true
                        enabled: root.ready
                        options: root.busModes.map(mode => root.modeLabel(mode))
                        selectedIndex: root.busModes.indexOf(modelData.mode)
                        label: root.modeLabel(modelData.mode)
                        onSelected: index => {
                            if (index >= 0 && index < root.busModes.length)
                                root.controller.setFlatpakPermission(root.appId, modelData.key, root.busModes[index])
                        }
                    }
                }
            }
            Note {
                visible: root.detailsExpanded && root.application !== null && (root.application.busItems || []).length > 0
                text: I18n.tr("settings.apps.bus_scope", "Individual policies do not restrict access while full bus access is enabled.")
            }
            Controls.Button {
                objectName: "restoreFlatpakPermissionsButton"
                visible: root.flatpak
                enabled: root.ready
                label: I18n.tr("settings.apps.restore_access", "Restore defaults")
                onClicked: {
                    restoreDialog.targetId = root.appId
                    restoreDialog.targetName = root.application.name
                    restoreDialog.open()
                }
            }
            Controls.Button {
                objectName: "applicationPermissionsDetailsButton"
                visible: root.application !== null
                label: root.detailsExpanded
                    ? I18n.tr("settings.apps.hide_permission_details", "Hide details")
                    : I18n.tr("settings.apps.about_permissions", "About these permissions")
                onClicked: root.detailsExpanded = !root.detailsExpanded
            }
        }
    }
}
