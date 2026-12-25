import QtQuick

Image {
    id: root
    property string iconName: ""
    property int iconSize: 18

    width: iconSize
    height: iconSize
    sourceSize: Qt.size(iconSize * 2, iconSize * 2)
    fillMode: Image.PreserveAspectFit
    smooth: true
    mipmap: true
    source: iconName.length > 0 ? Qt.resolvedUrl("../assets/icons/" + iconName + ".svg") : ""
}
