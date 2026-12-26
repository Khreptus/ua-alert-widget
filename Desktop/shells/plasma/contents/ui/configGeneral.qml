import QtQuick
import QtQuick.Controls as QQC
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kcmutils as KCM
import "geo.js" as Geo

KCM.SimpleKCM {
    id: page
    property string cfg_region
    property alias cfg_targets: targets.checked
    property alias cfg_notifications: notifications.checked
    property alias cfg_sound: sound.checked
    readonly property var areas: Geo.data.cities.concat(Geo.data.raions).sort(
        (a,b) => a.name.localeCompare(b.name))
    readonly property var states: ["Міста"].concat(
        Geo.data.oblasts.map(s => s.name).sort((a,b) => a.localeCompare(b)))
    function syncSelection() {
        const item = areas.find(s => s.name === cfg_region)
        if (!item) return
        province.currentIndex = states.indexOf(item.oblast || "Міста")
        district.currentIndex = district.model.indexOf(cfg_region)
    }
    onCfg_regionChanged: Qt.callLater(syncSelection)
    Component.onCompleted: Qt.callLater(syncSelection)

    Kirigami.FormLayout {
        QQC.ComboBox {
            id: province
            Kirigami.FormData.label: "Область:"
            Layout.preferredWidth: Kirigami.Units.gridUnit * 17
            model: page.states
            onActivated: {
                district.currentIndex = 0
                page.cfg_region = district.model[0]
            }
        }
        QQC.ComboBox {
            id: district
            Kirigami.FormData.label: "Район або місто:"
            Layout.preferredWidth: province.Layout.preferredWidth
            model: page.areas.filter(s => (s.oblast || "Міста") === province.currentText).map(s => s.name)
            onActivated: page.cfg_region = currentText
        }
        QQC.CheckBox {
            id: targets
            text: "Показувати повітряні цілі"
        }
        QQC.CheckBox {
            id: notifications
            text: "Сповіщати про зміну тривоги"
        }
        QQC.CheckBox {
            id: sound
            text: "Звуковий сигнал при загрозі або тривозі"
        }
        QQC.Label {
            Layout.maximumWidth: Kirigami.Units.gridUnit * 22
            wrapMode: Text.WordWrap
            text: "Положення та розмір змінюються в режимі редагування Plasma. Віджет відновлюється під час входу в систему."
        }
    }
}
