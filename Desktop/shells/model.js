// Shared by the Plasma and Cinnamon widgets. Coordinates are in geo.json units.
function key(name) {
    return name.trim().replace(/[’ʼ]/g, "'").replace(/\s+/g, " ")
        .replace(/^м\. .*? та /, "").replace(/ (міська|сільська|селищна|територіальна)(?= )/g, "")
}

function alerts(data, source) {
    const levels = Object.create(null)
    function add(name, level) {
        if (typeof name !== "string" || !name.trim()) throw Error("region")
        const id = key(name)
        levels[id] = Math.max(levels[id] || 0, level)
    }
    try {
        if (source === "RadarUA") {
            const zones = data.mapZoneStates
            if (!zones || typeof zones !== "object" || Array.isArray(zones)) return null
            for (const id of Object.keys(zones)) {
                const z = zones[id]
                if (typeof z.alerted !== "boolean" && !z.level) return null
                const level = String(z.level).toLowerCase()
                add(id.split("|")[0], /^(orange|yellow)$/.test(level) ? 1 : z.alerted || level === "red" ? 2 : 0)
            }
        } else {
            const rows = source === "Dimap" && Array.isArray(data) ? data : data.alerts
            if (!Array.isArray(rows)) return null
            for (const row of rows) {
                if (source === "Dimap") {
                    if (row.alertType && row.alertType.toLowerCase() !== "air") continue
                    if (!/^(red|yellow|orange)$/i.test(row.color)) return null
                    add(row.region, row.color.toLowerCase() === "red" ? 2 : 1)
                } else {
                    if (!Array.isArray(row.activeAlerts) || !row.regionName) return null
                    for (const item of row.activeAlerts) {
                        if (!item.type) return null
                        if (item.type !== "AIR") continue
                        const list = item.activeAlertLevels || []
                        add(row.regionName, list.length && list.every(x => /^(yellow|orange)$/i.test(x.alertLevel)) ? 1 : 2)
                    }
                }
            }
        }
    } catch (error) { return null }
    return levels
}

function targets(rows, now) {
    if (!Array.isArray(rows)) return null
    const result = []
    for (const row of rows.slice(0, 1000)) {
        if (!row || (row.status && row.status !== "active")) continue
        const p = row.point || row.location || row
        const lat = Number(p.lat ?? p.latitude), lon = Number(p.lng ?? p.lon ?? p.longitude)
        if (!(Math.abs(lat) <= 85 && Math.abs(lon) <= 180)) continue
        const type = String(row.type || row.targetType || row.kind || row.title || "")
        if (/fpv|lancet|ланцет|molnia|молнія/i.test(type+" "+row.name+" "+row.title)) continue
        let time = row.lastSeen ?? row.updatedAt ?? row.lastUpdate ?? row.lastSeenAt ?? row.timestamp ?? row.time ?? now
        time = isFinite(Number(time)) ? Number(time) : Date.parse(time)
        if (time < 1e12) time *= 1000
        if (!(time > now - 300000 && time <= now + 60000)) continue
        const h = Number(row.bearing ?? row.course ?? row.direction ?? row.heading ?? row.azimuth)
        result.push({lat, lon, type, time, h: h >= 0 && h <= 360 ? h : -1,
                     count: Math.max(1, Math.min(999, Math.floor(Number(row.count) || 1)))})
    }
    return result
}

function merge(primary, secondary, radius, required) {
    const remaining = secondary.slice()
    const out = []
    for (const p of primary) {
        let best = radius, match = -1
        for (let i = 0; i < remaining.length; ++i) {
            const s = remaining[i]
            if (s.h >= 0 && p.h >= 0 && Math.abs((s.h-p.h+540)%360-180) >= 30) continue
            const km = 111.2*Math.hypot(p.lat-s.lat, (p.lon-s.lon)*Math.cos(p.lat*Math.PI/180))
            if (km < best) { best = km; match = i }
        }
        if (match < 0 && required) continue
        const item = Object.assign({}, p)
        if (match >= 0) {
            const other = remaining.splice(match, 1)[0]
            if (item.h < 0) item.h = other.h
            if (!item.type) item.type = other.type
        }
        out.push(item)
    }
    return out
}

