import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import Astrea.System 1.0 as System
import "../../components" as Components
import "../../components/controls" as Controls
import "../../components/form" as Form
import "../../components/typography" as Typography

// Spotlight: the file index (astrea-indexd) behind Spotlight, the Start menu
// and Orbit search. Like macOS System Settings › Spotlight, it shows what is
// indexed and keeps a privacy list of folders left out.
Item {
    id: root
    objectName: "spotlightPage"

    System.FileIndexSettings {
        id: fileIndex
        active: root.visible
    }

    readonly property bool indexing: fileIndex.available && (fileIndex.state !== "ready" || fileIndex.pendingContent > 0)
    // The folder dialog adds to this list.
    property string pickingFor: ""

    function count(value) {
        return Number(value).toLocaleString(Qt.locale(), "f", 0)
    }

    function statusTitle() {
        if (!fileIndex.available)
            return I18n.tr("settings.spotlight.unavailable_title", "File index unavailable")
        if (fileIndex.state !== "ready")
            return I18n.tr("settings.spotlight.crawling", "Indexing folders…")
        return I18n.tr("settings.spotlight.items", "%1 items indexed").replace("%1", count(fileIndex.items))
    }

    function statusDetail() {
        if (!fileIndex.available)
            return I18n.tr("settings.spotlight.unavailable_detail", "The astrea-indexd service isn't running, so searches only match file names in your user folders.")
        const documents = I18n.tr("settings.spotlight.documents", "%1 documents searchable by their contents").replace("%1", count(fileIndex.withContent))
        if (!fileIndex.content)
            return I18n.tr("settings.spotlight.contents_off", "Document contents aren't indexed.")
        if (fileIndex.pendingContent > 0)
            return documents + " · " + I18n.tr("settings.spotlight.pending", "%1 waiting").replace("%1", count(fileIndex.pendingContent))
        return documents
    }

    component PathRow: Form.SettingRow {
        id: pathRow
        property string entry: ""
        property bool removable: true
        property bool busy: false
        signal removeRequested()
        readonly property bool namePattern: entry.indexOf("/") < 0 && entry !== "~"
        label: entry === "~" ? I18n.tr("settings.spotlight.home", "Home")
            : namePattern ? entry : entry.substring(entry.lastIndexOf("/") + 1)
        sublabel: namePattern ? I18n.tr("settings.spotlight.any_named", "Any folder with this name") : entry
        Controls.ButtonCapsule {
            visible: pathRow.removable
            label: I18n.tr("settings.spotlight.remove", "Remove")
            accessibleName: I18n.tr("settings.spotlight.remove", "Remove") + " " + pathRow.entry
            enabled: !pathRow.busy
            onClicked: pathRow.removeRequested()
        }
    }

    component Caption: Text {
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        color: Components.Theme.textTertiary
        font.family: Components.Theme.typography.role("caption").family
        font.pixelSize: Components.Theme.typography.role("caption").pixelSize
        lineHeight: Components.Theme.typography.role("caption").lineHeight
        lineHeightMode: Text.ProportionalHeight
    }

    Form.ScrollPage {
        anchors.fill: parent
        contentMargins: 32
        maxWidth: 900

        Form.PageHeader {
            title: I18n.tr("settings.pages.spotlight.title", "Spotlight")
            subtitle: I18n.tr("settings.pages.spotlight.subtitle", "Find files by name, contents and kind from Spotlight, the Start menu and Orbit.")
        }

        Form.FormCard {
            objectName: "spotlightStatusCard"
            Layout.bottomMargin: Components.Theme.spacingMedium
            margins: Components.Theme.spacingXLarge

            RowLayout {
                Layout.fillWidth: true
                spacing: Components.Theme.spacingLarge

                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    spacing: Components.Theme.spacingMicro

                    Typography.DisplayLabel {
                        objectName: "spotlightStatusTitle"
                        typographyRole: "title"
                        Layout.fillWidth: true
                        text: root.statusTitle()
                    }
                    Text {
                        objectName: "spotlightStatusDetail"
                        Layout.fillWidth: true
                        text: root.statusDetail()
                        wrapMode: Text.Wrap
                        color: Components.Theme.textSecondary
                        font.family: Components.Theme.typography.role("label").family
                        font.pixelSize: Components.Theme.typography.role("label").pixelSize
                    }
                }

                BusyIndicator {
                    Layout.preferredWidth: 22
                    Layout.preferredHeight: 22
                    visible: root.indexing
                    running: visible
                }

                Controls.ButtonCapsule {
                    objectName: "spotlightReindexButton"
                    Layout.alignment: Qt.AlignVCenter
                    label: fileIndex.available ? I18n.tr("settings.spotlight.reindex", "Reindex")
                                           : I18n.tr("settings.notice.retry", "Retry")
                    enabled: !fileIndex.busy && !(fileIndex.available && fileIndex.state !== "ready")
                    onClicked: fileIndex.available ? fileIndex.reindex() : fileIndex.refresh()
                }
            }

            Caption {
                Layout.topMargin: Components.Theme.spacingMedium
                visible: fileIndex.lastError.length > 0
                color: Components.Theme.errorColor
                text: fileIndex.lastError
            }
        }

        Form.SectionHeader {
            Layout.topMargin: Components.Theme.spacingMedium
            Layout.bottomMargin: Components.Theme.spacingMedium
            text: I18n.tr("settings.spotlight.section_search", "SEARCH")
        }

        Form.FormCard {
            objectName: "spotlightSearchCard"
            Layout.bottomMargin: 24
            enabled: fileIndex.available && !fileIndex.busy

            Form.SettingRow {
                label: I18n.tr("settings.spotlight.contents", "Search document contents")
                sublabel: I18n.tr("settings.spotlight.contents_detail", "Reads text from documents, PDFs, e-books and code. Turning it off removes the stored text.")
                Controls.ToggleSwitch {
                    objectName: "spotlightContentToggle"
                    accessibleName: I18n.tr("settings.spotlight.contents", "Search document contents")
                    checked: fileIndex.content
                    onToggled: targetChecked => fileIndex.setContent(targetChecked)
                }
            }
            Form.SettingRow {
                isLast: true
                label: I18n.tr("settings.spotlight.hidden", "Include hidden files")
                sublabel: I18n.tr("settings.spotlight.hidden_detail", "Files and folders whose names start with a dot, such as configuration.")
                Controls.ToggleSwitch {
                    objectName: "spotlightHiddenToggle"
                    accessibleName: I18n.tr("settings.spotlight.hidden", "Include hidden files")
                    checked: fileIndex.indexHidden
                    onToggled: targetChecked => fileIndex.setIndexHidden(targetChecked)
                }
            }
        }

        Form.SectionHeader {
            Layout.bottomMargin: Components.Theme.spacingMedium
            text: I18n.tr("settings.spotlight.section_folders", "INDEXED FOLDERS")
        }

        Form.FormCard {
            objectName: "spotlightRootsCard"
            Layout.bottomMargin: Components.Theme.spacingSmall
            enabled: fileIndex.available

            Repeater {
                model: fileIndex.roots
                delegate: PathRow {
                    required property string modelData
                    required property int index
                    entry: modelData
                    busy: fileIndex.busy
                    removable: fileIndex.roots.length > 1
                    isLast: index === fileIndex.roots.length - 1
                    onRemoveRequested: fileIndex.removeRoot(modelData)
                }
            }
        }

        Controls.ButtonCapsule {
            objectName: "spotlightAddRootButton"
            Layout.bottomMargin: 24
            label: I18n.tr("settings.spotlight.add_folder", "Add Folder…")
            enabled: fileIndex.available && !fileIndex.busy
            onClicked: {
                root.pickingFor = "roots"
                folderDialog.open()
            }
        }

        Form.SectionHeader {
            Layout.bottomMargin: Components.Theme.spacingMedium
            text: I18n.tr("settings.spotlight.section_privacy", "PRIVACY")
        }

        Caption {
            Layout.bottomMargin: Components.Theme.spacingMedium
            text: I18n.tr("settings.spotlight.privacy_detail", "Spotlight won't search these folders. Removing one from the index deletes what was stored about it.")
        }

        Form.FormCard {
            objectName: "spotlightPrivacyCard"
            Layout.bottomMargin: Components.Theme.spacingSmall
            visible: fileIndex.excluded.length > 0
            enabled: fileIndex.available

            Repeater {
                model: fileIndex.excluded
                delegate: PathRow {
                    required property string modelData
                    required property int index
                    entry: modelData
                    busy: fileIndex.busy
                    isLast: index === fileIndex.excluded.length - 1
                    onRemoveRequested: fileIndex.removeExclusion(modelData)
                }
            }
        }

        Controls.ButtonCapsule {
            objectName: "spotlightAddExclusionButton"
            Layout.bottomMargin: Components.Theme.spacingMedium
            label: I18n.tr("settings.spotlight.add_folder", "Add Folder…")
            enabled: fileIndex.available && !fileIndex.busy
            onClicked: {
                root.pickingFor = "exclude"
                folderDialog.open()
            }
        }

        Caption {
            Layout.bottomMargin: 24
            visible: fileIndex.builtInExclusions.length > 0
            text: I18n.tr("settings.spotlight.built_in", "Always left out: hidden items unless included above, folders named %1, folders ending in .noindex, and cache folders marked with CACHEDIR.TAG.")
                .replace("%1", fileIndex.builtInExclusions.join(", "))
        }
    }

    FolderDialog {
        id: folderDialog
        objectName: "spotlightFolderDialog"
        title: root.pickingFor === "roots"
            ? I18n.tr("settings.spotlight.choose_root", "Choose a folder to index")
            : I18n.tr("settings.spotlight.choose_excluded", "Choose a folder to keep out of Spotlight")
        onAccepted: {
            if (root.pickingFor === "roots")
                fileIndex.addRoot(selectedFolder.toString())
            else
                fileIndex.addExclusion(selectedFolder.toString())
            root.pickingFor = ""
        }
        onRejected: root.pickingFor = ""
    }
}
