const Desklet = imports.ui.desklet
const {Clutter, GLib, Soup, St} = imports.gi

class AlertDesklet extends Desklet.Desklet {
    constructor(metadata, id) {
        super(metadata,id)
        const settings = new imports.ui.settings.DeskletSettings(this,metadata.uuid,id)
        this.settings = settings
        for (const key of ['region','targets','notifications','sound']) {
            settings.bind(key,'ua_'+key,() => {
                if (this.widget) this.widget.reload()
            })
        }
        this.widget = makeWidget({
            get: key => this['ua_'+key],
            set: (key,value) => {this['ua_'+key]=value},
            configure: () => this.configureDesklet(),
            notify: message => imports.ui.main.notify('UA Alert',message)
        })
        this.setContent(this.widget.actor)
        this.setHeader('UA Alert')
    }
    on_desklet_removed() {
        this.widget.stop()
        this.settings.finalize()
    }
}
function main(metadata,id) {
    return new AlertDesklet(metadata,id)
}
