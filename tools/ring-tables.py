"""Generate localized reference pages for the seated ring library."""
from html import escape
from pathlib import Path
import runpy

rings = runpy.run_path(str(Path(__file__).with_name('generate-ring-library.py')))
LANGS = rings['LANGS']
LABELS = {
    '6799': 'Třmenové pojistné kroužky|E-clips|Sicherungsscheiben für Wellen|Anneaux d’arrêt en E|Стопорные шайбы типа E|Pierścienie osadcze typu E|Anelli di arresto a E',
    '471': 'Pojistné kroužky pro hřídele|External circlips for shafts|Sicherungsringe für Wellen|Circlips extérieurs pour arbres|Стопорные кольца для валов|Pierścienie osadcze na wały|Anelli di arresto per alberi',
    '472': 'Pojistné kroužky pro díry|Internal circlips for bores|Sicherungsringe für Bohrungen|Circlips intérieurs pour alésages|Стопорные кольца для отверстий|Pierścienie osadcze do otworów|Anelli di arresto per fori',
    'lang': 'Jazyky|Languages|Sprachen|Langues|Языки|Języki|Lingue',
    'sources': 'Prameny|References|Quellen|Sources|Источники|Źródła|Fonti',
    'sizes': 'Vybrané velikosti|Selected sizes|Ausgewählte Größen|Tailles sélectionnées|Выбранные размеры|Wybrane rozmiary|Misure selezionate',
    'archive': 'Historické rozměry|Historical dimensions|Historische Maße|Dimensions historiques|Исторические размеры|Wymiary historyczne|Dimensioni storiche',
    'shaft': 'hřídel|shaft|Welle|arbre|вал|wał|albero',
    'bore': 'díra|bore|Bohrung|alésage|отверстие|otwór|foro',
    'groove': 'drážka|groove|Nut|gorge|канавка|rowek|gola',
    'width': 'šířka drážky|groove width|Nutbreite|largeur de gorge|ширина канавки|szerokość rowka|larghezza della gola',
    'edge': 'vzdálenost od čela|edge distance|Randabstand|distance au bord|расстояние до торца|odległość od czoła|distanza dal bordo',
    'thick': 'tloušťka|thickness|Dicke|épaisseur|толщина|grubość|spessore',
    'free': 'volný kroužek|free ring|entspannter Ring|circlip libre|свободное кольцо|pierścień swobodny|anello libero',
    'band': 'šířka kroužku|band width|Ringbreite|largeur de l’anneau|ширина кольца|szerokość pierścienia|larghezza dell’anello',
    'lug': 'výška oka|lug height|Ösenhöhe|hauteur de l’oreille|высота ушка|wysokość ucha|altezza dell’occhiello',
    'pliers': 'otvory pro kleště|plier holes|Zangenlöcher|trous pour pince|отверстия под щипцы|otwory na szczypce|fori per pinza',
    'outer': 'vnější průměr|outside diameter|Außendurchmesser|diamètre extérieur|наружный диаметр|średnica zewnętrzna|diametro esterno',
    'mouth': 'rozevření|opening|Öffnung|ouverture|ширина зева|rozwarcie|apertura',
    'steel': 'ocel|steel|Stahl|acier|сталь|stal|acciaio',
    'bronze': 'bronz|bronze|Bronze|bronze|бронза|brąz|bronzo',
    'envelope': 'obálka ok|lug envelope|Ösenhüllkreis|enveloppe des oreilles|огибающая ушек|obwiednia uszu|ingombro degli occhielli',
    'installed': (
        'Model zobrazuje kroužek usazený v drážce. Obrys je schematický. Hmotnost v kusovníku vychází z objemu ocelového modelu. Použitá označení rozměrů jsou v obou tabulkách stejná.|'
        'The model shows the ring seated in its groove. The contour is illustrative. The bill of materials uses the volume of the steel model to calculate mass. Both tables use the same dimension symbols.|'
        'Das Modell zeigt den in der Nut montierten Ring. Die Kontur ist schematisch. Die Stücklistenmasse ergibt sich aus dem Volumen des Stahlmodells. Beide Tabellen verwenden dieselben Maßzeichen.|'
        'Le modèle montre l’anneau monté dans la gorge. Le profil est schématique. La masse de la nomenclature est calculée à partir du volume du modèle en acier. Les deux tableaux utilisent les mêmes symboles.|'
        'Модель показывает кольцо в канавке. Контур схематический. Масса в спецификации рассчитана по объёму стальной модели. В обеих таблицах приняты одинаковые обозначения размеров.|'
        'Model przedstawia pierścień osadzony w rowku. Zarys jest poglądowy. Masa w zestawieniu części wynika z objętości modelu stalowego. Obie tabele używają tych samych oznaczeń wymiarów.|'
        'Il modello mostra l’anello montato nella gola. Il profilo è schematico. La massa in distinta si calcola dal volume del modello in acciaio. Le due tabelle usano gli stessi simboli.'),
    'clip': (
        'Třmenový kroužek se nasazuje radiálně. Velikost určuje průměr drážky d₂. Rozsah d₁ platí pro hřídel.|'
        'Fit the E-clip radially. The groove diameter d₂ determines its size. The range d₁ applies to the shaft.|'
        'Die Sicherungsscheibe wird radial montiert. Der Nutdurchmesser d₂ bestimmt die Größe. Der Bereich d₁ gilt für die Welle.|'
        'Le montage est radial. Le diamètre de gorge d₂ détermine la taille. La plage d₁ concerne l’arbre.|'
        'Шайбу устанавливают радиально. Размер определяет диаметр канавки d₂. Диапазон d₁ относится к валу.|'
        'Pierścień montuje się promieniowo. Rozmiar określa średnica rowka d₂. Zakres d₁ dotyczy wału.|'
        'Il montaggio è radiale. Il diametro della gola d₂ determina la misura. L’intervallo d₁ riguarda l’albero.'),
    'axial': (
        'Kroužek se nasazuje axiálně. Vybírej podle d₁. Pro usazení v sestavě použij d₂.|'
        'Install axially. Select by d₁ and use d₂ to seat the ring in the assembly.|'
        'Der Ring wird axial montiert. Nach d₁ auswählen und mit d₂ in der Baugruppe positionieren.|'
        'Montage axial. Choisir selon d₁ et positionner l’anneau dans l’assemblage avec d₂.|'
        'Монтаж осевой. Выбирайте по d₁, для установки в сборке используйте d₂.|'
        'Montaż osiowy. Dobierz według d₁ i użyj d₂ do osadzenia w złożeniu.|'
        'Montaggio assiale. Scegliere in base a d₁ e usare d₂ per posizionare l’anello nell’assieme.'),
    'note': (
        'Tabulky jsou informativní. Přímý ekvivalent ISO nebyl ověřen. Záměnnost ČSN a DIN, tolerance a únosnost ověř před výrobou v platné normě a u dodavatele.|'
        'For reference only. No direct ISO equivalent was verified. Check ČSN and DIN interchangeability, tolerances and load capacity against the current standard and supplier data before manufacture.|'
        'Nur zur Orientierung. Eine direkte ISO-Entsprechung ist nicht bestätigt. Austauschbarkeit nach ČSN und DIN, Toleranzen und Tragfähigkeit vor der Fertigung anhand der aktuellen Norm und der Herstellerangaben prüfen.|'
        'Données indicatives. Aucune équivalence ISO directe n’a été confirmée. Avant fabrication, vérifier l’interchangeabilité ČSN et DIN, les tolérances et la capacité de charge selon la norme en vigueur et les données du fournisseur.|'
        'Справочные данные. Прямой аналог ISO не подтверждён. Перед изготовлением проверьте взаимозаменяемость по ČSN и DIN, допуски и нагрузочную способность по действующему стандарту и данным поставщика.|'
        'Dane orientacyjne. Nie potwierdzono bezpośredniego odpowiednika ISO. Przed produkcją sprawdź zamienność ČSN i DIN, tolerancje i nośność według aktualnej normy oraz danych dostawcy.|'
        'Dati indicativi. Non è stato verificato un equivalente ISO diretto. Prima della produzione verificare intercambiabilità tra ČSN e DIN, tolleranze e portata con la norma vigente e i dati del fornitore.'),
    'correction': (
        'Hvězdička označuje opravu rozporného historického údaje podle katalogového srovnání. Ověř ji u dodavatele.|'
        'An asterisk marks a conflicting historical value corrected by catalogue comparison. Confirm it with the supplier.|'
        'Ein Stern markiert einen nach Katalogvergleich korrigierten historischen Wert. Beim Hersteller prüfen.|'
        'Un astérisque indique une valeur historique incohérente corrigée par comparaison avec le catalogue. À confirmer auprès du fournisseur.|'
        'Звёздочкой отмечено исправление противоречивых данных по каталогу. Уточните у поставщика.|'
        'Gwiazdka oznacza korektę sprzecznej wartości historycznej na podstawie katalogu. Potwierdź ją u dostawcy.|'
        'L’asterisco indica un dato storico incoerente corretto per confronto con il catalogo. Confermare con il fornitore.'),
}

