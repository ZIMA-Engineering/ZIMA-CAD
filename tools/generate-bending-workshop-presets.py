"""Preserve the supplied workshop table and publish direct 90-degree deductions."""
import argparse
import copy
import hashlib
import html
import json
import math
import os
from pathlib import Path
import tempfile

ROOT = Path(__file__).resolve().parents[1]
DIRECTORY = ROOT / "config/lib/01-ZIMA-CAD/01-SHEETMETAL/02-BENDING"
SOURCE = DIRECTORY / "workshop-source-20261201.json"
TEXT = {
    "cs": {
        "title": "Ohybové tabulky", "workshop": "Dílna", "grade": "Jakost", "thickness": "Tloušťka", "shortening": "Zkrácení", "status": "Stav", "ready": "Připraveno", "unclear": "Nejasná číslice; nezařazeno", "photo": "Původní fotografie",
        "intro": "Dílenská tabulka dodaná 1. 12. 2026: 33 řádků, z toho 32 použitelných záznamů pro ohyb 90°. R1 označuje poloměr razníku a V rozevření matrice. Modelový vnitřní poloměr Ri se podle zvyklosti dílny rovná tloušťce plechu.",
        "limits": "Zkrácení pro 90° se ukládá přímo a zůstává stejné i při změně modelového Ri. Platí jen pro uvedený nástroj, tloušťku a úhel 90°. Sloupec K uvádí pouze srovnávací hodnotu při Ri = tloušťka; v režimu zkrácení výpočet neřídí. Dílenská data nebyla nezávisle výrobně ověřena ZIMA-CADem.",
        "use": "V editoru Tabulky ohýbání vyberte skupinu Dílna 1.0038, Dílna 1.4301 nebo Dílna ALMG3 a tloušťku. Záznam obsahuje původní zkrácení v poznámce. Vlastní předvolby i výchozí volby zůstávají zachované.",
        "note": "Dílenský podklad 2026-12-01, řádek {row}: zkrácení {delta:g} mm pro 90°; razník R1 / matrice V{v:g}. Podepsané zkrácení přičtěte k součtu vnějších délek ramen. Platí při změně modelového Ri. Nezávisle výrobně neověřeno."
    },
    "en": {
        "title": "Bending tables", "workshop": "Workshop", "grade": "Grade", "thickness": "Thickness", "shortening": "Shortening", "status": "Status", "ready": "Prepared", "unclear": "Unclear digit; excluded", "photo": "Original photograph",
        "intro": "Workshop table supplied on 2026-12-01: 33 rows, including 32 usable records for 90° bends. R1 identifies the punch radius and V the die opening. The workshop convention sets the modeled inner radius Ri equal to sheet thickness.",
        "limits": "The 90° deduction is stored directly and stays unchanged when modeled Ri changes. It applies only to the listed tool, thickness and 90° angle. K is shown only for comparison at Ri = thickness; it does not drive deduction mode. ZIMA-CAD has not independently production-verified these workshop data.",
        "use": "In the bending table editor choose Workshop 1.0038, Workshop 1.4301 or Workshop ALMG3 and the thickness. Each record retains the source shortening in its note. Existing records and preferred choices are preserved.",
        "note": "Workshop source 2026-12-01, row {row}: shortening {delta:g} mm at 90°; punch R1 / die V{v:g}. Add signed shortening to the sum of outside leg dimensions. Retained when modeled Ri changes. Not independently production-verified."
    },
    "it": {
        "title": "Tabelle di piegatura", "workshop": "Officina", "grade": "Qualità", "thickness": "Spessore", "shortening": "Accorciamento", "status": "Stato", "ready": "Pronto", "unclear": "Cifra illeggibile, dato escluso", "photo": "Fotografia originale",
        "intro": "La tabella di officina del 1° dicembre 2026 contiene 33 righe, di cui 32 utilizzabili per pieghe a 90°. R1 indica il raggio del punzone e V l’apertura della matrice. Per convenzione, in officina il raggio interno Ri del modello è pari allo spessore della lamiera.",
        "limits": "La deduzione a 90° viene registrata direttamente e resta invariata se cambia Ri. Vale solo per l’utensile e lo spessore indicati e per un angolo di 90°. Il fattore K è riportato per confronto con Ri pari allo spessore e non interviene nel calcolo per deduzione. ZIMA-CAD non ha verificato questi dati con prove di produzione indipendenti.",
        "use": "Nell’editor delle tabelle di piegatura scegli il gruppo Officina 1.0038, Officina 1.4301 o Officina ALMG3 e lo spessore. La nota di ogni riga riporta l’accorciamento originale. I dati esistenti e le preferenze restano invariati.",
        "note": "Dati di officina del 01/12/2026, riga {row}. Accorciamento di {delta:g} mm a 90°, punzone R1 e matrice V{v:g}. Somma il valore con il suo segno alle lunghezze esterne dei lembi. Il valore resta invariato se cambia Ri. Dati senza verifica indipendente in produzione."
    },
    "pl": {
        "title": "Tablice gięcia", "workshop": "Warsztat", "grade": "Gatunek", "thickness": "Grubość", "shortening": "Skrócenie", "status": "Stan", "ready": "Gotowe", "unclear": "Nieczytelna cyfra, wiersz pominięty", "photo": "Oryginalne zdjęcie",
        "intro": "Tabela warsztatowa z 1.12.2026 zawiera 33 wiersze, w tym 32 przydatne do gięcia pod kątem 90°. R1 oznacza promień stempla, a V szerokość rozwarcia matrycy. W tym warsztacie przyjęto promień wewnętrzny Ri równy grubości blachy.",
        "limits": "Wartość skrócenia dla kąta 90° pozostaje stała po zmianie Ri. Stosuj ją wyłącznie do podanego narzędzia, grubości i kąta 90°. Współczynnik K podano dla porównania przy Ri równym grubości. Nie wpływa on na obliczenia w trybie skrócenia. ZIMA-CAD nie zweryfikował niezależnie tych danych w produkcji.",
        "use": "W edytorze tablic gięcia wybierz grupę Warsztat 1.0038, Warsztat 1.4301 lub Warsztat ALMG3 oraz grubość blachy. W uwagach znajdziesz pierwotną wartość skrócenia. Dotychczasowe wpisy i preferencje pozostaną bez zmian.",
        "note": "Tabela warsztatowa z 1.12.2026, wiersz {row}. Skrócenie {delta:g} mm przy 90°, stempel R1 i matryca V{v:g}. Do sumy wymiarów zewnętrznych ramion dodaj skrócenie z uwzględnieniem znaku. Zmiana Ri nie wpływa na skrócenie. Brak niezależnej weryfikacji w produkcji."
    },
    "de": {
        "title": "Biegetabellen", "workshop": "Werkstatt", "grade": "Werkstoffgüte", "thickness": "Dicke", "shortening": "Verkürzung", "status": "Status", "ready": "Vorbereitet", "unclear": "Unklare Ziffer; ausgeschlossen", "photo": "Originalfoto",
        "intro": "Werkstatttabelle vom 01.12.2026: 33 Zeilen, davon 32 verwendbare Datensätze für 90°-Biegungen. R1 bezeichnet den Stempelradius, V die Matrizenöffnung. Nach Werkstattkonvention entspricht der modellierte Innenradius Ri der Blechdicke.",
        "limits": "Der 90°-Abzug wird direkt gespeichert und bleibt bei Änderungen des Modellradius Ri gleich. Er gilt nur für das angegebene Werkzeug, die Dicke und 90°. K dient nur zum Vergleich bei Ri = Blechdicke und steuert den Abzugsmodus nicht. ZIMA-CAD hat diese Werkstattdaten nicht unabhängig in der Fertigung geprüft.",
        "use": "Wählen Sie im Biegetabelleneditor Werkstatt 1.0038, Werkstatt 1.4301 oder Werkstatt ALMG3 und die Dicke. Die ursprüngliche Verkürzung steht in der Notiz. Vorhandene Datensätze und bevorzugte Werkzeuge bleiben erhalten.",
        "note": "Werkstattquelle 2026-12-01, Zeile {row}: Verkürzung {delta:g} mm bei 90°; Stempel R1 / Matrize V{v:g}. Vorzeichenbehaftete Verkürzung zur Summe der Außenschenkellängen addieren. Bleibt bei Änderungen des Modellradius Ri erhalten. Nicht unabhängig in der Fertigung geprüft."
    },
    "fr": {
        "title": "Tables de pliage", "workshop": "Atelier", "grade": "Nuance", "thickness": "Épaisseur", "shortening": "Raccourcissement", "status": "État", "ready": "Préparé", "unclear": "Chiffre illisible ; exclu", "photo": "Photographie originale",
        "intro": "Table d’atelier reçue le 01/12/2026 : 33 lignes, dont 32 enregistrements utilisables pour des plis à 90°. R1 désigne le rayon du poinçon et V l’ouverture de la matrice. La convention de l’atelier fixe le rayon intérieur modélisé Ri à l’épaisseur de la tôle.",
        "limits": "La déduction à 90° est enregistrée directement et reste constante lorsque Ri change dans le modèle. Elle concerne uniquement l’outil, l’épaisseur et l’angle de 90° indiqués. K est fourni à titre de comparaison pour Ri = épaisseur et ne pilote pas le mode déduction. Ces données d’atelier n’ont pas été vérifiées indépendamment en fabrication par ZIMA-CAD.",
        "use": "Dans l’éditeur des tables de pliage, choisissez Atelier 1.0038, Atelier 1.4301 ou Atelier ALMG3 et l’épaisseur. La note conserve le raccourcissement d’origine. Les enregistrements et choix préférés existants sont conservés.",
        "note": "Source atelier 2026-12-01, ligne {row} : raccourcissement {delta:g} mm à 90° ; poinçon R1 / matrice V{v:g}. Ajouter le raccourcissement signé à la somme des longueurs extérieures des ailes. Conservé lorsque Ri du modèle change. Sans vérification indépendante en fabrication."
    },
    "ru": {
        "title": "Таблицы гибки", "workshop": "Цех", "grade": "Марка", "thickness": "Толщина", "shortening": "Укорочение", "status": "Состояние", "ready": "Подготовлено", "unclear": "Нечёткая цифра; исключено", "photo": "Исходная фотография",
        "intro": "Цеховая таблица получена 01.12.2026: 33 строки, из них 32 пригодные записи для гибки на 90°. R1 обозначает радиус пуансона, V — раскрытие матрицы. По принятому в цехе правилу внутренний радиус модели Ri равен толщине листа.",
        "limits": "Вычет для 90° сохраняется напрямую и не меняется при изменении Ri модели. Он относится только к указанным инструменту, толщине и углу 90°. K приведён для сравнения при Ri = толщина и не управляет режимом вычета. ZIMA-CAD не проводил независимую производственную проверку этих данных.",
        "use": "В редакторе таблиц гибки выберите Цех 1.0038, Цех 1.4301 или Цех ALMG3 и толщину. Исходное укорочение сохранено в примечании. Имеющиеся записи и предпочтительные инструменты сохраняются.",
        "note": "Цеховой источник 2026-12-01, строка {row}: укорочение {delta:g} мм при 90°; пуансон R1 / матрица V{v:g}. Прибавьте укорочение со знаком к сумме наружных длин полок. Сохраняется при изменении Ri модели. Без независимой производственной проверки."
    }
}


