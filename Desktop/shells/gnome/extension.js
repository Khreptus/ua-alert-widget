import Clutter from 'gi://Clutter'
import GLib from 'gi://GLib'
import Soup from 'gi://Soup?version=3.0'
import St from 'gi://St'
import * as Main from 'resource:///org/gnome/shell/ui/main.js'
import {Extension} from 'resource:///org/gnome/shell/extensions/extension.js'

export default class UAAlert extends Extension {
    enable() {
        const settings = this.getSettings()
        this.settings = settings
        this.widget = makeWidget({
            get: key => key === 'region' ? settings.get_string(key) : settings.get_boolean(key),
            set: (key,value) => key === 'region' ? settings.set_string(key,value) : settings.set_boolean(key,value),
            configure: () => this.openPreferences(),
            notify: message => Main.notify('UA Alert',message)
        })
        this.changed = settings.connect('changed',() => this.widget.reload())
        const group = global.window_group
        const background = Main.layoutManager._backgroundGroup
        if (background && background.get_parent() === group)
            group.insert_child_above(this.widget.actor, background)
        else
            group.insert_child_at_index(this.widget.actor, 0)
        const place = () => {
            const screen = Main.layoutManager.primaryMonitor
            if (screen) this.widget.actor.set_position(screen.x+screen.width-432,screen.y+56)
        }
        this.monitorSignal = Main.layoutManager.connect('monitors-changed',place)
        place()
    }
    disable() {
        Main.layoutManager.disconnect(this.monitorSignal)
        this.settings.disconnect(this.changed)
        this.settings = null
        this.widget.stop()
        this.widget.actor.destroy()
        this.widget = null
    }
}
