"""Build the three local reference pages from the native Opening presets."""
from pathlib import Path
import math
import re

ROOT = Path(__file__).resolve().parents[1]
TABLES = ROOT / "config/lib/02-ENGINEERING-TABLES/14-MANUFACTURING"
SOURCE = ROOT / "cpp/modules/document_core/include/zima/document/centre_holes.hpp"
LANGS = ("cs", "en", "de", "fr", "ru", "it", "pl")
LABELS = (
    ("Středicí důlky 60°", "Středicí důlky 90°", "Středicí důlky se závitem",
     "Ve skupině Mechanika vyberte Středicí důlek, osu hřídele a čelní plochu. Směr musí mířit do dílu.",
     "Průměry d a D pro tvar A odpovídají příloze A ISO 6411. Hloubku L upravte podle nástroje.",
     "Dílenské předvolby pro jednoduchý kužel. Rozměry před výrobou ověřte podle výkresu.",
     "Zjednodušený kužel se závitem bez dalšího válcového zahloubení. Provedení dle DIN 332-2 vyžaduje kontrolu dalších stupňů.",
     "L se měří od čela po konec válcové části. Špička vrtáku pokračuje za ní.", "Souvisící normy"),
    ("60° centre holes", "90° centre holes", "Threaded centre holes",
     "In Mechanics choose Centre hole, the shaft axis and the end face. Check that the direction points into the part.",
     "Type A diameters d and D follow ISO 6411 Annex A. Adjust depth L for the tool.",
     "Shop presets for a single cone. Check the drawing before manufacture.",
     "Simplified threaded cone without a separate counterbore. Check the additional steps for a DIN 332-2 design.",
     "L runs from the face to the end of the cylinder. The drill tip extends beyond it.", "Related standards"),
    ("Zentrierbohrungen 60°", "Zentrierbohrungen 90°", "Zentrierbohrungen mit Gewinde",
     "Unter Mechanik die Zentrierbohrung, Wellenachse und Stirnfläche wählen. Die Richtung muss ins Bauteil zeigen.",
     "Die Durchmesser d und D für Form A folgen ISO 6411, Anhang A. Tiefe L an das Werkzeug anpassen.",
     "Werkstattvorgaben für einen einfachen Kegel. Vor der Fertigung die Zeichnung prüfen.",
     "Vereinfachter Gewindekegel ohne separate Zylindersenkung. Weitere Stufen für DIN 332-2 prüfen.",
     "L reicht von der Stirnfläche bis zum Zylinderende. Die Bohrerspitze reicht darüber hinaus.", "Zugehörige Normen"),
    ("Trous de centre à 60°", "Trous de centre à 90°", "Trous de centre taraudés",
     "Dans Mécanique, choisir Trou de centre, l’axe de l’arbre et la face d’extrémité. Vérifier le sens vers l’intérieur.",
     "Les diamètres d et D du type A suivent l’annexe A de l’ISO 6411. Adapter L à l’outil.",
     "Préréglages d’atelier pour cône simple. Vérifier le plan avant fabrication.",
     "Cône taraudé simplifié sans lamage séparé. Vérifier les épaulements supplémentaires pour la DIN 332-2.",
     "L va de la face au fond cylindrique. La pointe du foret dépasse cette profondeur.", "Normes associées"),
    ("Центровые отверстия 60°", "Центровые отверстия 90°", "Центровые отверстия с резьбой",
     "В разделе «Механика» выберите центровое отверстие, ось вала и торец. Проверьте направление внутрь детали.",
     "Диаметры d и D формы A взяты из приложения А ISO 6411. Глубину L подберите по инструменту.",
     "Цеховые настройки для простого конуса. Перед изготовлением проверьте чертёж.",
     "Упрощённый конус с резьбой без отдельной расточки. Для DIN 332-2 проверьте дополнительные ступени.",
     "L измеряется от торца до конца цилиндра. Вершина сверла расположена глубже.", "Связанные стандарты"),
    ("Fori da centro a 60°", "Fori da centro a 90°", "Fori da centro filettati",
     "In Meccanica scegliere Foro da centro, asse dell’albero e faccia di estremità. Verificare che il verso sia entrante.",
     "I diametri d e D del tipo A seguono l’allegato A della ISO 6411. Adattare L all’utensile.",
     "Valori d’officina per cono semplice. Controllare il disegno prima della produzione.",
     "Cono filettato semplificato senza lamatura separata. Verificare gli altri gradini per DIN 332-2.",
     "L va dalla faccia al fondo cilindrico. La punta del trapano va oltre.", "Norme correlate"),
    ("Nakiełki 60°", "Nakiełki 90°", "Nakiełki gwintowane",
     "W sekcji Mechanika wybierz nakiełek, oś wału i powierzchnię czołową. Sprawdź kierunek do wnętrza części.",
     "Średnice d i D typu A odpowiadają załącznikowi A ISO 6411. Dopasuj L do narzędzia.",
     "Ustawienia warsztatowe dla pojedynczego stożka. Sprawdź rysunek przed wykonaniem.",
     "Uproszczony stożek z gwintem bez osobnego pogłębienia walcowego. Sprawdź dodatkowe stopnie według DIN 332-2.",
     "L mierzy się od czoła do końca części walcowej. Wierzchołek wiertła sięga głębiej.", "Powiązane normy"),
)
REFS = (
    (("ISO 6411, Annex A", "https://www.iso.org/standard/12753.html"), ("ISO 866", "https://www.iso.org/standard/64193.html")),
    (("ČSN 01 4916", "https://www.normservis.cz/download/view/csn/01/00139/00139_nahled.pdf"),),
    (("ČSN 01 4917", "https://csnonlinefirmy.agentura-cas.cz/html_nahledy/01/24231/24231_nahled.htm"),
     ("DIN 332-2", "https://www.dinmedia.de/en/standard/din-332-2/1035679")),
)


