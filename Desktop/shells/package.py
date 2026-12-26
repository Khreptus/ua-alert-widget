"""Build installable shell widgets using the repository's shared geography."""
from pathlib import Path
import json
import re
import shutil
import subprocess
import wave
import math
import struct
import sys
from collections import defaultdict

here = Path(__file__).resolve().parent
shared = here.parents[1] / 'Shared' / 'Resources'
output = Path(sys.argv[1]).resolve()
output.mkdir(parents=True, exist_ok=True)


def key(name):
    return re.sub(r' (міська|сільська|селищна|територіальна)(?= )', '', name.replace('’', "'").replace('ʼ', "'"))


geo = json.loads((shared / 'geo.json').read_text())
districts = defaultdict(list)
for item in json.loads((shared / 'hromady.json').read_text()):
    districts[key(item['name'])].append(key(item['raion']))
# Local alert zones are drawn over the district and hit-tested first.
for zone in json.loads((here.parent / 'local-zones.json').read_text()):
    geo['cities'].append(zone)
    for name in [zone['name'], *zone['aliases']]:
        districts.pop(key(name), None)
places = defaultdict(list)
for name, areas in districts.items():
    if len(areas) == 1:
        places[areas[0]].append(name)
for group in ['oblasts', 'raions', 'cities']:
    for shape in geo[group]:
        shape.pop('hi', None)
        shape['id'] = key(shape['name'])
        shape['state'] = key(shape.get('oblast', ''))
        shape['places'] = places.get(shape['id'], []) + shape.get('aliases', [])
data = json.dumps(geo, ensure_ascii=False, separators=(',', ':'))
folder = output / 'org.advascript.uaalert'
shutil.copytree(here / 'plasma', folder, dirs_exist_ok=True)
ui = folder / 'contents' / 'ui'
shutil.copy(here / 'model.js', ui)
# A short, self-contained chime for the optional alert sound.
with wave.open(str(ui / 'bell.wav'), 'wb') as bell:
    bell.setparams((1, 2, 22050, 0, 'NONE', ''))
    for hz in (659, 880):
        frames = [int(16500 * math.sin(math.pi*i/4410) * math.sin(2*math.pi*hz*i/22050))
                  for i in range(4410)]
        bell.writeframes(struct.pack('<4410h', *frames))
(ui / 'geo.js').write_text('.pragma library\nvar data = JSON.parse(\'' + data.replace("'", "\\'") + '\')\n')
shutil.make_archive(str(folder), 'zip', folder)
folder.with_suffix('.uaalert.zip').replace(output / 'UA-Alert.plasmoid')

for shell, entry in [('cinnamon','desklet.js'), ('gnome','extension.js')]:
    package = output / shell / 'ua-alert@advascript'
    shutil.copytree(here / shell, package, dirs_exist_ok=True)
    with (package / entry).open('a') as script:
        script.write('\nconst geoData = ' + data + '\n')
        for part in ['model.js', 'clutter.js']:
            script.write((here / part).read_text() + '\n')
    regions = sorted(({'label': (s.get('oblast') or 'Міста') + ' · ' + s['name'],
                       'name': s['name']} for s in geo['cities'] + geo['raions']),
                     key=lambda area: area['label'])
    if shell == 'cinnamon':
        shutil.copy(shared.parents[1] / 'docs/icon.png', package)
        schema = {
            'region': {'type': 'combobox', 'description': 'Район або місто', 'default': 'м. Київ',
                       'options': {s['label']: s['name'] for s in regions}},
            'targets': {'type': 'checkbox', 'description': 'Показувати повітряні цілі', 'default': True},
            'notifications': {'type': 'checkbox', 'description': 'Сповіщати про зміну тривоги', 'default': False},
            'sound': {'type': 'checkbox', 'description': 'Звуковий сигнал при загрозі або тривозі', 'default': False}
        }
        (package / 'settings-schema.json').write_text(json.dumps(schema, ensure_ascii=False))
    else:
        (package / 'regions.js').write_text('export const regions = ' + json.dumps(regions, ensure_ascii=False))
        subprocess.run(['glib-compile-schemas', '--strict', str(package / 'schemas')], check=True)
    shutil.make_archive(str(output / ('UA-Alert-' + shell)), 'zip',
                        package.parent if shell == 'cinnamon' else package)
