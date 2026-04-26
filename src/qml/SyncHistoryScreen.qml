import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import org.qfield
import Theme

/**
 * \ingroup qml
 *
 * kField addition — full-screen list of past cloud-sync events. Reads
 * from SyncHistoryModel (backed by SyncLogger's SQLite db). Provides
 * status / time-range filters, a per-row detail dialog, and a
 * Clear-history button.
 */
Page {
  id: syncHistoryScreen

  signal finished

  leftPadding: mainWindow.sceneLeftMargin
  rightPadding: mainWindow.sceneRightMargin

  header: QfPageHeader {
    title: qsTr("Sync History")
    showBackButton: true
    showApplyButton: false
    showCancelButton: false
    showMenuButton: false

    topMargin: mainWindow.sceneTopMargin

    onFinished: syncHistoryScreen.finished()
  }

  SyncHistoryModel {
    id: historyModel
  }

  ColumnLayout {
    anchors.fill: parent
    anchors.bottomMargin: mainWindow.sceneBottomMargin
    spacing: 6

    // Filter chips. Single-select; tap any to apply, "All" clears filters.
    Flow {
      Layout.fillWidth: true
      Layout.leftMargin: 10
      Layout.rightMargin: 10
      Layout.topMargin: 6
      spacing: 6

      property string activeFilter: "all"

      function applyFilter(key) {
        activeFilter = key;
        historyModel.statusFilter = "";
        historyModel.hoursFilter = 0;
        switch (key) {
        case "success":
          historyModel.statusFilter = "success";
          break;
        case "failed":
          historyModel.statusFilter = "failed";
          break;
        case "24h":
          historyModel.hoursFilter = 24;
          break;
        case "7d":
          historyModel.hoursFilter = 24 * 7;
          break;
        }
      }

      Repeater {
        model: [
          { key: "all", label: qsTr("All") },
          { key: "success", label: qsTr("Successful") },
          { key: "failed", label: qsTr("Failed") },
          { key: "24h", label: qsTr("Last 24h") },
          { key: "7d", label: qsTr("Last 7 days") }
        ]
        delegate: Rectangle {
          required property var modelData
          width: chipLabel.implicitWidth + 18
          height: 30
          radius: 15
          color: parent.activeFilter === modelData.key ? Theme.mainColor : Theme.controlBackgroundColor
          border.color: Theme.controlBorderColor
          border.width: 1

          Label {
            id: chipLabel
            anchors.centerIn: parent
            text: modelData.label
            font: Theme.tipFont
            color: parent.parent.activeFilter === parent.modelData.key ? "white" : Theme.mainTextColor
          }

          MouseArea {
            anchors.fill: parent
            onClicked: parent.parent.applyFilter(parent.modelData.key)
          }
        }
      }
    }

    // Empty-state placeholder when no rows match the current filters.
    Label {
      Layout.fillWidth: true
      Layout.topMargin: 40
      visible: historyModel.count === 0
      text: qsTr("No sync events yet.")
      horizontalAlignment: Text.AlignHCenter
      font: Theme.tipFont
      color: Theme.secondaryTextColor
      wrapMode: Text.WordWrap
    }

    ListView {
      id: historyList
      Layout.fillWidth: true
      Layout.fillHeight: true
      visible: historyModel.count > 0
      model: historyModel
      clip: true
      spacing: 1

      delegate: Rectangle {
        required property var model
        required property int index
        width: historyList.width
        height: rowLayout.implicitHeight + 16
        color: index % 2 === 0 ? Theme.mainBackgroundColor : Theme.controlBackgroundAlternateColor

        RowLayout {
          id: rowLayout
          anchors.fill: parent
          anchors.margins: 8
          spacing: 10

          // Status dot. Color encodes the outcome at a glance.
          Rectangle {
            Layout.alignment: Qt.AlignTop
            Layout.topMargin: 4
            width: 12
            height: 12
            radius: 6
            color: {
              switch (model.status) {
              case "success":
                return "#2ecc71";
              case "partial":
                return "#f39c12";
              case "failed":
                return "#e74c3c";
              case "in_progress":
                return Theme.mainColor;
              case "cancelled":
                return Theme.secondaryTextColor;
              default:
                return Theme.controlBorderColor;
              }
            }
          }

          ColumnLayout {
            Layout.fillWidth: true
            spacing: 2

            RowLayout {
              Layout.fillWidth: true
              spacing: 6

              Label {
                Layout.fillWidth: true
                text: model.projectName !== "" ? model.projectName : qsTr("(unnamed project)")
                font: Theme.strongFont
                color: Theme.mainTextColor
                elide: Text.ElideRight
              }

              // Trigger badge — distinguishes auto-sync from manual.
              Rectangle {
                visible: model.trigger === "auto_wifi"
                radius: 8
                color: Theme.mainColor
                Layout.preferredHeight: 18
                Layout.preferredWidth: triggerLabel.implicitWidth + 12
                Label {
                  id: triggerLabel
                  anchors.centerIn: parent
                  text: qsTr("auto")
                  color: "white"
                  font.pixelSize: 11
                }
              }
            }

            Label {
              Layout.fillWidth: true
              text: syncHistoryScreen.formatRelative(model.startedAt)
              font: Theme.tipFont
              color: Theme.secondaryTextColor
            }

            Label {
              Layout.fillWidth: true
              text: syncHistoryScreen.formatSummary(model)
              font: Theme.tipFont
              color: Theme.secondaryTextColor
              wrapMode: Text.WordWrap
            }
          }
        }

        MouseArea {
          anchors.fill: parent
          onClicked: detailDialog.show(model)
        }
      }
    }

    // Footer: clear-history action.
    RowLayout {
      Layout.fillWidth: true
      Layout.leftMargin: 10
      Layout.rightMargin: 10
      Layout.bottomMargin: 8
      visible: historyModel.count > 0

      Item {
        Layout.fillWidth: true
      }

      QfButton {
        text: qsTr("Clear history")
        bgcolor: Theme.warningColor
        onClicked: confirmClear.open()
      }
    }
  }

  // Confirmation dialog before nuking the entire log.
  Dialog {
    id: confirmClear
    parent: mainWindow.contentItem
    anchors.centerIn: parent
    modal: true
    title: qsTr("Clear sync history")
    standardButtons: Dialog.Yes | Dialog.No

    Label {
      text: qsTr("This will permanently remove all sync history entries from this device. The data on the cloud is not affected.")
      wrapMode: Text.WordWrap
      width: 280
    }

    onAccepted: syncLogger.clearHistory()
  }

  // Per-row detail dialog. Shows everything from the database for one row.
  Dialog {
    id: detailDialog
    parent: mainWindow.contentItem
    anchors.centerIn: parent
    modal: true
    title: qsTr("Sync detail")
    standardButtons: Dialog.Close
    width: Math.min(420, mainWindow.width - 40)

    property var current: ({})

    function show(model) {
      current = {
        projectName: model.projectName,
        projectId: model.projectId,
        status: model.status,
        trigger: model.trigger,
        startedAt: model.startedAt,
        finishedAt: model.finishedAt,
        durationMs: model.durationMs,
        featuresUploaded: model.featuresUploaded,
        attachmentsUploaded: model.attachmentsUploaded,
        bytesUploaded: model.bytesUploaded,
        errorMessage: model.errorMessage
      };
      open();
    }

    contentItem: ColumnLayout {
      spacing: 4

      Label {
        text: detailDialog.current.projectName || qsTr("(unnamed)")
        font: Theme.strongFont
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
      }
      Label {
        text: qsTr("Status: %1").arg(detailDialog.current.status || "")
        font: Theme.tipFont
        Layout.fillWidth: true
      }
      Label {
        text: qsTr("Trigger: %1").arg(detailDialog.current.trigger || "")
        font: Theme.tipFont
        Layout.fillWidth: true
      }
      Label {
        text: qsTr("Started: %1").arg(syncHistoryScreen.formatAbsolute(detailDialog.current.startedAt))
        font: Theme.tipFont
        Layout.fillWidth: true
      }
      Label {
        visible: (detailDialog.current.finishedAt || 0) > 0
        text: qsTr("Duration: %1 s").arg(((detailDialog.current.durationMs || 0) / 1000).toFixed(1))
        font: Theme.tipFont
        Layout.fillWidth: true
      }
      Label {
        text: qsTr("Features pushed: %1").arg(detailDialog.current.featuresUploaded || 0)
        font: Theme.tipFont
        Layout.fillWidth: true
      }
      Label {
        text: qsTr("Attachments pushed: %1").arg(detailDialog.current.attachmentsUploaded || 0)
        font: Theme.tipFont
        Layout.fillWidth: true
      }
      Label {
        visible: (detailDialog.current.bytesUploaded || 0) > 0
        text: qsTr("Data uploaded: %1").arg(syncHistoryScreen.formatBytes(detailDialog.current.bytesUploaded))
        font: Theme.tipFont
        Layout.fillWidth: true
      }
      Label {
        visible: !!detailDialog.current.errorMessage
        text: qsTr("Error: %1").arg(detailDialog.current.errorMessage || "")
        font: Theme.tipFont
        color: "#e74c3c"
        wrapMode: Text.WordWrap
        Layout.fillWidth: true
      }
    }
  }

  // ---- formatting helpers ----
  function formatRelative(msEpoch) {
    if (!msEpoch || msEpoch <= 0)
      return "";
    var now = Date.now();
    var diff = Math.max(0, Math.floor((now - msEpoch) / 1000));
    if (diff < 60)
      return qsTr("just now");
    if (diff < 3600)
      return qsTr("%1 min ago").arg(Math.floor(diff / 60));
    if (diff < 86400)
      return qsTr("%1 hours ago").arg(Math.floor(diff / 3600));
    if (diff < 7 * 86400)
      return qsTr("%1 days ago").arg(Math.floor(diff / 86400));
    return formatAbsolute(msEpoch);
  }

  function formatAbsolute(msEpoch) {
    if (!msEpoch || msEpoch <= 0)
      return "";
    var d = new Date(msEpoch);
    return d.toLocaleString(Qt.locale(), Locale.ShortFormat);
  }

  function formatBytes(bytes) {
    if (!bytes)
      return "0 B";
    if (bytes < 1024)
      return bytes + " B";
    if (bytes < 1024 * 1024)
      return (bytes / 1024).toFixed(1) + " KB";
    return (bytes / 1024 / 1024).toFixed(1) + " MB";
  }

  function formatSummary(m) {
    var parts = [];
    if ((m.featuresUploaded || 0) > 0)
      parts.push(qsTr("%1 features").arg(m.featuresUploaded));
    if ((m.attachmentsUploaded || 0) > 0)
      parts.push(qsTr("%1 photos").arg(m.attachmentsUploaded));
    if ((m.bytesUploaded || 0) > 0)
      parts.push(formatBytes(m.bytesUploaded));
    if (m.trigger === "auto_wifi")
      parts.push(qsTr("auto-sync via Wi-Fi"));
    else if (m.trigger === "manual_button")
      parts.push(qsTr("manual sync"));
    if (m.status === "failed" && m.errorMessage)
      parts.push(qsTr("error: %1").arg(m.errorMessage));
    return parts.join(" · ");
  }
}
