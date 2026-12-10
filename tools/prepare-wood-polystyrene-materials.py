"""Author density-based wood, wood-panel and polystyrene library entries.

These are mass-estimation materials, not isotropic structural material models.
See doc/verification/20261206-wood-polystyrene-materials.md for source review.
"""
import argparse
import configparser
import uuid
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LANGUAGES = ('cs', 'en', 'de', 'fr', 'ru')
SWEDISH = 'https://www.swedishwood.com/wood-facts/about-wood/from-log-to-plank/properties-of-softwood/'
LWF = 'https://lwf.bayern.de/forsttechnik-holz/holzverwendung/172486/index.php'
CIRAD = 'https://cites.org/sites/default/files/timber_id_materials/files/E-TMT-SDP-010-12-R1-M-Tropical%20Timber%20Atlas.pdf'
EGGER = 'https://www.egger.com/en/building/range/products/osb3'
AUSTROTHERM = 'https://www.austrotherm.at/downloads/umwelt-und-nachhaltigkeitsdokumente'
XPS = 'https://www.austrotherm.at/fileadmin/user_upload/Austrotherm_AT_Preisliste_2026_web.pdf'
DIRECTORIES = {
    '07_wood': ('Dřevo', 'Wood', 'Holz', 'Bois', 'Древесина'),
    '07_wood/solid_timber': ('Masivní dřevo', 'Solid timber', 'Massivholz', 'Bois massif', 'Массивная древесина'),
    '07_wood/wood_based_panels': ('Deskové materiály na bázi dřeva', 'Wood-based panels', 'Holzwerkstoffplatten', 'Panneaux à base de bois', 'Древесные плиты'),
    '04_plastics/polystyrenes': ('Polystyreny', 'Polystyrenes', 'Polystyrole', 'Polystyrènes', 'Полистиролы'),
}
WOOD = [
    ('Spruce-MC12', 'Norway spruce (Picea abies)', 440, 'u=12%', SWEDISH),
    ('Pine-MC12', 'Scots pine (Pinus sylvestris)', 470, 'u=12%', SWEDISH),
    ('Oak-MC12-15', 'European oak (Quercus robur/petraea)', 710, 'u=12-15%', LWF),
    ('Beech-MC12', 'European beech (Fagus sylvatica)', 710, 'u=12%', CIRAD),
]
LABELS = {
    'MATERIAL_NAME': ('Materiál', 'Material', 'Material', 'Matériau', 'Материал'),
    'MASS_DENSITY': ('Hustota', 'Mass density', 'Massendichte', 'Masse volumique', 'Плотность'),
    'SOURCE_URL': ('Podklad hustoty', 'Density reference', 'Dichtequelle', 'Source de la masse volumique', 'Источник плотности'),
}
CONDITIONS = {
    'wood': (
        'Vlhkost dřeva; průměrná hustota pro odhad hmotnosti. Mechanické vlastnosti závisejí na směru vláken a nejsou zadány.',
        'Wood moisture content; mean density for mass estimation. Mechanical properties depend on grain direction and are not specified.',
        'Holzfeuchte; mittlere Dichte zur Massenschätzung. Mechanische Eigenschaften sind richtungsabhängig und nicht angegeben.',
        'Humidité du bois ; masse volumique moyenne pour estimer la masse. Les propriétés mécaniques dépendent du fil et ne sont pas définies.',
        'Влажность древесины; средняя плотность для оценки массы. Механические свойства зависят от направления волокон и не заданы.'),
    'osb': (
        'OSB/3: orientované dřevní třísky s pojivem. Referenční hustota pro odhad hmotnosti; upravte podle dodané desky. Pevnostní údaje nejsou zadány.',
        'OSB/3: oriented wood strands with binder. Reference density for mass estimation; adjust to the supplied panel. Strength properties are not specified.',
        'OSB/3: ausgerichtete Holzspäne mit Bindemittel. Bezugsdichte zur Massenschätzung; an die gelieferte Platte anpassen. Festigkeitswerte sind nicht angegeben.',
        'OSB/3 : lamelles de bois orientées avec liant. Masse volumique de référence pour estimer la masse ; adapter au panneau livré. Résistances non définies.',
        'OSB/3: ориентированная древесная стружка со связующим. Опорная плотность для оценки массы; уточните по поставленной плите. Прочность не задана.'),
    'foam': (
        'Pěnový polystyren se zvolenou objemovou hustotou pro odhad hmotnosti. Číslo rho neoznačuje pevnostní třídu.',
        'Polystyrene foam with a selected bulk density for mass estimation. The rho number does not denote a strength class.',
        'Polystyrol-Hartschaum mit gewählter Rohdichte zur Massenschätzung. Die rho-Zahl bezeichnet keine Festigkeitsklasse.',
        'Polystyrène expansé ou extrudé de masse volumique choisie pour estimer la masse. Le nombre rho ne désigne pas une classe de résistance.',
        'Вспененный полистирол с выбранной объёмной плотностью для оценки массы. Число rho не обозначает класс прочности.'),
}


