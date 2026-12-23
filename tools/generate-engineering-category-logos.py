"""Maintain factory engineering-category branding using the existing symbol style."""
import argparse
from pathlib import Path
import xml.etree.ElementTree as ET

ROOT=Path(__file__).resolve().parents[1]/'config/lib/02-ENGINEERING-TABLES'
ARTWORK={
 '01-GENERAL-STANDARDS':'<path d="M14 12h30l7 7v34H14zM44 12v9h7M21 28h22M21 35h22M21 42h14"/>',
 '02-TOLERANCES':'<path d="M12 14v39M12 24h37V14M20 24v16h24V24M12 48h37M25 44v8M36 44v8"/>',
 '03-THREADS':'<path d="M22 10h20v44H22zM22 16l20 8M22 25l20 8M22 34l20 8M22 43l20 8M16 10h32"/>',
 '04-SHAFTS-SPLINES-GEARS':'<path d="M8 27h12v-8h24v8h12v10H44v8H20v-8H8zM26 19v26M38 19v26M20 23h-5M20 41h-5M44 23h5M44 41h5"/>',
 '05-FASTENERS':'<path d="M22 11h20l7 10-7 10H22l-7-10zM26 31v23h12V31M26 39h12M26 47h12"/>',
 '06-FASTENER-REQUIREMENTS':'<path d="M32 9l20 7v16c0 12-12 20-20 24-8-4-20-12-20-24V16zM22 32l7 7 14-16"/>',
 '07-PINS-RETAINERS-DOWELS':'<path d="M18 12h9v40h-9zM18 19h9M18 45h9M43 13c-11 0-16 11-10 20l6 9v12M43 13c11 0 16 11 10 20l-6 9v12M39 47h8"/>',
 '08-KEYS-KEYWAYS':'<path d="M12 26l9-9h32v13l-9 9H12zM12 26h32v13M44 26l9-9M18 46h30M24 42v8M42 42v8"/>',
 '09-BEARINGS':'<circle cx="32" cy="32" r="23"/><circle cx="32" cy="32" r="11"/><circle cx="32" cy="15" r="4"/><circle cx="49" cy="32" r="4"/><circle cx="32" cy="49" r="4"/><circle cx="15" cy="32" r="4"/>',
 '10-SEALS':'<circle cx="32" cy="32" r="23"/><circle cx="32" cy="32" r="15"/><path d="M32 9v8M32 47v8M9 32h8M47 32h8M21 22l7 10-7 10M43 22l-7 10 7 10"/>',
 '11-PORTS-CONNECTIONS':'<path d="M9 25h12v-6h23v6h11v14H44v6H21v-6H9zM26 19v26M39 19v26M13 30h8M44 34h8"/>',
 '12-PIPES-VALVES':'<path d="M8 24h18v-5h12v5h18v16H38v5H26v-5H8zM26 24l12 16M38 24L26 40M32 19V9M23 9h18"/>',
 '13-WELDING-BRAZING':'<path d="M9 48h46M17 48V25l23 23M34 12l14 14-8 8-14-14zM28 32l-6 7M39 40l5 5M23 20l-6-5"/>',
 '14-MANUFACTURING':'<path d="M24 9h16v13H24zM21 22h22v15H21zM25 25l7 9M34 25l6 9M32 37v8M11 49h42v8H11zM17 43v6M47 43v6"/>',
 '15-SEMI-FINISHED':'<path d="M11 20l12-8h30v13H25v28H11zM11 20h14M25 20l12-8M25 25h28M11 53h14M35 36h18v17H35z"/>',
 '16-MATERIALS':'<path d="M22 11h20l11 19-11 20H22L11 30zM22 11l10 19-10 20M42 11L32 30l10 20M11 30h42"/><circle cx="32" cy="30" r="4"/>',
 '17-TECHNICAL-DRAWING':'<path d="M13 9h30l8 8v38H13zM43 9v10h8M21 29h20v14H21zM18 48h27M21 45v6M41 45v6M21 23h20"/>',
 '18-TRANSMISSIONS':'<circle cx="20" cy="32" r="11"/><circle cx="46" cy="32" r="15"/><circle cx="20" cy="32" r="3"/><circle cx="46" cy="32" r="4"/><path d="M18 21l26-4M18 43l26 4M20 17v4M5 32h4M20 43v4M31 32h4M46 13v4M61 32h2M46 47v4"/>',
 '51-CALCULATIONS':'<rect x="15" y="8" width="34" height="48" rx="4"/><path d="M21 15h22v11H21zM22 35h7M25.5 32v6M36 35h7M22 46h7M36 43l7 7M43 43l-7 7"/>',
}