def build(language="en"):
    data = json.loads(SOURCE.read_text(encoding="utf-8"))
    assert hashlib.sha256((DIRECTORY / data["source_image"]).read_bytes()).hexdigest() == data["source_sha256"]
    assert [r["row"] for r in data["rows"]] == list(range(1, 34))
    assert set(TEXT) == {"cs", "en", "de", "fr", "ru", "pl", "it"}
    assert all(set(text) == set(TEXT["en"]) and all(text.values()) for text in TEXT.values())
    groups, tools = [], []
    for grade in ("1.0038", "1.4301", "ALMG3"):
        group_id = "workshop-20261201:" + grade
        rows = [r for r in data["rows"] if r["grade"] == grade and r["shortening_mm"] is not None]
        group = dict(id=group_id, name="Workshop " + grade,
                     labels={code: text["workshop"] + " " + grade for code, text in TEXT.items()},
                     thicknesses=sorted({r["thickness_mm"] for r in rows}))
        groups.append(group)
        for row in rows:
            t, delta = row["thickness_mm"], row["shortening_mm"]
            punch, opening = map(float, row["tool"].split("-"))
            assert punch == 1 and t > 0 and delta < 0 and opening > 0
            radius = t
            allowance = 2 * (radius + t) + delta
            k = (allowance / (math.pi / 2) - radius) / t
            assert 0 <= k <= 1
            assert abs(math.pi / 2 * (radius + k*t) - 2*(radius+t) - delta) < 1e-12
            tools.append(dict(id=f"zc-workshop-20261201:row-{row['row']:02d}",
                group_id=group_id, group_name=group["name"],
                name=f"{grade} t{t:g} R1/V{opening:g}", manufacturer="", punch="R1",
                note=TEXT[language]["note"].format(row=row["row"],delta=delta,v=opening),
                thickness_mm=t, opening_mm=opening, inside_radius_mm=radius, k_factor=k,
                minimum_angle=90, maximum_angle=90, preferred=False,
                allowance_method="deduction_90", deduction90_mm=-delta))
    assert len(tools) == 32 and len({t["id"] for t in tools}) == 32
    return data, dict(format="zima-bending-catalogue", version=2, groups=groups, tools=tools)


