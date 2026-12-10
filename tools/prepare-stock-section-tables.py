"""Prepare stock tables from verified native candidates for the shared renderer.

Original vector illustrations are built from the nominal section outlines.
Only measured model properties are published; supplier catalogue discrepancies
remain in the reviewed source data rather than becoming native model values.
"""
import argparse
import html
import importlib.util
import json
import math
import os
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location('stock', ROOT/'tools/generate-stock-section-library.py')
stock = importlib.util.module_from_spec(spec)
spec.loader.exec_module(stock)
GROUPS = {
    '09-ANGLES/02-UNEQUAL-L': ('UA',),
    '11-I-SECTIONS/01-IPN': ('IPN',),
    '11-I-SECTIONS/02-IPE': ('IPE',),
    '11-I-SECTIONS/03-HEA': ('HEA',),
    '11-I-SECTIONS/04-HEB': ('HEB',),
    '11-I-SECTIONS/05-HEM': ('HEM',),
    '12-U-SECTIONS/01-UPN': ('UPN',),
    '12-U-SECTIONS/02-UPE': ('UPE',),
    '15-TEE': ('T',),
    '16-HOLLOW-SECTIONS/01-SHS': ('SHS',),
    '16-HOLLOW-SECTIONS/02-RHS': ('RHS',),
}
TITLES = {
    '15-TEE': ('Profily T', 'T sections', 'T-Profile', 'Profilés en T', 'Тавровые профили'),
    '16-HOLLOW-SECTIONS/01-SHS': ('Jekly čtvercové', 'Square hollow sections', 'Quadratische Hohlprofile', 'Profilés creux carrés', 'Квадратные полые профили'),
    '16-HOLLOW-SECTIONS/02-RHS': ('Jekly obdélníkové', 'Rectangular hollow sections', 'Rechteckige Hohlprofile', 'Profilés creux rectangulaires', 'Прямоугольные полые профили'),
}
for family, number in [('IPN', '01'), ('IPE', '02'), ('HEA', '03'), ('HEB', '04'), ('HEM', '05')]:
    TITLES[f'11-I-SECTIONS/{number}-{family}'] = (family,)*5


def rounded_path(points, radii, convert, scale):
    pieces = []
    for i, p in enumerate(points):
        previous, following = points[i-1], points[(i+1) % len(points)]
        a = (p[0]-previous[0], p[1]-previous[1])
        b = (following[0]-p[0], following[1]-p[1])
        a = tuple(v/math.hypot(*a) for v in a)
        b = tuple(v/math.hypot(*b) for v in b)
        turn = math.atan2(a[0]*b[1]-a[1]*b[0], a[0]*b[0]+a[1]*b[1])
        radius = radii.get(i, 0.)
        distance = radius*math.tan(abs(turn)/2)
        start = convert((p[0]-a[0]*distance, p[1]-a[1]*distance))
        end = convert((p[0]+b[0]*distance, p[1]+b[1]*distance))
        pieces.append((start, end, radius, turn))
    command = 'M'+','.join(f'{v:.4f}' for v in pieces[-1][1])
    for start, end, radius, turn in pieces:
        command += ' L'+','.join(f'{v:.4f}' for v in start)
        if radius:
            command += f' A{radius*scale:.4f},{radius*scale:.4f} 0 0 {int(turn < 0)} '+','.join(f'{v:.4f}' for v in end)
    return command+' Z', pieces