# Cross-section silhouettes remain readable at native Tree icon size. Tapered
# IPN/UPN flanges and the different H proportions are intentionally distinct.
STOCK_ARTWORK={
 '01-SHEETS':'<path d="M8 39L20 21h24l12 18zM8 39v5h48v-5"/>',
 '02-STRIPS':'<path d="M10 27h44v10H10z"/>',
 '03-ROUND':'<circle cx="32" cy="32" r="22"/>',
 '04-WIRE':'<path d="M11 45V31c0-11 7-19 14-19s12 8 12 19-5 19-12 19-12-8-12-19M25 12h14c7 0 12 8 12 19v21M25 50h14"/>',
 '05-SQUARE':'<path d="M12 12h40v40H12z"/>',
 '06-FLAT':'<path d="M10 22h44v20H10z"/>',
 '07-HEXAGON':'<path d="M20 11h24l12 21-12 21H20L8 32z"/>',
 '08-TUBES':'<circle cx="32" cy="32" r="22"/><circle cx="32" cy="32" r="14"/>',
 '09-ANGLES':'<path d="M12 10h10v32h32v10H12z"/>',
 '09-ANGLES/01-EQUAL-L':'<path d="M12 10h10v26q0 6 6 6h26v10H12z"/>',
 '09-ANGLES/02-UNEQUAL-L':'<path d="M12 10h10v26q0 6 6 6h14v10H12z"/>',
 '11-I-SECTIONS':'<path d="M12 10h40v9H37v26h15v9H12v-9h15V19H12z"/>',
 '11-I-SECTIONS/01-IPN':'<path d="M18 10h28v6l-10 5v22l10 5v6H18v-6l10-5V21l-10-5z"/>',
 '11-I-SECTIONS/02-IPE':'<path d="M18 10h28v8H36v28h10v8H18v-8h10V18H18z"/>',
 '11-I-SECTIONS/03-HEA':'<path d="M10 14h44v7H36v22h18v7H10v-7h18V21H10z"/>',
 '11-I-SECTIONS/04-HEB':'<path d="M10 10h44v10H37v24h17v10H10V44h17V20H10z"/>',
 '11-I-SECTIONS/05-HEM':'<path d="M10 9h44v13H38v20h16v13H10V42h16V22H10z"/>',
 '12-U-SECTIONS':'<path d="M12 10h40v10H22v24h30v10H12z"/>',
 '12-U-SECTIONS/01-UPN':'<path d="M12 10h40v6l-30 6v20l30 6v6H12z"/>',
 '12-U-SECTIONS/02-UPE':'<path d="M12 10h40v10H22v24h30v10H12z"/>',
 '15-TEE':'<path d="M27 10h10v32h17v10H10V42h17z"/>',
 '16-HOLLOW-SECTIONS':'<rect x="9" y="10" width="27" height="27" rx="4"/><rect x="15" y="16" width="15" height="15" rx="2"/><rect x="29" y="42" width="25" height="12" rx="3"/>',
 '16-HOLLOW-SECTIONS/01-SHS':'<rect x="10" y="10" width="44" height="44" rx="8"/><rect x="18" y="18" width="28" height="28" rx="3"/>',
 '16-HOLLOW-SECTIONS/02-RHS':'<rect x="10" y="16" width="44" height="32" rx="7"/><rect x="18" y="24" width="28" height="16" rx="2"/>',
 '17-RAILS':'<path d="M19 14q0-4 4-4h18q4 0 4 4v7l-6 3q-3 1-3 5v8q0 4 5 6l12 5v6H11v-6l12-5q5-2 5-6v-8q0-4-3-5l-6-3z"/>',
 '17-RAILS/01-RAILWAY':'<path d="M22 13q0-4 10-4t10 4v7l-4 2q-3 1-3 6v11q0 4 4 6l12 5v5H13v-5l12-5q4-2 4-6V28q0-5-3-6l-4-2z"/>',
 '17-RAILS/02-CRANE':'<path d="M16 19q0-3 3-3h26q3 0 3 3v9h-5q-5 0-5 5t6 6l11 3v6H9v-6l11-3q6-1 6-6t-5-5h-5z"/>',
 '99-WEIGHTS':'<circle cx="32" cy="15" r="6"/><path d="M20 23h24l9 30H11zM24 39h16"/>',
}

