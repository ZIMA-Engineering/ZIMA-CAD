"""Author factory wood, wood-panel and foam materials.

See doc/development/20261221-member-materials.md for the directional data,
axis conventions and limits of the elastic estimates.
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
MATERIAL_LANGUAGES = LANGUAGES + ('it', 'pl')
MATERIAL_LABELS = {
    'MATERIAL_NAME': LABELS['MATERIAL_NAME'] + ('Materiale', 'Materiał'),
    'MASS_DENSITY': LABELS['MASS_DENSITY'] + ('Densità', 'Gęstość'),
    'SOURCE_URL': LABELS['SOURCE_URL'] + ('Fonte della densità', 'Źródło gęstości'),
    'YOUNG_MODULUS': ('Youngův modul', 'Young’s modulus', 'Elastizitätsmodul', 'Module de Young', 'Модуль Юнга', 'Modulo di Young', 'Moduł Younga'),
    'SHEAR_MODULUS': ('Modul pružnosti ve smyku', 'Shear modulus', 'Schubmodul', 'Module de cisaillement', 'Модуль сдвига', 'Modulo di taglio', 'Moduł ścinania'),
    'POISSON_RATIO': ('Poissonovo číslo', 'Poisson’s ratio', 'Querkontraktionszahl', 'Coefficient de Poisson', 'Коэффициент Пуассона', 'Coefficiente di Poisson', 'Współczynnik Poissona'),
    'ELASTIC_SOURCE': ('Podklad tuhosti', 'Stiffness reference', 'Steifigkeitsquelle', 'Source de rigidité', 'Источник данных о жёсткости', 'Fonte della rigidezza', 'Źródło sztywności'),
}
CONDITIONS = {
    'wood': (
        'Orientační hodnoty pro pruty. 1 podél vláken, 2 radiálně, 3 tangenciálně.',
        'Representative member data. 1 longitudinal, 2 radial, 3 tangential.',
        'Richtwerte für Stäbe. 1 längs, 2 radial, 3 tangential.',
        'Valeurs indicatives pour barres. 1 longitudinal, 2 radial, 3 tangentiel.',
        'Ориентировочные данные стержня. 1 вдоль волокон, 2 радиально, 3 по касательной.',
        'Valori indicativi per aste. 1 longitudinale, 2 radiale, 3 tangenziale.',
        'Wartości orientacyjne dla prętów. 1 wzdłuż włókien, 2 promieniowo, 3 stycznie.',
    ),
    'osb': (
        'Pruty v rovině desky, tah a tlak. 1 hlavní osa, 2 vedlejší.',
        'In-plane axial reference. 1 major axis, 2 minor axis.',
        'Stäbe in Plattenebene, Zug und Druck. 1 Hauptachse, 2 Nebenachse.',
        'Traction et compression dans le plan. 1 axe fort, 2 axe faible.',
        'Растяжение и сжатие в плоскости. 1 главная ось, 2 поперечная.',
        'Trazione e compressione nel piano. 1 asse principale, 2 secondario.',
        'Rozciąganie i ściskanie w płaszczyźnie. 1 oś główna, 2 poprzeczna.',
    ),
    'eps': (
        'Odhad pro malá přetvoření EPS. Ověř vlastnosti výrobku.',
        'Small-strain EPS estimate. Verify the product data.',
        'EPS-Schätzung für kleine Dehnungen. Produktdaten prüfen.',
        'Estimation pour faibles déformations du PSE. Vérifier la fiche produit.',
        'Оценка для малых деформаций EPS. Сверьте данные изделия.',
        'Stima per piccole deformazioni EPS. Verificare i dati del prodotto.',
        'Oszacowanie dla małych odkształceń EPS. Sprawdź dane wyrobu.',
    ),
    'xps': (
        'Orientační XPS. 1 podél vytlačování, 2 napříč, 3 tloušťka.',
        'Indicative XPS. 1 extrusion, 2 transverse, 3 thickness.',
        'XPS-Richtwerte. 1 Extrusion, 2 quer, 3 Dicke.',
        'XPS indicatif. 1 extrusion, 2 travers, 3 épaisseur.',
        'Оценка XPS. 1 экструзия, 2 поперёк, 3 по толщине.',
        'XPS indicativo. 1 estrusione, 2 trasversale, 3 spessore.',
        'Orientacyjne XPS. 1 wytłaczanie, 2 poprzecznie, 3 grubość.',
    ),
}
HARDWOOD_ELASTIC = 'https://www.woodresearch.sk/wr/202002/15.pdf#page=4'
PINE_ELASTIC = 'https://www.traguiden.se/om-tra/materialet-tra/traets-egenskaper-och-kvalitet/mekaniska-egenskaper1/elasticitets--och-skjuvmodul/'
SPRUCE_ELASTIC = 'https://pure.tue.nl/ws/files/3236576/201010274.pdf#page=37'
OSB_ELASTIC = 'https://www.chadwicks.ie/media/supporting_document/8734_1_607984b74133c.pdf#page=5'
EPS_ELASTIC = 'https://michiganfoam.com/wp-content/uploads/2019/03/nchrp_w65.pdf#page=65'
XPS_ELASTIC = 'https://pmc.ncbi.nlm.nih.gov/articles/PMC7023555/'

# Principal Young's moduli, shear moduli 12/13/23 and Poisson ratios
# 12/13/23. Missing measurements remain absent from the material.
KEYS = ('YOUNG_MODULUS_1', 'YOUNG_MODULUS_2', 'YOUNG_MODULUS_3',
        'SHEAR_MODULUS_12', 'SHEAR_MODULUS_13', 'SHEAR_MODULUS_23',
        'POISSON_RATIO_12', 'POISSON_RATIO_13', 'POISSON_RATIO_23')
STIFFNESS = {
    'Spruce-MC12': (SPRUCE_ELASTIC, (10700, 710, 430, 500, 620, 23, 0.38, 0.51, 0.51)),
    'Pine-MC12': (PINE_ELASTIC, (16300, 1100, 570, 1160, 680, 70)),
    'Oak-MC12-15': (HARDWOOD_ELASTIC, (13000, 1500, 820, 880, 620)),
    'Beech-MC12': (HARDWOOD_ELASTIC, (14000, 2280, 1160, 1640, 1080)),
    'OSB3-EN300-rho600': (OSB_ELASTIC, (3800, 3000, None, 1080)),
    'XPS-rho030': (XPS_ELASTIC, (24.4, 15.9, 20.2, 7.26, 10.3, 8.55)),
    'XPS-rho037': (XPS_ELASTIC, (37.5, 23.5, 30.5, 12.1, 15.5, 13.5)),
}


def directional_properties(stem, density):
    if stem.startswith('EPS-'):
        young = 0.45 * density - 3
        return EPS_ELASTIC, {'YOUNG_MODULUS_1': young, 'SHEAR_MODULUS_12': round(young / 2.2, 8)}
    source, values = STIFFNESS[stem]
    return source, {key: v for key, v in zip(KEYS, values) if v is not None}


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
              rho, 'EN 13163', AUSTROTHERM, 'eps') for rho in (15, 20, 25, 30)]
    rows += [('04_plastics/polystyrenes', f'XPS-rho{rho:03}', f'XPS - {rho} kg/m^3',
              rho, 'EN 13164', XPS, 'xps') for rho in (30, 37)]
    for folder, stem, name, density, condition, source, kind in rows:
        ref, values = directional_properties(stem, density)
        lines = ['[Material]', f'Name = {name}', '', '[Properties]']
        lines += [f'{key} = {value}' for key, value in values.items()]
        lines += [f'ELASTIC_SOURCE = {ref}', f'MASS_DENSITY = {density:.0f}',
                  f'CONDITION = {condition}', f'SOURCE_URL = {source}', '', '[PropertyUnits]']
        labels = {key: MATERIAL_LABELS[key] for key in LABELS}
        for key in values:
            prefix, axis = key.rsplit('_', 1)
            unit = '1' if prefix == 'POISSON_RATIO' else 'MPa'
            lines.append(f'{key} = {unit}')
            labels[key] = [f'{text} {axis}' for text in MATERIAL_LABELS[prefix]]
        lines += ['MASS_DENSITY = kg/m^3', '', '[ParameterDescriptions]']
        labels['ELASTIC_SOURCE'] = MATERIAL_LABELS['ELASTIC_SOURCE']
        labels['CONDITION'] = CONDITIONS[kind]
        for key, translations in labels.items():
            lines += [f'{key}\\{lang} = {label}' for lang, label in zip(MATERIAL_LANGUAGES, translations, strict=True)]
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
            assert float(data['Properties']['YOUNG_MODULUS_1']) > 0
            assert float(data['Properties']['SHEAR_MODULUS_12']) > 0
            assert 'young_modulus' not in data['Properties']
            count += 1
    print(f'{count} directional materials and {len(DIRECTORIES)} localized directories verified')


if __name__ == '__main__':
    main()