def pages(data, catalogue):
    index = DIRECTORY / "0000-index"
    outputs = {}
    metadata = ["[Directory]", "Version=3", "Kind=directory", "Id=3bf92403-c84d-4c33-87d1-fddf127aa46d", "PreventRemoval=true", "AutoIndex=true"]
    metadata += [f"Label\\{code}={text['title']}" for code, text in TEXT.items()]
    outputs[index / "metadata.ini"] = "\n".join(metadata) + "\n"
    by_id = {t["id"]: t for t in catalogue["tools"]}
    for code, text in TEXT.items():
        esc = lambda key: html.escape(text[key])
        rows = []
        for r in data["rows"]:
            preset = by_id.get(f"zc-workshop-20261201:row-{r['row']:02d}")
            delta = f"{r['shortening_mm']:g}" if preset else r["reading"]
            k = f"{preset['k_factor']:.9f}" if preset else "—"
            cells = [r["row"], r["grade"], r["thickness_mm"], r["tool"], delta, k, text["ready" if preset else "unclear"]]
            rows.append("<tr>" + "".join(f"<td>{html.escape(str(c))}</td>" for c in cells) + "</tr>")
        nav = " · ".join(f'<a href="index_{lang}.html" lang="{lang}">{lang.upper()}</a>' for lang in TEXT)
        outputs[index / f"index_{code}.html"] = f'''<!doctype html>
<html lang="{code}"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><title>{esc('title')}</title>
<style>html{{color-scheme:light dark}}body{{font:16px/1.6 system-ui;margin:24px auto;padding:0 20px;max-width:1100px;background:var(--zima-base,#f4f6f8);color:var(--zima-text,#243240)}}a{{color:inherit}}table{{border-collapse:collapse;width:100%;font-variant-numeric:tabular-nums}}th,td{{padding:7px 10px;border-bottom:1px solid #8794a3;text-align:left}}thead{{background:#607d8b;color:white}}.table{{overflow:auto}}code{{white-space:normal}}@media(prefers-color-scheme:dark){{body{{background:var(--zima-base,#1c2229);color:var(--zima-text,#e3eaf0)}}}}</style></head>
<body><nav>{nav}</nav><h1>{esc('title')}</h1><p>{esc('intro')}</p><p>{esc('use')}</p><p>{esc('limits')}</p>
<p><code>L = A + B + Δ; BD90 = −Δ; BA = 2(Ri + t) − BD90; α = 90°</code></p>
<div class="table"><table><thead><tr><th>#</th><th>{esc('grade')}</th><th>{esc('thickness')} [mm]</th><th>R + V</th><th>{esc('shortening')} Δ [mm]</th><th>K (Ri = t)</th><th>{esc('status')}</th></tr></thead><tbody>{''.join(rows)}</tbody></table></div>
<p><a href="../{data['source_image']}">{esc('photo')}</a> · <a href="../workshop-source-20261201.json">JSON</a></p></body></html>
'''
    return outputs


