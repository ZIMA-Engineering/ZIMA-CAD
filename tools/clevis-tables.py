"""Build the seven-language catalogue and verify links to the native clevis pins."""
import argparse
import configparser
from datetime import datetime, timezone
import hashlib
import json
from pathlib import Path
import runpy
import shutil

pins = runpy.run_path(str(Path(__file__).with_name('generate-clevis-library.py')))
ROOT, LIB, LANGS = (pins[k] for k in ('ROOT','LIB','LANGS'))
update_ini = runpy.run_path(str(ROOT/'tools/install-fastener-library.py'))['update_ini']
INDEX = '../../../../0000-index/'
TITLES = [
    'Čepy s hlavou|Headed clevis pins|Bolzen mit Kopf|Axes à tête|Пальцы с головкой|Sworznie z łbem|Perni con testa',
    'Čepy bez hlavy|Headless clevis pins|Bolzen ohne Kopf|Axes sans tête|Пальцы без головки|Sworznie bez łba|Perni senza testa',
    'Čepy podle starších ČSN|Legacy ČSN pins|Bolzen nach älteren ČSN|Axes des anciennes normes ČSN|Пальцы по прежним ČSN|Sworznie według dawnych ČSN|Perni secondo le precedenti ČSN']
MODELS = 'Délky modelů|Model lengths|Modelllängen|Longueurs des modèles|Длины моделей|Długości modeli|Lunghezze dei modelli'
TOLERANCE = 'Mezní úchylky délky|Length tolerances|Längentoleranzen|Tolérances de longueur|Допуски длины|Tolerancje długości|Tolleranze sulla lunghezza'
NOTE = ('A bez díry, B s dírou pro závlačku u každého volného konce. Sražení je zjednodušené.|'
        'A has no holes. B has a split pin hole at each free end. End chamfers are simplified.|'
        'A ohne Loch, B mit Splintloch an jedem freien Ende. Vereinfachte Fasen.|'
        'A sans trou, B avec trou de goupille à chaque extrémité libre. Chanfreins simplifiés.|'
        'A без отверстий, B с отверстием под шплинт на каждом свободном конце. Фаски упрощены.|'
        'A bez otworów, B z otworem na zawleczkę na każdym wolnym końcu. Uproszczone fazy.|'
        'A senza fori, B con foro per coppiglia a ogni estremità libera. Smussi semplificati.')
PLAIN = ('Modely pouze pro hladké čepy bez sražení. Ostatní rozměry jsou historické.|'
         'Models cover plain pins with square ends only. Other dimensions are historical.|'
         'Modelle nur für glatte Bolzen ohne Fase. Übrige Maße sind historisch.|'
         'Modèles limités aux axes lisses sans chanfrein. Autres dimensions historiques.|'
         'Модели только для гладких пальцев без фасок. Прочие размеры архивные.|'
         'Modele tylko dla sworzni gładkich bez faz. Inne wymiary są archiwalne.|'
         'Modelli solo per perni lisci senza smussi. Le altre dimensioni sono storiche.')


def comparison(headed):
    """Keep the two ISO forms legible at File Manager tile size."""
    svg = ['<svg xmlns="http://www.w3.org/2000/svg" width="360" height="236" viewBox="0 0 360 236">',
           '<rect width="360" height="236" rx="8" fill="#ffffff"/>',
           '<path d="M16 118H344" stroke="#cfdee3" stroke-width="2"/>']
    for form, y in (('A', 59), ('B', 177)):
        svg.extend([f'<g transform="translate(0 {y})">',
                    f'<text x="30" y="12" text-anchor="middle" fill="#005776" font-family="sans-serif" font-size="35" font-weight="bold">{form}</text>',
                    '<g fill="#cfe9f1" stroke="#203648" stroke-width="3" stroke-linejoin="round">'])
        if headed:
            svg.append('<path d="M65 -45H92V45H65Z M92 -31H322L330 -23V23L322 31H92Z"/>')
        else:
            svg.append('<path d="M65 -23L73 -31H322L330 -23V23L322 31H73L65 23Z"/>')
        holes = [] if form == 'A' else ([288] if headed else [107, 288])
        for x in holes:
            svg.append(f'<circle cx="{x}" cy="0" r="15" fill="white" stroke="#006686" stroke-width="4"/>')
        svg.append('</g><g stroke="#537d8e" stroke-width="1.5" stroke-dasharray="14 4 3 4"><path d="M54 0H343"/>')
        for x in holes:
            svg.append(f'<path d="M{x} -41V41"/>')
        svg.append('</g></g>')
    return '\n'.join([*svg, '</svg>', ''])


