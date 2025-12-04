import QtQuick 2.15
import QtQuick.Controls 2.15

Button {
    id: control
    property bool filled: true
    property color primaryColor: "#4F46E5"
    property color outlineColor: "#1E293B"
    property color textOnFilled: "white"
    property color textOnOutline: "#E5E7EB"

    background: Rectangle {
        radius: 10
        color: !control.enabled ? "#1F2937"
                                 : (control.filled ? control.primaryColor : "#0F172A")
        border.color: control.filled ? control.primaryColor : control.outlineColor
        border.width: 1
        opacity: control.down ? 0.85 : 1.0
    }

    contentItem: Text {
        text: control.text
        color: control.enabled
               ? (control.filled
                    ? control.textOnFilled
                    : (control.down ? "#DDE3EC" : control.textOnOutline))
               : "#9CA3AF"
        font.pixelSize: 14
        font.bold: true
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }

    opacity: control.enabled ? 1 : 0.6
    hoverEnabled: true
}
