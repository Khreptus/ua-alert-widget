// Clutter drawing and event adapter shared by GNOME Shell and Cinnamon.
function makeWidget(prefs) {
    const actor = new St.DrawingArea({width:408,height:362,reactive:true,
        style:'background-color:#111926; border-radius:18px;'})
    const session = new Soup.Session({timeout:5})
    function request(url,done) {
        const msg = Soup.Message.new('GET',url)
        function parse(status,text) {
            let data = null
            try {
                if (status === 200 && text.length <= 8000000) data = JSON.parse(text)
            } catch (e) {}
            done(data)
        }
        if (session.send_and_read_async) {
            session.send_and_read_async(msg,GLib.PRIORITY_DEFAULT,null,(s,r) => {
                let bytes
                try { bytes = s.send_and_read_finish(r) } catch (err) { done(null); return }
                parse(msg.get_status(),new TextDecoder().decode(bytes.get_data()))
            })
        } else {
            session.queue_message(msg,(s,m) => parse(m.status_code,m.response_body.data))
        }
    }
    function report() {
        actor.queue_repaint()
        const change = m.transition()
        if (!change) return
        if (prefs.get('notifications')) prefs.notify(change.message)
        if (change.alarm && prefs.get('sound'))
            global.display.get_sound_player().play_from_theme('bell','UA Alert',null)
    }
    const m = create(geoData,prefs.get('region'),request,report)
    m.visible = prefs.get('targets')
    function reload() {
        m.selected = prefs.get('region')
        m.visible = prefs.get('targets')
        m.transition()
        actor.queue_repaint()
    }
    const scale = 368/geoData.width
    actor.connect('repaint', () => {
        const c=actor.get_context()
        function color(hex) {
            c.setSourceRGB(...[1,3,5].map(i => parseInt(hex.slice(i,i+2),16)/255))
        }
        function label(x,y,size,text,ink) {
            c.moveTo(x,y)
            color(ink || '#edf4ff')
            c.setFontSize(size)
            c.showText(text)
        }
        c.save()
        c.rectangle(20,60,368,246); c.clip()
        c.translate(20,60); c.scale(scale,scale)
        c.translate(m.x,m.y); c.scale(m.zoom,m.zoom)
        m.draw({
            path(rings,fill,stroke,width) {
                c.newPath()
                for (const ring of rings) {
                    c.moveTo(ring[0],ring[1])
                    for(let i=2;i<ring.length;i+=2) c.lineTo(ring[i],ring[i+1])
                    c.closePath()
                }
                if (fill) { color(fill); c.fillPreserve() }
                color(stroke); c.setLineWidth(width/m.zoom); c.stroke()
            },
            marker(x,y,t) {
                c.save(); c.translate(x,y); c.scale(1/m.zoom,1/m.zoom)
                c.save()
                if(t.h<0) c.arc(0,0,7,0,2*Math.PI)
                else {
                    c.rotate(t.h*Math.PI/180)
                    c.moveTo(0,-12); c.lineTo(10,9); c.lineTo(0,4); c.lineTo(-10,9); c.closePath()
                }
                color('#ffffff'); c.fillPreserve(); color('#111926'); c.setLineWidth(2); c.stroke()
                c.restore()
                if(t.count>1) label(12,0,18,'×'+t.count)
                c.restore()
            }
        })
        c.restore()
        label(20,26,16,m.selected)
        label(20,48,13,m.status(),m.status()==='Тривога'?'#fc5864':'#ffc260')
        const count = m.points ? m.points.reduce((n,t)=>n+t.count,0) : 'н/д'
        label(245,26,13,m.visible?'Цілі · '+count:'Цілі вимк.')
        label(336,26,13,'1×')
        label(373,27,20,'⚙')
        label(20,324,13,m.source ? (m.source==='UkraineAlarm'?'':'Резерв · ')+m.source+'  '+new Date(m.updated).toTimeString().slice(0,8) : 'Немає даних')
        label(20,345,12,'Не замінює офіційні сповіщення та сирени','#abbcd2')
        c.$dispose()
    })
    function point(event) {
        const [,x,y]=actor.transform_stage_point(...event.get_coords())
        return {x:(x-20)/scale,y:(y-60)/scale}
    }
    const inside = p => p.x>=0 && p.x<=geoData.width && p.y>=0 && p.y<=geoData.height
    actor.connect('scroll-event',(_,event)=>{
        const p=point(event)
        if (!inside(p)) return Clutter.EVENT_PROPAGATE
        const dir=event.get_scroll_direction()
        const steps=dir===Clutter.ScrollDirection.SMOOTH ? -event.get_scroll_delta()[1] :
            dir===Clutter.ScrollDirection.UP ? 1 : dir===Clutter.ScrollDirection.DOWN ? -1 : 0
        m.wheel(p.x,p.y,steps)
        actor.queue_repaint()
        return Clutter.EVENT_STOP
    })
    let last=null
    actor.connect('button-press-event',(_,event)=>{
        const p=point(event)
        if (event.get_button()===2 && inside(p)) last=p
        else if (event.get_button()===1) {
            if (inside(p)) {
                const name=m.hit(p.x,p.y)
                if (name) prefs.set('region',name)
            }
            else if (p.y<0 && p.x>635) prefs.configure()
            else if (p.y<0 && p.x>565) m.reset()
            else if (p.y<0 && p.x>395) prefs.set('targets',!m.visible)
            else return Clutter.EVENT_PROPAGATE
            reload()
        } else return Clutter.EVENT_PROPAGATE
        return Clutter.EVENT_STOP
    })
    actor.connect('motion-event',(_,event)=>{
        if(!last) return Clutter.EVENT_PROPAGATE
        if (!(event.get_state() & Clutter.ModifierType.BUTTON2_MASK)) {
            last=null
            return Clutter.EVENT_PROPAGATE
        }
        const p=point(event)
        m.pan(p.x-last.x,p.y-last.y)
        last=p
        actor.queue_repaint()
        return Clutter.EVENT_STOP
    })
    actor.connect('button-release-event',(_,event)=>{
        if (event.get_button()!==2) return Clutter.EVENT_PROPAGATE
        last=null
        return Clutter.EVENT_STOP
    })
    let tick=0
    m.slow(); m.fast()
    const timer=GLib.timeout_add(GLib.PRIORITY_DEFAULT,1000,()=>{
        m.fast()
        if (++tick%6===0) m.slow()
        return GLib.SOURCE_CONTINUE
    })
    return {actor,reload,stop() {
        if (!m.active) return
        m.active=false
        GLib.Source.remove(timer)
        session.abort()
    }}
}