def merge(existing, incoming):
    merged = copy.deepcopy(existing)
    groups = {g["id"]: g for g in merged["groups"]}
    for g in incoming["groups"]:
        if g["id"] not in groups:
            merged["groups"].append(copy.deepcopy(g)); groups[g["id"]] = merged["groups"][-1]
        else:
            current = groups[g["id"]]
            current["thicknesses"] = sorted(set(current["thicknesses"]) | set(g["thicknesses"]))
    ids = {t["id"] for t in merged["tools"]}
    for t in incoming["tools"]:
        if t["id"] not in ids:
            added = copy.deepcopy(t); added["group_name"] = groups[t["group_id"]]["name"]
            merged["tools"].append(added); ids.add(t["id"])
    return merged


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", action="store_true")
    parser.add_argument("--install", type=Path, help="Explicitly append missing records to this catalogue; preserve authored rows")
    parser.add_argument("--language", choices=TEXT, default="en")
    args = parser.parse_args()
    data, catalogue = build()
    outputs = pages(data, catalogue)
    outputs[DIRECTORY / "workshop-presets.json"] = json.dumps(catalogue, ensure_ascii=False, indent=2) + "\n"
    for path, content in outputs.items():
        if args.check:
            assert path.read_text(encoding="utf-8") == content, f"Stale generated file: {path}"
        else:
            path.parent.mkdir(parents=True, exist_ok=True); path.write_text(content, encoding="utf-8")
    if args.install:
        assert not args.check, "Check mode cannot install"
        target = args.install.resolve(); original = target.read_bytes()
        current = json.loads(original); incoming = build(args.language)[1]
        result = merge(current, incoming)
        assert merge(result, incoming) == result
        assert all(t in result["tools"] for t in current["tools"])
        if result != current:
            fd, temporary = tempfile.mkstemp(prefix=".workshop-import-", suffix=".tmp", dir=target.parent)
            try:
                with os.fdopen(fd, "w", encoding="utf-8") as file:
                    file.write(json.dumps(result, ensure_ascii=False, indent=2) + "\n")
                assert target.read_bytes() == original, "Catalogue changed during import; retry from current data"
                os.replace(temporary, target)
            finally:
                if os.path.exists(temporary): os.unlink(temporary)
        print(f"Catalogue: {len(current['tools'])} -> {len(result['tools'])}; existing tools preserved")
    print("33 source rows; 32 native presets; row 10 excluded; seven localized pages; exact shortening reconstruction passed")


if __name__ == "__main__":
    main()