def section(angle, d, diameter, length, thread=0, threaded_depth=0):
    scale = 324 / length
    r, R = d * scale / 2, diameter * scale / 2
    cone = 132 + (R-r) / math.tan(math.radians(angle/2))
    tip = 456 + r / math.tan(math.radians(59))
    minor = f'<path d="M{cone} {182-r-6} H{132+scale*threaded_depth} v{2*r+12} H{cone}"/>' if thread else ''
    return f"""<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 680 366">
<defs>
<pattern id="steel" width="10" height="10" patternUnits="userSpaceOnUse" patternTransform="rotate(35)"><rect width="10" height="10" fill="#ecf1f5"/><path d="M0 0V10" stroke="#90a5b7" stroke-width="1.5"/></pattern>
<marker id="arrow" markerWidth="7" markerHeight="7" refX="6" refY="3" orient="auto-start-reverse"><path d="M0 0L6 3L0 6Z" fill="#006691"/></marker></defs>
<rect width="680" height="366" rx="8" fill="#fff"/>
<path d="M132 62H548V302H132V{182+R}L{cone} {182+r}H456L{tip} 182L456 {182-r}H{cone}L132 {182-R}Z" fill="url(#steel)" stroke="#223b51" stroke-width="2.6"/>
<g fill="none" stroke="#006691" stroke-width="1.4">{minor}
<path d="M28 182H639" stroke-dasharray="23 5 4 5"/>
<path d="M132 62V20M456 {182-r}V20M132 {182-R}H47M132 {182+R}H47M456 {182-r}H620M456 {182+r}H620M132 302V346M{cone} {182+r}V346"/>
<g marker-start="url(#arrow)" marker-end="url(#arrow)">
<path d="M132 32H456"/><path d="M132 331H{cone}"/><path d="M61 {182-R}V{182+R}"/><path d="M606 {182-r}V{182+r}"/></g></g>
<g fill="#005880" font-family="Arial,sans-serif" font-size="18" font-weight="bold" text-anchor="middle">
<text x="294" y="24">L</text><text x="{(132+cone)/2}" y="354">h</text>
<text x="36" y="172">ØD</text><text x="634" y="172">Ød</text>
<text x="143" y="172">{angle:g}°</text><text x="335" y="172">{"M"+str(int(thread)) if thread else ""}</text></g></svg>"""


def render():
    text = SOURCE.read_text(encoding="utf-8").split("centre_holes[]{")[1].split("};")[0]
    rows = [list(map(float, s.split(","))) for s in re.findall(r"\{([0-9.,]+)\}", text)]
    for i, folder in enumerate(("01-CENTRE-60", "02-CENTRE-90", "03-THREADED")):
        base = TABLES / folder / "0000-index"
        data = [v for v in rows if (2 if len(v)>4 else int(v[0]==90))==i]
        svg = section(*data[len(data)//2])
        (base / "centre.svg").write_text(svg, encoding="utf-8")
        for lang, labels in zip(LANGS, LABELS):
            title = labels[i]
            nav = " ".join(f'<a href="index_{k}.html" hreflang="{k}">{k.upper()}</a>' for k in LANGS)
            refs = " · ".join(f'<a href="{url}">{name}</a>' for name,url in REFS[i])
            columns = (["M"] if i==2 else [])+["α","d [mm]","D [mm]","h [mm]","L [mm]"]+(["Lₘ [mm]"] if i==2 else [])
            table = '<thead><tr>'+''.join(f'<th scope="col">{c}</th>' for c in columns)+'</tr></thead><tbody>'
            for angle,d,D,L,*t in data:
                h = (D-d)/(2*math.tan(math.radians(angle/2)))
                values = ([f'M{t[0]:g}'] if t else [])+[f'{angle:g}°', f'{d:g}',f'{D:g}',f'{h:.3f}',f'{L:g}']+([f'{t[1]:g}'] if t else [])
                table += '<tr>'+''.join('<td>'+(v if lang=='en' else v.replace('.',','))+'</td>' for v in values)+'</tr>\n'
            html=f"""<!doctype html>
<html lang="{lang}"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1">
<meta name="color-scheme" content="light dark"><title>{title} · ZIMA-CAD</title>
<link rel="stylesheet" href="../../../0000-index/css/reference-tables.css"><script defer src="../../../0000-index/js/reference-tables.js"></script></head>
<body><main><header class="reference-header"><h1>{title}</h1><nav>{nav}</nav></header>
<p>{labels[3]}</p><figure class="reference-figure"><img src="centre.svg" width="680" alt="{title}"><figcaption>h = (D − d) / (2 tan(α / 2))</figcaption></figure>
<p>{labels[4+i]} {labels[7]}</p>
<div class="table-scroll" tabindex="0"><table><caption>{title}</caption>{table}</tbody></table></div>
<p>{labels[8]} · {refs}</p></main></body></html>
"""
            (base / f"index_{lang}.html").write_text(html,encoding="utf-8")


if __name__ == "__main__":
    render()
