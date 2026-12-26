const assert = require("node:assert/strict")
const fs = require("node:fs")
const vm = require("node:vm")
const folder = process.argv[2]
const ui = folder + "/org.advascript.uaalert/contents/ui/"
const model = {}
vm.createContext(model)
vm.runInContext(fs.readFileSync(ui + "geo.js","utf8").replace(".pragma library",""),model)
vm.runInContext(fs.readFileSync(ui + "model.js","utf8"),model)
const urls = []
const map = model.create(model.data,"м. Київ",(url,done) => {
    urls.push(url)
    if (url.includes("radarua")) done({mapZoneStates:{"м. Київ|0":{alerted:true}}})
    else done(null)
},()=>{})
map.slow()
assert.equal(urls.length,4)
assert.equal(map.source,"RadarUA")
assert.equal(map.status(),"Тривога")
assert.equal(map.hit(315,110),"м. Київ")
map.wheel(315,110,3)
assert.equal(map.hit(315,110),"м. Київ")
map.pan(-50,15)
assert.equal(map.hit(265,125),"м. Київ")
map.wheel(265,125,200)
assert.equal(map.zoom,12)
map.wheel(265,125,-200)
assert.equal(map.x,0)
assert.equal(map.y,0)
assert.equal(map.zoom,1)
assert.equal(model.alerts({alerts:[]},"UkraineAlarm")["м. Київ"],undefined)
assert.equal(model.alerts({alerts:[{region:"A",color:"yellow"}]},"Dimap").A,1)
assert.equal(model.targets([{lat:50,lon:25,lastSeen:Date.now()-400000}],Date.now()).length,0)
let count=0
map.draw({path(){count++},marker(){}})
assert.ok(count>130)
new vm.Script(fs.readFileSync(folder+"/cinnamon/ua-alert@advascript/desklet.js","utf8"))

// Only changes to a known area's alert state generate a notification.
assert.equal(map.transition(),null)
map.levels = {}
assert.equal(map.transition(),null)
map.source = "UkraineAlarm"
assert.equal(map.transition().alarm,false)
map.levels = {"м. Київ":2}
assert.equal(map.transition().alarm,true)
assert.equal(map.transition(),null)
map.selected = "Полтавський район"
assert.equal(map.transition(),null)
const schema = JSON.parse(fs.readFileSync(folder+"/cinnamon/ua-alert@advascript/settings-schema.json"))
assert.equal(Object.values(schema.region.options).length,model.data.cities.length+model.data.raions.length)
assert.ok(Object.values(schema.region.options).includes(schema.region.default))
for (const name of ["notifications","sound","targets"]) assert.equal(schema[name].type,"checkbox")

const kharkiv = "м. Харків", lyptsi = "Липецька громада", district = "Харківський район"
assert.equal(map.hit(530.06,143.54),kharkiv)
assert.equal(map.hit(540.75,130.33),lyptsi)
assert.equal(map.hit(525.61,136.31),district)
for (const [name, expected] of [
    ["Липецька територіальна громада",[lyptsi]],
    ["м. Харків та Харківська територіальна громада",[kharkiv]],
    [kharkiv,[kharkiv]], [district,[district]],
    ["Харківська область",[kharkiv,lyptsi,district]]
]) {
    map.levels=model.alerts({alerts:[{regionName:name,activeAlerts:[{type:"AIR"}]}]},"UkraineAlarm")
    for(const area of [kharkiv,lyptsi,district]) {
        map.selected=area
        assert.equal(map.status(),expected.includes(area)?"Тривога":"Немає позначки")
    }
}

const nikopol = "м. Нікополь", nikopolDistrict = "Нікопольський район"
assert.equal(map.hit(460.19,281.06),nikopol)
assert.equal(map.hit(459.41,268.51),nikopolDistrict)
for (const [name, expected] of [
    ["м. Нікополь та Нікопольська територіальна громада",[nikopol]],
    ["Нікопольська міська громада",[nikopol]],
    [nikopol,[nikopol]], [nikopolDistrict,[nikopolDistrict]],
    ["Дніпропетровська область",[nikopol,nikopolDistrict]]
]) {
    map.levels=model.alerts({alerts:[{regionName:name,activeAlerts:[{type:"AIR"}]}]},"UkraineAlarm")
    for(const area of [nikopol,nikopolDistrict]) {
        map.selected=area
        assert.equal(map.status(),expected.includes(area)?"Тривога":"Немає позначки")
    }
}