function create(geo, selected, request, changed) {
    const shapes = geo.raions.concat(geo.cities)
    const samples = {}
    const busy = {}
    const state = {zoom: 1, x: 0, y: 0, selected, source: "", levels: null, updated: 0,
                   visible: true, points: null, active: true}
    state.reset = function() { state.zoom = 1; state.x = state.y = 0 }
    state.pan = function(dx,dy) {
        state.x = Math.min(0, Math.max(geo.width*(1-state.zoom), state.x + dx))
        state.y = Math.min(0, Math.max(geo.height*(1-state.zoom), state.y + dy))
    }
    state.wheel = function(x,y,steps) {
        const old = state.zoom
        state.zoom = Math.min(12, Math.max(1, old * Math.pow(1.25, steps)))
        state.pan((x-state.x)*(1-state.zoom/old), (y-state.y)*(1-state.zoom/old))
    }
    state.level = function(shape) {
        if (!state.levels) return -1
        let n = Math.max(state.levels[shape.id] || 0, state.levels[shape.state] || 0)
        for (const name of shape.places || []) n = Math.max(n, state.levels[name] || 0)
        return n
    }
    // Only compare valid readings for the same selection. Do not announce a
    // fallback feed's missing region as an all-clear.
    let lastArea, lastLevel
    state.transition = function() {
        if (!state.levels) return null
        const shape = shapes.find(s => s.name === state.selected)
        if (!shape) return null
        const level = state.level(shape)
        if (level === 0 && state.source !== "UkraineAlarm") return null
        const changed = lastArea === state.selected && lastLevel !== level
        lastArea = state.selected
        lastLevel = level
        return changed ? {message: state.selected+" · "+state.status()+" · "+state.source,
                          alarm: level > 0} : null
    }
    state.status = function() {
        const shape = shapes.find(s => s.name === state.selected)
        return ["Немає даних", "Немає позначки", "Загроза", "Тривога"][shape ? state.level(shape)+1 : 0]
    }
    state.hit = function(px,py) {
        const x = (px-state.x)/state.zoom, y = (py-state.y)/state.zoom
        for (let k=shapes.length-1; k>=0; --k) {
            let inside = false
            for (const r of shapes[k].rings) {
                for (let i=0,j=r.length-2; i<r.length; j=i,i+=2) {
                    if ((r[i+1]>y) !== (r[j+1]>y) &&
                        x < (r[j]-r[i])*(y-r[i+1])/(r[j+1]-r[i+1])+r[i]) inside = !inside
                }
            }
            if (inside) return shapes[k].name
        }
        return ""
    }
    function update() {
        const now = Date.now()
        if (now-state.updated>20000) { state.levels=null; state.source="" }
        function valid(name) {
            const s = samples[name]
            return s && s.rows && now-s.time<20000 ? s.rows.filter(t => now-t.time<300000) : null
        }
        const dm=valid("dm"), ua=valid("ua"), np=valid("np")
        state.points = dm ? merge(merge(dm, ua || [], 10, false), np || [], 15, false)
                          : ua && np ? merge(ua, np, 15, true) : null
        changed()
    }
    function fetch(id, url, done) {
        if (busy[id] || !state.active) return
        busy[id] = true
        request(url, function(data) {
            busy[id] = false
            if (state.active) done(data)
        })
    }
    function sample(id,rows) {
        const now = Date.now()
        samples[id] = {rows: targets(rows,now), time:now}
    }
    const sources = ["UkraineAlarm","Dimap","RadarUA"]
    const endpoints = ["https://map.ukrainealarm.com/api/v2/data/mapUpdate",
                       "https://api.dimap.live/api/alerts","https://radarua.com/api/alerts"]
    function load(index) {
        fetch("alerts",endpoints[index],function(data){
            if (!index) {
                const loc=data && data.locations
                sample("ua",loc ? [].concat(loc.targets || [],loc.targetsPoints || []) : null)
            }
            const levels = alerts(data,sources[index])
            if (!levels && index<2) { load(index+1); return }
            state.levels=levels
            state.updated=levels ? Date.now() : 0
            state.source=levels ? sources[index] : ""
            update()
        })
    }
    state.slow = function() {
        load(0)
        if (state.visible) fetch("np","https://neptun.in.ua/api/v1/threats",function(data){
            sample("np",data && data.threats); update()
        })
    }
    state.fast = function() {
        update()
        if (state.visible) fetch("dm","https://api.dimap.live/api/targets?_refresh="+Date.now(),function(data){
            sample("dm", Array.isArray(data) ? data : data && data.targets); update()
        })
    }
    state.draw = function(painter) {
        const colors=["#37485e","#ffc260","#fc5864"]
        let choice=null
        for (const s of shapes) {
            painter.path(s.rings,colors[state.level(s)] || "#293444","#152131",1)
            if (s.name===state.selected) choice=s
        }
        for (const s of geo.oblasts) painter.path(s.rings,null,"#9eaec1",1.35)
        if (choice) painter.path(choice.rings,null,"#edf4ff",3)
        if (!state.visible) return
        const p=geo.proj
        for (const t of state.points || []) {
            const r=t.lat*Math.PI/180
            const x=(t.lon+180)/360*256*p.g-p.ox
            const y=(1-Math.log(Math.tan(r)+1/Math.cos(r))/Math.PI)*128*p.g-p.oy
            painter.marker(x,y,t)
        }
    }
    return state
}
