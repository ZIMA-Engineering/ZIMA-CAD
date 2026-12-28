"""Localized, size-specific stock records for the shared reference table renderer."""
from functools import lru_cache
from html import escape
import json
import math
import os
from pathlib import Path

SHEETS = '15-SEMI-FINISHED/01-SHEETS'
TUBES = '15-SEMI-FINISHED/08-TUBES'
HEATING = '12-PIPES-VALVES/01-HEATING'
GROUPS = ('rolled_cold','rolled_hot','steel_zinc','tread','punch','profiled','wear','ss_cold','ss_hot')


@lru_cache(maxsize=None)
def records(name):
    return json.loads((Path(__file__).parent/'data'/(name+'.json')).read_text('utf-8'))


def catalogue(root, page, lang, tr, script):
    key = page['stock_catalogue']
    index = root/page['path']/'0000-index'
    def label(k):
        return tr('catalog_'+k)
    def link(url, name):
        return f'<a href="{escape(url,quote=True)}">{escape(name)}</a>'
    def local(path, name):
        url = os.path.relpath(root/path/'0000-index'/f'index_{lang}.html',index)
        return link(Path(url).as_posix(),name)
    def num(value):
        s = f'{value:g}'
        return s if lang=='en' else s.replace('.',',')
    def iso(name, code):
        return link(f'https://www.iso.org/standard/{code}.html','ISO '+name)
    def table(caption, headers, rows, picker=False):
        markup = ['<section class="stock-catalogue">',f'<h2>{caption}</h2>',
                  '<div class="dimension-filter">',
                  f'<label>{label("filter")}<input type="search" autocomplete="off"></label>',
                  '<output aria-live="polite"></output>']
        if picker:
            markup.extend([f'<label style="flex:1">{label("select")}<input style="width:100%" readonly></label>',
                           '</div>',f'<p>{label("note")}</p>'])
        else:
            markup.append('</div>')
        markup.extend(['<div class="table-scroll table-scroll--frozen" tabindex="0">',
                       f'<table><caption>{caption}</caption><thead><tr>',
                       ''.join(f'<th scope="col">{h}</th>' for h in headers),'</tr></thead><tbody>'])
        assert rows,caption
        for first,*rest in rows:
            cells = ''.join(f'<td class="formula">{cell}</td>' for cell in rest)
            markup.append(f'<tr><th scope="row">{first}</th>{cells}</tr>')
        markup.append('</tbody></table></div></section>')
        return '\n'.join(markup)

    def stock_table(items, caption):
        rows = []
        for record in items:
            dims = record['size']
            size = escape(dims) if isinstance(dims,str) else ' × '.join(map(num,dims))+' mm'
            if 'method' in record:
                kind = label('pipe_'+record['method'].lower())+' '+escape(record['series'])
            else:
                variant = record['type']
                kind = label(variant) if variant in ('lozenge','ribbed','wave') else escape(variant)
            options = record['grades']
            assert options and all(options)
            material = escape(options[0])
            if len(options)>1:
                material = (f'<select aria-label="{label("material")} · {size}">'+
                            ''.join(f'<option>{escape(v)}</option>' for v in options)+'</select>')
            rows.append([size,kind or '—',escape(record['spec']) or '—',material,link(record['url'],'Ferona')])
        return table(caption,[label('dim'),label('type'),label('norm'),label('material'),tr('sources')],rows,True)

    tubes = local(TUBES+'/04-CATALOGUE',label('tube_stock'))
    heating = local(HEATING,label('heating'))
    def model(filename):
        assert (index.parent/filename).is_file(), filename
        return link('../'+filename, filename)
    if key=='heating':
        rows = [[label('dim'),iso('4200',9985),iso('4200',9985)],
                [label('room'),iso('9329-1',17004),iso('9330-1',17008)],
                [label('hot'),iso('9329-2',17005),iso('9330-2',17009)],
                ['EN',local(TUBES+'/02-SEAMLESS','EN 10216-1'),local(TUBES+'/03-WELDED','EN 10217-1')]]
        fittings = ' · '.join(local(HEATING+'/'+folder,label(title)) for folder,title in (
            ('01-HEADS','heads'),('02-ELBOWS','elbows'),('03-FLANGES','flanges'),('04-GASKETS','gaskets')))
        return f'<p>{fittings}</p><p>{tubes} · {local(TUBES+"/05-OTHER",label("tube_extra"))}</p>'+table(label('pressure'),['ISO / EN',label('pipe_s'),label('pipe_w')],rows)
    if key in ('tube_link','welded_link'):
        source = link(records('heating')['sources']['welded'],
                      'Marcegaglia · EN 10217-1 · P235TR1 (2022)')
        native = model(page['models'][0]['stem']+'-generated.prtz')
        return f'<p>{heating} · {tubes} · {native}'+(' · '+source if key=='welded_link' else '')+'</p>'
    if key=='sheet_links':
        return '<p>'+' · '.join([local('15-SEMI-FINISHED/02-STRIPS',tr('directory_15-SEMI-FINISHED/02-STRIPS')),
            iso('3574',60589),iso('9445-2',44434),link('https://online.ferona.cz/vyhledavani/314','Ferona'),
            link('https://industeel.arcelormittal.com/product/wear-resistant-steels/','Industeel'),
            link('https://www.thyssenkrupp-steel.com/media/content_1/publikationen/norm_comparison_0614_en-2.pdf','thyssenkrupp Steel')])+'</p>'
    parts = [f'<script defer src="{script.replace("reference-tables.js","stock-catalogue.js")}"></script>']
    if key in GROUPS:
        items = [r for r in records('sheet-stock') if GROUPS[r['group']]==key]
        parts.append(stock_table(sorted(items,key=lambda r:(r['size'],r['type'])),label('options')))
    elif key=='tube_stock':
        parts.append(f'<p>{heating} · {iso("4200",9985)}</p>')
        for g in (402,401,403,399,404,398):
            items = [r for r in records('pipe-stock') if r['group']==g]
            caption = {402:label('pressure'),401:label('pipe_s'),403:label('pipe_w'),
                       399:'EN 10305-1',404:label('thread'),398:'ČSN 42 5715.01'}[g]
            parts.append(stock_table(items if g==404 else sorted(items,key=lambda r:r['size']),caption))
    elif key=='tube_extra':
        from heating_families import tube_series
        parts.append(f'<p>{heating} · {tubes}</p><p>{label("bare")}</p>')
        for code,standard,series in tube_series():
            parts.append('<p>'+model(code+'-generated.prtz')+'</p>')
            parts.append(table(standard,['D [mm]','s [mm]','d [mm]','kg/m'],[
                [num(d),num(s),num(round(d-2*s,3)),num(round(math.pi*(d-s)*s*.00785,4))]
                for d,s in series]))
    elif key in ('elbows','flanges','gaskets'):
        data = records('heating')
        urls = data['sources']
        parts.append(f'<p>{heating} · {tubes}</p>')
        if key=='gaskets':
            parts.append('<p>'+model('GSK-EN1514-1-IBC-PN16-generated.prtz')+'</p>')
            parts.append(table('EN 1514-1 · IBC · PN 16 · EPDM-70',
                ['DN','Ø d [mm]','Ø D [mm]','s [mm]','kg'],
                [[num(dn),num(d),num(D),'2',num(round(math.pi*.5*(D*D-d*d)*1300e-9,5))]
                 for dn,d,D in data[key]]))
            source = link(urls[key],'GORE · EN 1514-1 · IBC A')
        elif key=='elbows':
            parts.append('<p>'+label('angle_note')+'</p>')
            parts.append('<p>'+model('ELB-EN10253-1-3D-generated.prtz')+'</p>')
            rows = []
            for d,t,r,dn in data[key]:
                rows.append([str(dn or '—'),num(d),num(t),num(round(d-2*t,3)),num(r),
                             num(round(r*math.pi/2,2)),num(round(math.pi**2*r*(d-t)*t*.5*7850e-9,3))])
            parts.append(table('EN 10253-1 · 3D · 90° · S235',
                ['DN','D [mm]','T [mm]','d [mm]','R [mm]','πR/2 [mm]','kg'],rows))
            source = link(urls[key],'Hebei Metals')+' · '+link(urls['elbow50'],'Ferona DN 50')
        else:
            parts.append('<p>'+label('fit_note')+'</p>')
            rows = []
            for dn,d,D,bore,b,k,face,f,n,hole in data[key]:
                file = f'FL-EN1092-1-01-B1-PN16-{n:02}H-generated.prtz'
                mass = math.pi*.25*((D*D-bore*bore-n*hole*hole)*(b-f)+(face*face-bore*bore)*f)*7850e-9
                rows.append([num(x) for x in (dn,d,D,bore,b,k,face,f)]+
                            [f'{n} × {num(hole)}',num(round(mass,3)),model(file)])
            parts.append(table('EN 1092-1 · 01 B1 · PN 16 · P245GH',
                ['DN','D [mm]','Ø [mm]','d₅ [mm]','b [mm]','k [mm]','d₄ [mm]','f [mm]',
                 'n × d₂ [mm]','kg',label('model')],rows))
            source = link(urls[key],'Moravia Systems')+' · '+link(urls['flange50'],'Ferona DN 50')
        parts.append('<p>'+source+'</p>')
    elif key=='heads':
        from heating_families import families
        generated = {(spec['standard'],d,s): Path(path).name
                     for path,spec in families() if spec['kind']=='head'
                     for _,d,s,*_ in spec['rows']}
        parts.append(f'<p>{heating} · {tubes}</p>')
        for spec in ('DIN 28013','DIN 28011','PN 99 0506','PN 6'):
            rows = []
            native = spec.startswith('DIN')
            for record in sorted(records('dished-heads'),key=lambda r:(r['D'],r['s'])):
                if record['standard']!=spec:
                    continue
                D,s,h = (record[k] for k in ('D','s','h'))
                values = [link(record['url'],num(D)+' × '+num(s)),escape(record['material'])]
                if native:
                    R,r = record['R'],record['r']
                    height = h+R+s-math.sqrt((R-r)**2-(D/2-s-r)**2)
                    file = f"HEAD-{spec.replace(' ','')}-{D:05.1f}x{s:02d}.prtz"
                    assert (index.parent/file).is_file()
                    values += [num(x) for x in (h,R,r,round(height,3))]+[model(file)+'<br>'+model(generated[spec,D,s])]
                else:
                    values.append(num(h))
                rows.append(values)
            headers = ['D × s [mm]',label('material')]
            if native:
                headers += ['h [mm]','R [mm]','r [mm]']
            headers += ['H [mm]']+([label('model')] if native else [])
            if spec in ('DIN 28013','PN 99 0506'):
                parts.append('<p>'+label('rim' if native else 'pending')+'</p>')
            parts.append(table(spec,headers,rows))
    else:
        raise ValueError(key)
    return '\n'.join(parts)