def artwork(body):
    return '<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 64 64"><rect x="3" y="3" width="58" height="58" rx="10" fill="#4AA3E8" fill-opacity=".12"/><g fill="none" stroke="#428BCC" stroke-width="3" stroke-linecap="round" stroke-linejoin="round">'+body+'</g></svg>\n'

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--check',action='store_true')
    args=parser.parse_args()
    directories={p.name for p in ROOT.iterdir() if p.is_dir() and p.name!='0000-index'}
    assert directories==set(ARTWORK),'Every top-level category needs explicit artwork'
    stock_root=ROOT/'15-SEMI-FINISHED'
    stock_directories={p.parent.relative_to(stock_root).as_posix()
        for p in stock_root.rglob('0000-index') if p.parent!=stock_root}
    # Manufacturing routes share their parent's section and use regular folders.
    routes={f'{stock}/{route}' for stock in ('03-ROUND','05-SQUARE','06-FLAT','07-HEXAGON')
            for route in ('01-HOT','02-DRAWN')}
    routes.update({'01-SHEETS/01-HOT','01-SHEETS/02-COLD','08-TUBES/01-STRUCTURAL',
                   '08-TUBES/02-SEAMLESS','08-TUBES/03-WELDED'})
    assert stock_directories==set(STOCK_ARTWORK)|routes,'Every stock section needs explicit artwork'
    illustrations={**ARTWORK,**{'15-SEMI-FINISHED/'+name:body for name,body in STOCK_ARTWORK.items()}}
    for name,body in illustrations.items():
        index=ROOT/name/'0000-index'
        path=index/'metadata.ini'
        original=path.read_text(encoding='utf-8-sig')
        lines=original.splitlines()
        begin=lines.index('[Directory]')+1
        end=next((i for i in range(begin,len(lines)) if lines[i].startswith('[')),len(lines))
        section=[line for line in lines[begin:end] if line.split('=',1)[0] not in {'Logo','LogoMode'}]
        for language in ['cs','en','de','fr','ru']:
            assert any(line.startswith('Label\\'+language+'=') and line.split('=',1)[1].strip() for line in section),(name,language)
        text='\n'.join([*lines[:begin],*section,'LogoMode=logo-text','Logo=logo-text.svg',*lines[end:]])+'\n'
        svg=artwork(body)
        ET.fromstring(svg)
        if args.check:
            assert original==text,path
            assert (index/'logo-text.svg').read_text(encoding='utf-8')==svg,name
        else:
            if text!=original:path.write_text(text,encoding='utf-8',newline='\n')
            (index/'logo-text.svg').write_text(svg,encoding='utf-8',newline='\n')
    print(f'{len(ARTWORK)} category logos and {len(STOCK_ARTWORK)} stock symbols; native logo-text presentation; all five directory labels verified')

if __name__=='__main__':main()
