import org.kde.kirigami as Kirigami
import QtQuick.Controls as QQC
import QtQuick
import QtQuick.Layouts
import org.kde.plasma.plasmoid
import org.kde.plasma.core as PlasmaCore
import org.kde.plasma.components as PC
import "model.js" as Model
import "geo.js" as Geo

PlasmoidItem {
    id: root
    Plasmoid.backgroundHints: PlasmaCore.Types.NoBackground
    preferredRepresentation: fullRepresentation
    fullRepresentation: Rectangle {
        id: box
        Kirigami.Theme.inherit: false
        Kirigami.Theme.textColor: "#edf4ff"
        Kirigami.Theme.backgroundColor: "#111926"
        Layout.minimumWidth: 280
        Layout.minimumHeight: 260
        Layout.preferredWidth: 408
        Layout.preferredHeight: 362
        color: "#111926"
        border.color: "#354153"
        radius: 18
        property var modelState
        property var requests: []
        readonly property string region: Plasmoid.configuration.region
        readonly property bool showTargets: Plasmoid.configuration.targets
        onRegionChanged: {
            if (modelState) {
                modelState.selected = region
                repaint()
            }
        }
        onShowTargetsChanged: {
            if (modelState) {
                modelState.visible = showTargets
                modelState.fast()
                if (showTargets) modelState.slow()
            }
        }
        Loader {
            id: banner
            active: Plasmoid.configuration.notifications
            source: "Banner.qml"
        }
        Loader {
            id: bell
            active: Plasmoid.configuration.sound
            source: "Bell.qml"
        }
        property string statusText: "Оновлення…"
        property string feed: ""
        property string counter: ""
        function repaint() {
            const m = modelState
            if (!m) return
            const change = m.transition()
            if (change && banner.item) {
                banner.item.text = change.message
                banner.item.sendEvent()
            }
            if (change && change.alarm && bell.item) bell.item.play()
            statusText = m.status()
            feed = m.source ? (m.source === "UkraineAlarm" ? "" : "Резерв · ") + m.source
                   + "  " + Qt.formatTime(new Date(m.updated), "HH:mm:ss") : "Немає даних"
            counter = !m.visible ? "Цілі вимк." : "Цілі · " +
                      (m.points ? m.points.reduce((sum, t) => sum+t.count, 0) : "н/д")
            map.requestPaint()
        }
        function request(url, done) {
            const xhr = new XMLHttpRequest()
            const entry = {xhr: xhr, until: Date.now()+5000, finish: function(data) {
                const index = requests.indexOf(entry)
                if (index < 0) return
                requests.splice(index,1)
                xhr.onreadystatechange = null
                done(data)
            }}
            requests.push(entry)
            xhr.onreadystatechange = function() {
                if (xhr.readyState !== XMLHttpRequest.DONE) return
                let data = null
                try {
                    if (xhr.status === 200 && xhr.responseText.length <= 8000000)
                        data = JSON.parse(xhr.responseText)
                } catch (error) {}
                entry.finish(data)
            }
            xhr.open("GET",url)
            xhr.send()
        }
        Component.onCompleted: {
            modelState = Model.create(Geo.data, region, request, repaint)
            modelState.visible = Plasmoid.configuration.targets
            modelState.slow()
            modelState.fast()
        }
        Component.onDestruction: {
            if (modelState) modelState.active = false
            for (const entry of requests.slice()) {
                entry.xhr.onreadystatechange = null
                entry.xhr.abort()
            }
        }
        Timer {
            interval: 1000
            running: !!box.modelState
            repeat: true
            onTriggered: {
                for (const entry of box.requests.slice()) {
                    if (Date.now() >= entry.until) {
                        entry.finish(null)
                        entry.xhr.abort()
                    }
                }
                box.modelState.fast()
            }
        }
        Timer {
            interval: 6000
            running: !!box.modelState
            repeat: true
            onTriggered: box.modelState.slow()
        }
        Text {
            x: 16; y: 11
            width: box.width-148
            text: box.region
            color: "#edf4ff"
            font.pixelSize: 16
            font.bold: true
            elide: Text.ElideRight
        }
        Text {
            x: 16; y: 34
            text: box.statusText
            color: text === "Тривога" ? "#fc5864" : text === "Загроза" ? "#ffc260" : "#abbcd2"
            font.pixelSize: 13
            font.bold: true
        }
        PC.ToolButton {
            id: configureButton
            anchors.right: parent.right
            anchors.rightMargin: 7
            y: 8
            icon.name: "configure"
            icon.color: "#edf4ff"
            text: "Налаштування"
            display: QQC.AbstractButton.IconOnly
            onClicked: Plasmoid.internalAction("configure").trigger()
        }
        PC.ToolButton {
            anchors.right: configureButton.left
            y: 8
            text: box.counter
            onClicked: Plasmoid.configuration.targets = !box.showTargets
        }
        Canvas {
            id: map
            readonly property real ratio: Geo.data.height / Geo.data.width
            width: Math.min(box.width-24, (box.height-105)/ratio)
            height: width*ratio
            anchors.horizontalCenter: parent.horizontalCenter
            y: 54 + (box.height-105-height)/2
            onPaint: {
                const m = box.modelState
                if (!m || !available) return
                const ctx = getContext("2d")
                ctx.reset()
                ctx.clearRect(0,0,width,height)
                ctx.scale(width/Geo.data.width,width/Geo.data.width)
                ctx.translate(m.x,m.y)
                ctx.scale(m.zoom,m.zoom)
                m.draw({
                    path: function(rings,fill,stroke,lineWidth) {
                        ctx.beginPath()
                        for (const r of rings) {
                            ctx.moveTo(r[0],r[1])
                            for (let i=2;i<r.length;i+=2) ctx.lineTo(r[i],r[i+1])
                            ctx.closePath()
                        }
                        if (fill) { ctx.fillStyle=fill; ctx.fill() }
                        ctx.strokeStyle=stroke
                        ctx.lineWidth=lineWidth/m.zoom
                        ctx.stroke()
                    },
                    marker: function(x,y,t) {
                        ctx.save()
                        ctx.translate(x,y)
                        ctx.scale(1/m.zoom,1/m.zoom)
                        ctx.save()
                        ctx.fillStyle=/missile|rocket|ballist/i.test(t.type) ? "#ffc260" : "#ffffff"
                        ctx.strokeStyle="#101925"
                        ctx.lineWidth=2
                        ctx.beginPath()
                        if (t.h<0) ctx.arc(0,0,7,0,Math.PI*2)
                        else {
                            ctx.rotate(t.h*Math.PI/180)
                            ctx.moveTo(0,-12); ctx.lineTo(10,9); ctx.lineTo(0,4); ctx.lineTo(-10,9)
                        }
                        ctx.closePath(); ctx.fill(); ctx.stroke(); ctx.restore()
                        if (t.count>1) {
                            ctx.font="bold 18px sans-serif"
                            ctx.fillStyle="#111926"; ctx.fillRect(10,-18,52,24)
                            ctx.fillStyle="#ffffff"; ctx.fillText("×"+t.count,12,1)
                        }
                        ctx.restore()
                    }
                })
            }
            MouseArea {
                anchors.fill: parent
                acceptedButtons: Qt.LeftButton | Qt.MiddleButton
                preventStealing: true
                property point last
                readonly property real units: Geo.data.width/width
                cursorShape: pressedButtons & Qt.MiddleButton ? Qt.ClosedHandCursor : Qt.ArrowCursor
                onWheel: event => {
                    box.modelState.wheel(event.x*units,event.y*units,
                        event.angleDelta.y ? event.angleDelta.y/120 : event.pixelDelta.y/80)
                    event.accepted = true
                    map.requestPaint()
                }
                onPressed: event => last = Qt.point(event.x,event.y)
                onPositionChanged: event => {
                    if (!(event.buttons & Qt.MiddleButton)) return
                    box.modelState.pan((event.x-last.x)*units,(event.y-last.y)*units)
                    last = Qt.point(event.x,event.y)
                    map.requestPaint()
                }
                onDoubleClicked: event => {
                    if (event.button === Qt.MiddleButton) {
                        box.modelState.reset()
                        map.requestPaint()
                    }
                }
                onClicked: event => {
                    if (event.button !== Qt.LeftButton) return
                    const name = box.modelState.hit(event.x*units,event.y*units)
                    if (name) {
                        Plasmoid.configuration.region = name
                    }
                }
            }
        }
        Text {
            x: 16; y: box.height-46
            text: box.feed
            color: "#abbcd2"
            font.pixelSize: 12
        }
        PC.ToolButton {
            anchors.right: parent.right
            anchors.rightMargin: 10
            y: box.height-56
            text: "1×"
            onClicked: { box.modelState.reset(); map.requestPaint() }
        }
        Text {
            x: 16; y: box.height-25
            width: box.width-32
            text: "Не замінює офіційні сповіщення та сирени"
            color: "#abbcd2"
            font.pixelSize: 11
            fontSizeMode: Text.HorizontalFit
        }
    }
}