DIN_MEDIA = {'471': '399916408', '472': '399918034', '6799': '399915336'}
INDEX = '../../../../0000-index/'


def label(key, lang):
    values = LABELS[key].split('|')
    assert len(values)==len(LANGS) and all(values)
    return values[LANGS.index(lang)]


def title(rows, lang):
    din, csn = rings['FAMILIES'][rows[0].folder][:2]
    return f'{label(din, lang)} — DIN {din} / ČSN 02 {csn[2:]}'


def page(rows, lang):
    def tr(key):
        return label(key, lang)

    def number(x):
        return f'{x:g}' if lang=='en' else f'{x:g}'.replace('.', ',')

    def nav(code):
        selected = ' aria-current="page"' if lang==code else ''
        return f'<a lang="{code}" hreflang="{code}" href="index_{code}.html"{selected}>{code.upper()}</a>'

    din, csn = rings['FAMILIES'][rows[0].folder][:2]
    clip = din=='6799'
    name = escape(title(rows, lang))
    heading_title = name.replace('ČSN 02 ', 'ČSN&nbsp;02&nbsp;').replace('DIN ', 'DIN&nbsp;')
    symbols = [('d₁','bore' if din=='472' else 'shaft'),('d₂','groove'),('s','thick'),
               ('m','width'),('n','edge')]
    symbols.extend([('a','mouth'),('D','outer')] if clip else [
        ('d₃','free'),('d₄','envelope'),('a','lug'),('b','band'),('d₅','pliers')])
    legend = ' · '.join(f'<b>{symbol}</b> {tr(term)}' for symbol,term in symbols)
    lines = ['<!doctype html>', f'<html lang="{lang}"><head><meta charset="utf-8">',
        '<meta name="viewport" content="width=device-width, initial-scale=1">',
        '<meta name="color-scheme" content="light dark">',
        f'<title>{name} · ZIMA-CAD</title>',
        f'<link rel="stylesheet" href="{INDEX}css/reference-tables.css">',
        f'<script defer src="{INDEX}js/reference-tables.js"></script>',
        '<style>@media print {th,td {padding: 3px 4px; font-size: 9pt} .table-scroll {overflow:visible;max-height:none}}</style>',
        '</head><body><main>', f'<header class="reference-header"><h1>{heading_title}</h1>',
        f'<nav aria-label="{tr("lang")}">'+' '.join(map(nav,LANGS))+'</nav>',
        f'<a class="reference-brand" href="https://zima-engineering.cz/"><img src="{INDEX}zima-engineering-logo.svg" alt="ZIMA Engineering"></a></header>',
        f'<p>{tr("clip" if clip else "axial")} <a href="#din">DIN {din}</a> · <a href="#csn">ČSN 02 {csn[2:]}</a></p>',
        f'<figure class="reference-figure reference-figure--wide"><img src="ring.svg" alt="{name}">',
        f'<figcaption>{legend}</figcaption></figure>',
        f'<p class="review-status">{tr("installed")} {tr("note")}</p>']
    for series in (din, csn):
        historic = series==csn
        group = [r for r in rows if r.series==series]
        heading = group[0].standard+' · '+tr('archive' if historic else 'sizes')+' · mm'
        if clip:
            headers = (['d₂ N11','d₁','s','D H13','a H10','m','n min.'] if historic else
                       ['d₂','d₁','s','D max.','a','m','n min.'])
            if historic:
                headers += [tr('steel')+' [g]',tr('bronze')+' [g]']
        else:
            headers = ['d₁','s h11' if historic else 's','d₂','m min.']
            if historic:
                headers.append('m max.')
            headers += ['n min.','d₃','a' if historic else 'a max.','b','d₅' if historic else 'd₅ min.']
            if historic:
                headers += ['d₄',tr('steel')+' [g]']
        anchor = 'csn' if historic else 'din'
        lines += [f'<h2 id="{anchor}">{heading}</h2>']
        if historic and clip:
            lines.append('<p>ČSN 02 2929 → ZIMA-CAD &nbsp; d₃ → d₁ · d₁ → d₂ · d₂ → D</p>')
        if historic and not clip:
            lines.append(f'<p>{tr("correction")}</p>')
            if series=='022930':
                lines.append(f'<p>* d₁ = 175 mm · d₂ = 175 → 170 mm<br>'
                             f'* d₁ = 200 mm · d₃ = {number(195.5)} → {number(190.5)} mm</p>')
            else:
                lines.append(f'<p>* d₁ = 21 / 22 mm · s = {number(1.2)} → 1 mm · m min. = {number(1.1)} mm</p>')
        if series=='022931':
            lines.append('<p>d₂ (d₁) · H11 (10–18 mm) · H12 (19–100 mm) · H13 (105–300 mm)</p>')
        lines += [f'<div class="table-scroll table-scroll--frozen" tabindex="0" role="region" aria-label="{heading}"><table>',
                  f'<caption>{heading}</caption>',
                  '<thead><tr>'+''.join(f'<th scope="col">{v}</th>' for v in headers)+'</tr></thead><tbody>']
        for r in group:
            if clip:
                cells = [number(r.size),number(r.host)+'–'+number(r.host_max),number(r.s),
                         number(r.free_diameter),number(r.a),number(r.m),number(r.n)]
                if historic:
                    cells[2] += ' ±'+number(r.s_tol)
                    cells += [number(r.steel_g),number(r.bronze_g)]
            else:
                values = [r.size,r.s,r.groove,r.m]+([r.m_max] if historic else [])
                values += [r.n,r.free_diameter,r.a,r.b,r.hole]
                if historic:
                    values += [r.envelope,r.steel_g]
                cells = list(map(number,values))
                if series=='022930' and r.size in (175,200):
                    cells[2 if r.size==175 else 6] += '*'
                if series=='022931' and r.size in (21,22):
                    cells[1] += '*'
            assert len(cells)==len(headers)
            lines.append(f'<tr title="{r.stem}.prtz"><th scope="row">{cells[0]}</th>'+
                         ''.join(f'<td class="formula">{v}</td>' for v in cells[1:])+'</tr>')
        lines.append('</tbody></table></div>')
    sources = [('DIN '+din+':2026-05', f'https://www.dinmedia.de/en/standard/din-{din}/{DIN_MEDIA[din]}'),
               ('Fasteners.eu',f'https://www.fasteners.eu/standards/din/{din}/')]
    if not clip:
        kind = 'External' if din=='471' else 'Internal'
        sources.append(('RoyMech', f'https://www.roymech.co.uk/Useful_Tables/Circlips/Circlips_{kind}.html'))
    if din=='471':
        sources.append(('TFA', 'https://tfa-be.com/wp-content/uploads/2020/01/DIN_471.pdf'))
    links = ' · '.join(f'<a href="{link}">{source}</a>' for source,link in sources)
    # Share the existing localized legal notice with the first pin family.
    donor = rings['PINS']['LIB']/'01-HARDENED/0000-index'/f'index_{lang}.html'
    notice = donor.read_text(encoding='utf-8').split('<footer>')[-1].split('</footer>')[0].split('<p>')[-1]
    assert 'GPL-3.0-or-later' in notice and notice.endswith('</p>')
    lines += [f'<footer>{tr("sources")} · {links}', '<p>'+notice+'</footer>', '</main></body></html>']
    return '\n'.join(lines)+'\n'


if __name__ == '__main__':
    for folder in rings['FAMILIES']:
        rows = [r for r in rings['variants']() if r.folder==folder]
        for lang in LANGS:
            dest = rings['LIB']/folder/'0000-index'/f'index_{lang}.html'
            dest.write_text(page(rows,lang), encoding='utf-8', newline='\n')