def files():
    for folder, titles in DIRECTORIES.items():
        lines = ['[Directory]', 'Version=3', 'Kind=directory',
                 'Id=' + str(uuid.uuid5(uuid.NAMESPACE_URL, 'zima-cad:materials/' + folder)),
                 'PreventRemoval=true', 'PreventParameterEdit=false',
                 'AutoIndex=true', 'SubdirectoriesAsParts=true']
        lines += [f'Label\\{lang}={label}' for lang, label in zip(LANGUAGES, titles)]
        if folder != '07_wood':
            lines += ['Parameters=MATERIAL_NAME, MASS_DENSITY, CONDITION, SOURCE_URL']
            table_labels={**LABELS,'CONDITION':('Stav','Condition','Zustand','État','Состояние')}
            lines += ['', '[Parameters]']
            for key,labels in table_labels.items():
                lines += [f'{key}\\Label\\{lang}={label}' for lang,label in zip(LANGUAGES,labels)]
        yield folder + '/0000-index/metadata.ini', '\n'.join(lines) + '\n'
    rows = [('07_wood/solid_timber', *row, 'wood') for row in WOOD]
    rows += [('07_wood/wood_based_panels', 'OSB3-EN300-rho600', 'OSB/3 - 600 kg/m^3',
              600, 'EN 300; rho=600 kg/m^3', EGGER, 'osb')]
    rows += [('04_plastics/polystyrenes', f'EPS-rho{rho:03}', f'EPS - {rho} kg/m^3',
              rho, 'EN 13163', AUSTROTHERM, 'foam') for rho in (15, 20, 25, 30)]
    rows += [('04_plastics/polystyrenes', f'XPS-rho{rho:03}', f'XPS - {rho} kg/m^3',
              rho, 'EN 13164', XPS, 'foam') for rho in (30, 37)]
    for folder, stem, name, density, condition, source, kind in rows:
        lines = ['[Material]', f'Name = {name}', '', '[Properties]',
                 f'MASS_DENSITY = {density:.0f}', f'CONDITION = {condition}', f'SOURCE_URL = {source}',
                 '', '[PropertyUnits]', 'MASS_DENSITY = kg/m^3', '', '[ParameterDescriptions]']
        for key, labels in {**LABELS, 'CONDITION': CONDITIONS[kind]}.items():
            lines += [f'{key}\\{lang} = {label}' for lang, label in zip(LANGUAGES, labels)]
        yield folder + '/' + stem + '.matz', '\n'.join(lines) + '\n'


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--check', action='store_true')
    args = parser.parse_args()
    count = 0
    for relative, content in files():
        path = ROOT / 'config/materials' / relative
        if args.check:
            assert path.read_text(encoding='utf-8-sig') == content, relative
        else:
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text(content, encoding='utf-8')
        if path.suffix == '.matz':
            data = configparser.RawConfigParser()
            data.read_string(content)
            assert float(data['Properties']['MASS_DENSITY']) > 0
            assert set(data['Properties']) == {'mass_density', 'condition', 'source_url'}
            count += 1
    print(f'{count} density-based materials and {len(DIRECTORIES)} localized directories verified')


if __name__ == '__main__':
    main()
