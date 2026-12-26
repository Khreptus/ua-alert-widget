import Adw from 'gi://Adw'
import Gtk from 'gi://Gtk'
import Gio from 'gi://Gio'
import {ExtensionPreferences} from 'resource:///org/gnome/Shell/Extensions/js/extensions/prefs.js'
import {regions} from './regions.js'

export default class Preferences extends ExtensionPreferences {
    fillPreferencesWindow(window) {
        const settings = this.getSettings()
        const page = new Adw.PreferencesPage({title:'UA Alert', icon_name:'preferences-system-symbolic'})
        const group = new Adw.PreferencesGroup({title:'Карта та сповіщення'})
        const names = regions.map(r => r.name)
        const region = new Adw.ComboRow({
            title:'Район або місто',
            model:Gtk.StringList.new(regions.map(r => r.label)),
            selected:Math.max(0, names.indexOf(settings.get_string('region')))
        })
        region.connect('notify::selected',() => {
            if (names[region.selected]) settings.set_string('region', names[region.selected])
        })
        group.add(region)
        for (const [key,title] of [['targets','Показувати повітряні цілі'],
            ['notifications','Сповіщати про зміну тривоги'],
            ['sound','Звуковий сигнал при загрозі або тривозі']]) {
            const row = new Adw.SwitchRow({title})
            settings.bind(key,row,'active',Gio.SettingsBindFlags.DEFAULT)
            group.add(row)
        }
        page.add(group)
        window.add(page)
    }
}