def diagram(folder):
    headed,plain = folder=='01-HEADED',folder=='03-CSN'
    svg = ['<svg xmlns="http://www.w3.org/2000/svg" width="960" height="320" viewBox="0 0 960 320">',
           '<rect width="960" height="320" rx="8" fill="white"/>',
           '<defs><marker id="arrow" markerWidth="7" markerHeight="6" refX="7" refY="3" orient="auto-start-reverse"><path d="M0 0L7 3L0 6Z" fill="#006789"/></marker></defs>',
           '<g fill="#d2eaf0" stroke="#203648" stroke-width="2.3" stroke-linejoin="round">']
    def circle(x,r,fill):
        svg.append(f'<circle cx="{x}" cy="154" r="{r}" fill="{fill}"/>')
    if headed:
        svg.append('<path d="M97 70H139V238H97Z"/>')
    profile = 'M139 98H699V210H139Z' if plain else 'M139 98H688L699 109V199L688 210H139Z' if headed else 'M139 109L150 98H688L699 109V199L688 210H150L139 199Z'
    svg.append(f'<path d="{profile}"/>')
    circle(851,84 if headed else 56,'#d2eaf0')
    if headed:
        circle(851,56,'#eaf6fa')
    if not plain:
        circle(851,45,'#eaf6fa')
        for x in ([654] if headed else [184,654]):
            circle(x,14,'white')
            svg.append(f'<path d="M{x} 87V222" stroke="#006789" stroke-width="1" stroke-dasharray="14 4 2 4"/>')
        svg.append('<path d="M688 98V210" stroke-width="1.5"/>')
        if not headed:
            svg.append('<path d="M150 98V210" stroke-width="1.5"/>')
    svg += ['</g><g stroke="#006789" stroke-width="1.25" fill="none">',
            '<path d="M70 154H736M749 154H952M851 50V258" stroke-dasharray="18 4 3 4"/>']
    def dim(a,b,c,d,ext,x,y,text):
        svg.append(f'<path d="{ext}"/><path d="M{a} {b}L{c} {d}" marker-start="url(#arrow)" marker-end="url(#arrow)"/>')
        svg.append(f'<text x="{x}" y="{y}" text-anchor="middle" fill="#006789" stroke="none" font-family="Arial" font-size="21">{text}</text>')
    dim(139,282,699,282,'M139 240V289M699 203V289',419,273,'l')
    dim(726,98,726,210,'M693 98H733M693 210H733',746,142,'Ød')
    if headed:
        dim(97,42,139,42,'M97 66V35M139 66V35',118,33,'k')
        dim(63,70,63,238,'M93 70H56M93 238H56',33,142,'Ødₖ')
    if not plain:
        dim(654,42,699,42,'M654 86V35M699 103V35',676,33,'lₑ')
        dim(555,140,555,168,'M650 140H548M650 168H548',520,145,'Ød₁')
        if not headed:
            dim(139,42,184,42,'M139 103V35M184 86V35',161,33,'lₑ')
    svg.append('</g></svg>')
    return '\n'.join(svg)+'\n'


def title(i,lang):
    return TITLES[i].split('|')[LANGS.index(lang)]+[' · ISO 2341',' · ISO 2340',''][i]


