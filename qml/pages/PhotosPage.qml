/*
  Camera Buddy for SFOS
  Copyright (c) 2025 Lukas Karas <lukas.karas@centrum.cz>

  This program is free software; you can redistribute it and/or modify
  it under the terms of the GNU General Public License as published by
  the Free Software Foundation; either version 2 of the License, or
  (at your option) any later version.

  This program is distributed in the hope that it will be useful,
  but WITHOUT ANY WARRANTY; without even the implied warranty of
  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
  GNU General Public License for more details.

  You should have received a copy of the GNU General Public License
  along with this program; if not, write to the Free Software
  Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA  02111-1307  USA
*/

import QtQuick 2.0
import Sailfish.Silica 1.0
import Sailfish.Pickers 1.0
import harbour.camera.buddy 1.0

Page {
    id: photosPage

    property int cameraIndex: -1
    property string cameraName: ""
    property alias photosModel: photosModel
    readonly property bool hasSelection: !photosModel.loadError &&
                                         (photosModel.selectedCount > 0 || photosModel.pendingSelectionCount > 0)
    readonly property bool canDownload: hasSelection && photosModel.pendingSelectionCount === 0
    readonly property string downloadText: {
        if (photosModel.selectionFailed)
            return qsTr("Selection incomplete. Refresh to retry.")
        if (photosModel.pendingSelectionCount > 0)
            return qsTr("Preparing selection (%1 left)").arg(photosModel.pendingSelectionCount)
        return qsTr("Download Selected") + " (" + photosModel.selectedCount + ")"
    }

    allowedOrientations: Orientation.All

    PhotosModel {
        id: photosModel
    }

    Component.onCompleted: {
        console.log("PhotosModel Component.onCompleted")
        console.log("  global cameraModel:", cameraModel)
        console.log("  photosPage.cameraIndex:", photosPage.cameraIndex)

        // Get camera from cameraModel and set it on photosModel
        if (cameraModel && cameraIndex >= 0) {
            var camera = cameraModel.getCameraAt(cameraIndex)
            photosModel.setCamera(camera)
        }
    }

    Component {
        id: folderPickerDialog

        FolderPickerDialog {
            id: folderPickerDialog2
            title: qsTr("Download to")
            path: StandardPaths.pictures
            property bool downloadRequested: false

            IconButton {
                anchors {
                    right: parent.right
                    bottom: parent.bottom
                    rightMargin: Theme.horizontalPageMargin
                    bottomMargin: Theme.paddingLarge
                }
                icon.source: "image://theme/icon-m-add"
                icon.sourceSize: Qt.size(Theme.iconSizeMedium, Theme.iconSizeMedium)
                width: Theme.itemSizeMedium
                height: Theme.itemSizeMedium
                z: 1

                Rectangle {
                    anchors.fill: parent
                    radius: width / 2
                    color: Theme.rgba(Theme.highlightBackgroundColor, Theme.highlightBackgroundOpacity)
                    z: -1
                }

                onClicked: {
                    var dialog = pageStack.push(Qt.resolvedUrl("../dialogs/NewFolderDialog.qml"))
                    dialog.accepted.connect(function() {
                        var newPath = folderPickerDialog2.path + "/" + dialog.folderName
                        if (cameraBuddy.createDirectory(newPath)) {
                            folderPickerDialog2.path = newPath
                        }
                    })
                }
            }

            onAccepted: {
                console.log("Selected download folder:", selectedPath);
                downloadRequested = true; // Warning: cannot pop while transition is in progress, so we wait until dialog is inactive
                // TODO: it is possible to do it better?
            }
            Component.onDestruction: {
                console.log("FolderPickerDialog destruction");
                if (downloadRequested) {
                    // Get selected photos directly from PhotosModel
                    var selectedPhotos = photosModel.getSelectedPhotos()

                    if (selectedPhotos.length > 0) {
                        // Open download page with camera and selected photos
                        console.log("Downloading " + photosModel.selectedCount + " selected photos.");

                        // Completes any running transition animation immediately.
                        // To avoid warning: cannot pop while transition is in progress
                        pageStack.completeAnimation()

                        var downloadPage = pageStack.push(Qt.resolvedUrl("DownloadPage.qml"), {
                            downloadPath: selectedPath,
                            selectedPhotos: selectedPhotos,
                            camera: photosModel.getCamera()
                        })
                    } else {
                        console.log("No photos selected for download.");
                    }
                }
            }
        }
    }

    function downloadSelected() {
        console.log("Opening folder picker dialog for download destination, default: " + folderPickerDialog.path)
        pageStack.push(folderPickerDialog)
        return true
    }

    Label {
        id: loadError
        anchors.horizontalCenter: parent.horizontalCenter
        width: parent.width - 2 * Theme.horizontalPageMargin
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.Wrap
        visible: photosModel.count > 0 && !!photosModel.loadError
        text: photosModel.loadError
        color: Theme.highlightColor
    }

    SilicaListView {
        id: listView
        anchors.fill: parent
        anchors.topMargin: loadError.visible ? loadError.height + Theme.paddingMedium : 0
        model: photosModel
        cacheBuffer: 0

        header: PageHeader {
            title: qsTr("Photos") + " (" + photosModel.count + ")"
        }

        PullDownMenu {
            MenuItem {
                text: qsTr("Refresh")
                onClicked: photosModel.refresh()
            }
            MenuItem {
                text: qsTr("Deselect All")
                onClicked: photosModel.selectAll(false)
            }
            MenuItem {
                text: qsTr("Select JPEGs")
                onClicked: photosModel.selectJpegs()
            }
            MenuItem {
                text: qsTr("Select All")
                onClicked: photosModel.selectAll(true)
            }
            MenuItem {
                text: photosPage.downloadText
                visible: photosPage.hasSelection
                enabled: photosPage.canDownload
                onClicked: downloadSelected()
            }
        }

        PushUpMenu {
            visible: photosPage.hasSelection
            MenuItem {
                text: photosPage.downloadText
                enabled: photosPage.canDownload
                onClicked: downloadSelected()
            }
        }

        VerticalScrollDecorator {}

        delegate: ListItem {
            id: listItem
            width: listView.width
            height: Theme.itemSizeMedium

            onClicked: photosModel.toggleSelection(index)
            Component.onCompleted: photosModel.loadThumbnail(index)
            Component.onDestruction: {
                if (photosModel && index >= 0)
                    photosModel.cancelThumbnail(index)
            }

            Row {
                anchors.fill: parent
                anchors.margins: Theme.paddingMedium
                spacing: Theme.paddingMedium

                Rectangle {
                    width: Theme.itemSizeSmall
                    height: Theme.itemSizeSmall
                    anchors.verticalCenter: parent.verticalCenter
                    color: Theme.secondaryColor

                    Image {
                        anchors.fill: parent
                        anchors.margins: 2
                        source: model.thumbnailAvailable ? ("data:image/jpeg;base64," + model.thumbnailBase64) : ""
                        fillMode: Image.PreserveAspectCrop
                        asynchronous: true

                        BusyIndicator {
                            anchors.centerIn: parent
                            running: !model.thumbnailAvailable && !model.thumbnailFailed
                                     && !model.metadataFailed && !photosModel.loadError
                            size: BusyIndicatorSize.Small
                        }

                        Image {
                            anchors.centerIn: parent
                            source: "image://theme/icon-s-clear"
                            visible: model.thumbnailFailed || model.metadataFailed
                        }
                    }

                    MouseArea {
                        anchors.fill: parent
                        onClicked: {
                            if (model.thumbnailAvailable) {
                                pageStack.push(Qt.resolvedUrl("PhotoPreviewPage.qml"), {
                                    photoName: model.name,
                                    thumbnailBase64: model.thumbnailBase64,
                                    sizeString: model.sizeString,
                                    dateTime: model.dateTime
                                })
                            }
                        }
                    }
                }

                Column {
                    anchors.verticalCenter: parent.verticalCenter
                    width: parent.width - Theme.itemSizeSmall - Theme.paddingMedium - checkbox.width - Theme.paddingMedium

                    Label {
                        text: model.name || (model.metadataFailed || photosModel.loadError
                                             ? qsTr("Photo details unavailable") : qsTr("Loading..."))
                        color: listItem.highlighted ? Theme.highlightColor : Theme.primaryColor
                        truncationMode: TruncationMode.Fade
                        width: parent.width
                    }

                    Label {
                        text: model.name ? model.sizeString + " • " + Qt.formatDateTime(model.dateTime, "dd.MM.yyyy hh:mm") : ""
                        color: listItem.highlighted ? Theme.secondaryHighlightColor : Theme.secondaryColor
                        font.pixelSize: Theme.fontSizeExtraSmall
                        truncationMode: TruncationMode.Fade
                        width: parent.width
                    }
                }

                Switch {
                    id: checkbox
                    anchors.verticalCenter: parent.verticalCenter
                    checked: model.selected
                    automaticCheck: false
                    onClicked: {
                        photosModel.selectPhoto(index, !model.selected)
                    }
                }
            }
        }

        ViewPlaceholder {
            enabled: listView.count === 0 && !photosModel.loading
            text: photosModel.loadError || qsTr("No photos found")
            hintText: qsTr("Pull down to refresh")
        }

        BusyIndicator {
            anchors.centerIn: parent
            running: photosModel.loading
            size: BusyIndicatorSize.Large
        }
    }
}