def diagram(row):
    family = row['family']
    points, radii = stock.section_geometry(family, row)
    minimum = tuple(min(p[i] for p in points) for i in (0, 1))
    maximum = tuple(max(p[i] for p in points) for i in (0, 1))
    width, height = (maximum[i]-minimum[i] for i in (0, 1))
    scale = 200/max(width, height)
    left = 200-width*scale/2
    def convert(p):
        return left+(p[0]-minimum[0])*scale, 290-(p[1]-minimum[1])*scale
    path, pieces = rounded_path(points, radii, convert, scale)
    if family in stock.HOLLOW_FAMILIES:
        t = row['t']
        inner = [(p[0]+(t if p[0] < 0 else -t), p[1]+(t if p[1] < 0 else -t)) for p in points]
        inside, inner_pieces = rounded_path(inner, {i: row['r1']-t for i in range(4)}, convert, scale)
        path += ' '+inside
    drawing = [f'<path d="{path}" fill="#e6e9ed" fill-rule="evenodd" stroke="#222" stroke-width="2"/>']
    def line(a, b, cls):
        drawing.append(f'<path class="{cls}" d="M{a[0]:.3f},{a[1]:.3f} L{b[0]:.3f},{b[1]:.3f}"/>')
    def text(x, y, label):
        drawing.append(f'<text x="{x:.3f}" y="{y:.3f}">{html.escape(label)}</text>')
    right, top = left+width*scale, 290-height*scale
    for x in (left, right): line((x, 294), (x, 341), 'e')
    line((left, 330), (right, 330), 'd')
    text(195, 322, 'a' if family == 'SHS' else 'b')
    for y in (top, 290): line((left-4, y), (49, y), 'e')
    line((60, top), (60, 290), 'd')
    text(38, (top+290)/2, 'a' if family in ('SHS', 'UA') else 'h')
    origin = convert((0, 0))
    line((left-15, origin[1]), (right+18, origin[1]), 'a')
    line((origin[0], 302), (origin[0], top-18), 'a')
    text(right+20, origin[1]+5, 'X')
    text(origin[0]-20, top-20, 'Y')
    center = convert(stock.model_section_integrals(row)[1])
    line((center[0]-13, center[1]), (center[0]+13, center[1]), 'a')
    line((center[0], center[1]-13), (center[0], center[1]+13), 'a')
    drawing.append(f'<circle cx="{center[0]:.3f}" cy="{center[1]:.3f}" r="2.5" fill="#222"/>')
    text(center[0]+8, center[1]-9, 'G')
    # Leaders terminate on the real circular arc, using its tangent midpoint.
    expressions = stock.coordinates(family, row)[1]
    def arc_midpoint(piece):
        start, end, radius, turn = piece
        # Arc midpoint from its chord and signed sagitta in screen coordinates.
        dx, dy = end[0]-start[0], end[1]-start[1]
        chord = math.hypot(dx, dy)
        sagitta = radius*scale*(1-math.cos(abs(turn)/2))
        sign = 1 if turn > 0 else -1
        return ((start[0]+end[0])/2-dy/chord*sagitta*sign,
                (start[1]+end[1])/2+dx/chord*sagitta*sign)
    targets = {}
    for i, name in expressions.items():
        target = arc_midpoint(pieces[i])
        if name not in targets or target[0] > targets[name][0]:
            targets[name] = target
    if family in stock.HOLLOW_FAMILIES:
        targets['r2'] = arc_midpoint(inner_pieces[2])
        targets['r1'] = arc_midpoint(pieces[2])
    for number, (name, target) in enumerate(sorted(targets.items(), key=lambda item:item[1][1])):
        label = (350, 130+number*45)
        text(*label, name.replace('1', '₁').replace('2', '₂'))
        line((label[0]-5, label[1]-5), target, 'l')
    if family in ('IPE', 'HEA', 'HEB', 'HEM', 'IPN', 'UPN', 'UPE'):
        y = 0
        x1, x2 = (-row['s']/2, row['s']/2) if family in ('IPE', 'HEA', 'HEB', 'HEM', 'IPN') else (0, row['s'])
        line(convert((x1, y)), convert((x2, y)), 'd')
        spt = convert(((x1+x2)/2, y))
        text(spt[0]+12, spt[1]+22, 's')
    # Thickness at the nominal measurement station, not at a tapered toe.
    if family in ('IPE', 'HEA', 'HEB', 'HEM', 'IPN', 'UPN', 'UPE'):
        x = row['b']/4 if family in ('IPE', 'HEA', 'HEB', 'HEM', 'IPN') else (
            (row['b']+row['s'])/2 if family == 'UPN' and row['flange_slope']==.05 else row['b']/2)
        y, t = -row['h']/2, row['t']
    elif family == 'T': x, y, t = row['b']/4, 0, row['s']
    elif family == 'UA': x, y, t = row['b']*.7, 0, row['t']
    else: x, y, t = 0, minimum[1], row['t']
    line(convert((x, y)), convert((x, y+t)), 'd')
    tp = convert((x, y+t/2))
    text(tp[0]+12, tp[1]-5, 's' if family == 'T' else 't')
    drawing += ['<path class="o" d="M450 110H710V290H450Z"/>',
        '<path class="a" d="M434 200H726"/>',
        '<path class="e" d="M450 294V340 M710 294V340"/>',
        '<path class="d" d="M450 330H710"/>', '<text x="573" y="322">L</text>',
        '<text x="520" y="75">'+html.escape(family)+'</text>']
    return '''<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 760 370">
<!-- Original ZIMA Engineering schematic; GPL-3.0-or-later. -->
<rect width="760" height="370" fill="white"/>
<defs><marker id="arrow" markerWidth="7" markerHeight="7" refX="3" refY="3" orient="auto-start-reverse"><path d="M0 0L6 3L0 6Z" fill="#222"/></marker></defs>
<style>text{font:18px Arial,sans-serif;fill:#111}.o{fill:none;stroke:#222;stroke-width:2}.a{fill:none;stroke:#888;stroke-width:1;stroke-dasharray:9 4 2 4}.e{fill:none;stroke:#888;stroke-width:1}.d{fill:none;stroke:#222;stroke-width:1;marker-start:url(#arrow);marker-end:url(#arrow)}.l{fill:none;stroke:#222;stroke-width:1;marker-end:url(#arrow)}</style>
'''+ '\n'.join(drawing)+'\n</svg>\n'


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--manifest', type=Path, required=True)
    parser.add_argument('--data', type=Path, default=ROOT/'tools/data/remaining-tables.json')
    args = parser.parse_args()
    rows = json.loads(args.manifest.read_text(encoding='utf-8'))
    data = json.loads(args.data.read_text(encoding='utf-8'))
    labels = data['labels']
    labels['stock_section'] = ['Profil', 'Section', 'Profil', 'Profilé', 'Профиль']
    labels['stock_standard'] = ['Norma', 'Standard', 'Norm', 'Norme', 'Стандарт']
    labels['stock_review'] = ['Jmenovité rozměry podle uvedené normy EN.',
        'Nominal dimensions according to the stated EN standard.',
        'Nennmaße nach der angegebenen EN-Norm.',
        'Dimensions nominales selon la norme EN indiquée.',
        'Номинальные размеры по указанному стандарту EN.']
    labels['stock_native'] = ['Nativní modely: S235, délka L = 1000 mm, rozměry řízené relacemi. Délku lze změnit; název souboru zůstává původní.',
        'Native models: S235, length L = 1000 mm, dimensions driven by Relations. Length is editable; the filename retains its initial size.',
        'Native Modelle: S235, Länge L = 1000 mm, Maße durch Relationen gesteuert. Die Länge ist änderbar; der Dateiname behält die Ausgangsgröße.',
        'Modèles natifs : S235, longueur L = 1000 mm, cotes pilotées par relations. La longueur est modifiable ; le nom du fichier conserve les dimensions initiales.',
        'Нативные модели: S235, длина L = 1000 мм, размеры управляются зависимостями. Длина изменяется; имя файла сохраняет исходный размер.']
    labels['stock_nominal_radii'] = ['Poloměry jsou jmenovité hodnoty pro výpočet průřezu; skutečný výrobek podléhá výrobním tolerancím.',
        'Radii are nominal values for section-property calculations; the actual product is subject to manufacturing tolerances.',
        'Radien sind Nennwerte zur Berechnung der Querschnittswerte; das tatsächliche Produkt unterliegt Fertigungstoleranzen.',
        'Les rayons sont nominaux pour le calcul des caractéristiques de section ; le produit réel est soumis aux tolérances de fabrication.',
        'Радиусы являются номинальными для расчёта характеристик сечения; фактическое изделие имеет производственные допуски.']
    labels['stock_hollow'] = ['Jedna středová skica a tenkostěnné tažení dovnitř; vnitřní poloměr r₂ = r₁ − t. Pro výpočet průřezu podle EN 10219-2 používáme jmenovité r₁ = 2t do 6 mm, 2,5t nad 6 do 10 mm, 3t nad 10 mm.',
        'One centered Sketch and inward thin extrusion; inner radius r₂ = r₁ − t. Section-property calculations for EN 10219-2 use nominal r₁ = 2t up to 6 mm, 2.5t above 6 up to 10 mm, 3t above 10 mm.',
        'Eine zentrierte Skizze und dünnwandige Extrusion nach innen; Innenradius r₂ = r₁ − t. Für Querschnittswerte nach EN 10219-2 verwenden wir nominal r₁ = 2t bis 6 mm, 2,5t über 6 bis 10 mm, 3t über 10 mm.',
        'Une esquisse centrée et une extrusion mince vers l’intérieur ; rayon intérieur r₂ = r₁ − t. Le calcul des caractéristiques selon EN 10219-2 utilise les valeurs nominales r₁ = 2t jusqu’à 6 mm, 2,5t au-delà de 6 jusqu’à 10 mm, 3t au-delà de 10 mm.',
        'Один эскиз в центре и тонкостенное вытягивание внутрь; внутренний радиус r₂ = r₁ − t. Для расчёта характеристик по EN 10219-2 используются номинальные r₁ = 2t до 6 мм, 2,5t свыше 6 до 10 мм, 3t свыше 10 мм.']
    data['sources']['stock_radius_conventions'] = dict(
        url='https://www.steelforlifebluebook.co.uk/explanatory-notes/ec3-ukna/properties',
        label='Steel for Life · Section properties')
    illustration_root = ROOT/'config/lib/03-ENGINEERING-TABLES/0000-index/diagrams'
    for directory, families in GROUPS.items():
        selected = [r for f in families for r in rows if r['family'] == f]
        assert selected and all(any(r['family']==f for r in selected) for f in families), directory
        path = '15-SEMI-FINISHED/'+directory
        title = 'directory_'+path
        if directory in TITLES: labels[title] = list(TITLES[directory])
        page = next((p for p in data['pages'] if p['path']==path), None)
        if page is None:
            page = dict(path=path, title=title)
            data['pages'].append(page)
        headers = ['stock_section', 'stock_standard']
        keys = list(dict.fromkeys(k for f in families for k in stock.FAMILY_PARAMETERS[f] if k!='L'))
        for key in keys:
            labels['stock_dim_'+key] = [key.replace('1','₁').replace('2','₂')+' [mm]']*5
            headers.append('stock_dim_'+key)
        headers += ['equal_angle_A', 'equal_angle_q']
        page.update(headers=headers, rows=[[r['designation'], r['standard'], *[format(r[k], '.12g') if k in r else '—' for k in keys],
            format(r['area_mm2']/100, '.3f'), format(r['mass_kg']*1000/r['L'], '.3f')] for r in selected],
            sections=[], notes=['stock_nominal_radii', 'stock_native', 'equal_angle_mass_note'],
            sources=[], freeze_header=True, review='stock_review', figures=[],
            figures_side_by_side=len(families)>1, figures_wrap=len(families)>1)
        if families[0] in stock.HOLLOW_FAMILIES: page['notes'].append('stock_hollow')
        if families[0] in (*stock.HOLLOW_FAMILIES, 'UA'): page['sources'].append('stock_radius_conventions')
        for family in families:
            preferred = dict(IPE='IPE 200', IPN='IPN 200', HEA='HEA 200', HEB='HEB 200',
                HEM='HEM 300', UPN='UPN 160', UPE='UPE 160', T='T 100',
                UA='UA 100x65x7', SHS='SHS 60x60x4', RHS='RHS 100x60x4')
            example = next(r for r in selected if r['designation']==preferred[family])
            illustration = 'stock-'+family.lower()+'.svg'
            (illustration_root/illustration).write_text(diagram(example), encoding='utf-8')
            caption = 'stock_figure_'+family
            labels[caption] = [family+' · '+q for q in ('Průřez, rozměry, těžiště G a délka L.',
                'Section, dimensions, centroid G and length L.', 'Querschnitt, Maße, Schwerpunkt G und Länge L.',
                'Section, dimensions, centre de gravité G et longueur L.', 'Сечение, размеры, центр тяжести G и длина L.')]
            figure_path = os.path.relpath(illustration_root/illustration,
                ROOT/data['root']/path/'0000-index').replace('\\', '/')
            page['figures'].append(dict(path=figure_path,
                caption=caption, wide=True, aspect_ratio=[760,370]))
            for number, row in enumerate(r for r in selected if r['family']==family):
                key = 'stock_source_'+family+'_'+str(number)
                data['sources'][key] = dict(url=row['source_url'], label='Ferona · '+row['designation'])
                # Retain row provenance in the reviewed dataset. Public stock
                # tables identify the standard, without supplier footer links.
    args.data.write_text(json.dumps(data, ensure_ascii=False, indent=2)+'\n', encoding='utf-8')
    print(f'Prepared {len(GROUPS)} stock pages; run the shared reference-table renderer and inspect all diagrams.')


if __name__ == '__main__':
    main()