def page(folder,rows,lang):
    i = list(pins['FAMILIES']).index(folder)
    tr = lambda label: label.split('|')[LANGS.index(lang)]
    number = lambda n: f'{n:g}' if lang=='en' else f'{n:g}'.replace('.',',')
    name = title(i,lang)
    source = json.loads((ROOT/'tools/data/remaining-source-tables.json').read_text(encoding='utf-8'))
    matrix = source['07-PINS-RETAINERS-DOWELS/01-CLEVIS/'+folder]['tables'][-1]
    out = ['<!doctype html>', f'<html lang="{lang}"><head><meta charset="utf-8">',
           '<meta name="viewport" content="width=device-width, initial-scale=1">',
           '<meta name="color-scheme" content="light dark">',
           f'<title>{name} · ZIMA-CAD</title>',
           f'<link rel="stylesheet" href="{INDEX}css/reference-tables.css">',
           f'<script defer src="{INDEX}js/reference-tables.js"></script>',
           '<style>@media print {th,td {padding:2px 3px;font-size:8pt} .table-scroll {overflow:visible;max-height:none}}</style>',
           '</head><body><main>', f'<header class="reference-header"><h1>{name}</h1><nav>',
           ' '.join(f'<a lang="{l}" hreflang="{l}" href="index_{l}.html"'+(' aria-current="page"' if l==lang else '')+f'>{l.upper()}</a>' for l in LANGS),
           f'</nav><a class="reference-brand" href="https://zima-engineering.cz/"><img src="{INDEX}zima-engineering-logo.svg" alt="ZIMA Engineering"></a></header>',
           f'<p class="review-status">{tr(PLAIN if i==2 else NOTE)}</p>',
           f'<figure class="reference-figure reference-figure--wide"><img src="pin.svg" alt="{name}">',
           f'<figcaption>{name} · {"ČSN 02 2101" if i==2 else "B"} · mm</figcaption></figure>']
    if i!=2:
        out.append(f'<p><b>{tr(TOLERANCE)} [mm]</b> · l ≤ 10 → ±{number(.25)} · 10 &lt; l ≤ 50 → ±{number(.5)} · l &gt; 50 → ±{number(.75)}</p>')
    else:
        out.append('<p>ČSN 02 2101 · 02 2102 · 02 2106 · 02 2107 · 02 2108</p>')
    headers = [['d h11','dₖ','c','e','k','lₑ','d₁ H13','r','l','Gₕ [g]','G₁ [g/mm]'],
               ['d h11','c max','lₑ','d₁ H13','l','g/mm'],
               ['d','c max','d₁ H11','b','lₑ','d₁ H14','R','l','lₕ','g/mm']][i]+[tr(MODELS)+' [mm]']
    out += [f'<div class="table-scroll table-scroll--frozen" tabindex="0" role="region" aria-label="{name}"><table>',
            f'<caption>{name} · mm</caption>', '<thead><tr>'+''.join(f'<th scope="col">{h}</th>' for h in headers)+'</tr></thead><tbody>']
    for row in matrix[1:]:
        def cell(s):
            s = s.replace(' až ','–').replace('přes ','&gt; ')
            return (s.replace(',','.') if lang=='en' else s) or '—'
        lengths = sorted({r.length for r in rows if r.d==float(row[0].replace(',','.'))})
        assert lengths and len(row)+1==len(headers)
        values = list(map(cell,row[1:]))+[' · '.join(map(number,lengths))]
        out.append(f'<tr><th scope="row">{cell(row[0])}</th>'+''.join(f'<td>{x}</td>' for x in values)+'</tr>')
    donor = pins['PINS']['LIB']/'01-HARDENED/0000-index'/f'index_{lang}.html'
    notice = donor.read_text(encoding='utf-8').split('<footer>')[-1].split('</footer>')[0].split('<p>')[-1]
    assert 'GPL-3.0-or-later' in notice
    ref = '' if i==2 else f'<a href="https://www.iso.org/standard/{7178 if i==0 else 7176}.html">ISO {2341-i}:1986</a>'
    out += ['</tbody></table></div>',f'<footer>{ref}<p>{notice}</footer></main></body></html>']
    return '\n'.join(out)+'\n'


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--install',nargs='+',type=Path)
    parser.add_argument('--draw',type=Path)
    args = parser.parse_args()
    if not __debug__:
        raise ValueError('Enable assertions')
    if args.draw:
        args.draw.mkdir(exist_ok=True,parents=True)
        for folder in pins['FAMILIES']:
            (args.draw/(folder+'.svg')).write_text(diagram(folder),encoding='utf-8',newline='\n')
        return
    records,ids,files,pages,metadata = {},set(),[],{},{}
    for stage in args.install or []:
        assert not stage.resolve().is_relative_to(ROOT/'config')
        for log in stage.glob('validation/*/results.jsonl'):
            for line in log.read_text(encoding='utf-8').splitlines():
                entry = json.loads(line)
                assert entry['model'] not in records
                records[entry['model']] = (stage,entry)
    rows = list(pins['variants']())
    assert len({r.stem.casefold() for r in rows})==len(rows)
    for i,folder in enumerate(pins['FAMILIES']):
        group = [r for r in rows if r.folder==folder]
        dest = LIB/folder/'0000-index'
        changes = {'Directory':{'AutoIndex':'true'},'Parameters':{},'Parts':{},'Files':{}}
        metadata[dest/'metadata.ini'] = changes
        pages[dest/'pin.svg'] = diagram(folder)
        if any(pin.hole for pin in group):
            assert {pin.form for pin in group} == {'A', 'B'}
            pages[LIB/'0000-index'/'thumbnails'/(folder+'.svg')] = comparison(bool(group[0].head))
        for lang in LANGS:
            changes['Directory']['Label\\'+lang] = title(i,lang)
            pages[dest/f'index_{lang}.html'] = page(folder,group,lang)
        if args.install:
            drawing = args.install[0]/(folder+'.jpg')
            assert drawing.read_bytes().startswith(b'\xff\xd8') and drawing.stat().st_size>10000
            for suffix in ['',*('_'+l for l in LANGS)]:
                files.append((drawing,dest/('01'+suffix+'.jpg')))
        for pin in group:
            name = pin.stem+'.prtz'
            stage,entry = records.pop(name) if args.install else (LIB,None)
            part = stage/folder/name
            rel = '0000-index/thumbnails/'+name+'.png'
            image = stage/folder/rel
            assert image.read_bytes()[:8]==b'\x89PNG\r\n\x1a\n'
            if entry:
                assert hashlib.sha256(part.read_bytes()).hexdigest()==entry['sha256']
                assert hashlib.sha256(image.read_bytes()).hexdigest()==entry['png']
                assert abs(entry['volume']-pins['volume'](pin))<max(1e-6,entry['volume']*2e-6)
                assert not (LIB/folder/name).exists() and not (LIB/folder/rel).exists()
                files.extend([(part,LIB/folder/name),(image,LIB/folder/rel)])
            config = configparser.RawConfigParser()
            config.read(part,encoding='utf-8')
            identity = config['Document']['document_id']
            assert identity and identity not in ids
            ids.add(identity)
            values = json.loads(config['UserParameterValues']['data'])
            assert all(values[key]==field for key,field in pin.fields().items())
            assert values['stock']['']==pin.stock
            assert abs(float(values['mass'][''])-pins['volume'](pin)*7.85e-6)<max(1e-9,float(values['mass'][''])*2e-6)
            for key,labels in pins['PINS']['LABELS'].items():
                for lang,label in zip(LANGS,labels.split('|')):
                    assert config['UserParameterLabels'][key+'\\'+lang]==label
                    changes['Parameters'][key+'\\Label\\'+lang] = label
                for lang,v in values[key].items():
                    changes['Parts'][pin.stem+'\\'+key+('\\'+lang if lang else '')] = v
            changes['Files'].update({pin.stem+'\\Path':name,pin.stem+'\\Thumbnail':rel,pin.stem+'\\Provider':'zima-cad'})
            if entry:
                stamp = datetime.fromtimestamp(part.stat().st_mtime, timezone.utc).isoformat(timespec='milliseconds')
                changes['Files'][pin.stem+'\\ModifiedUtc'] = stamp.replace('+00:00','Z')
    assert not records
    for src,dst in files:
        dst.parent.mkdir(exist_ok=True,parents=True)
        shutil.copy2(src,dst)
    for path,text in pages.items():
        if args.install:
            path.parent.mkdir(exist_ok=True,parents=True)
            path.write_text(text,encoding='utf-8',newline='\n')
        assert path.read_text(encoding='utf-8')==text,path
    for path,changes in metadata.items():
        if args.install:
            update_ini(path,changes)
            text = path.read_text(encoding='utf-8').replace('Parameters=@Invalid()','Parameters=name, standard, stock, material, quantity, mass')
            path.write_text(text,encoding='utf-8',newline='\n')
        saved = configparser.RawConfigParser()
        saved.optionxform = str
        saved.read(path,encoding='utf-8-sig')
        for section,items in changes.items():
            for key,value in items.items():
                assert saved[section][key].strip('"')==value,(path,section,key)
    print(f'{len(ids)} native clevis pins verified in {len(LANGS)} languages')


if __name__=='__main__':
    main()
