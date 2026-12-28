"""Generate localized factory engineering reference pages (no CAD runtime dependency)."""
import argparse
from decimal import Decimal, InvalidOperation
import html
import hashlib
import json
import os
import re
import uuid
from pathlib import Path

REPOSITORY = Path(__file__).resolve().parents[1]
ROOT = REPOSITORY / "config/lib/02-ENGINEERING-TABLES/01-GENERAL-STANDARDS/01-UNITS"
DATA = REPOSITORY / "tools/data/unit-tables.json"
LANGUAGES = ("cs", "en", "de", "fr", "ru")


def table_blocks(page):
    """A logical reference can contain several readable column groups."""
    yield page
    yield from page.get('sections', [])


def presentation_table_blocks(page):
    """Keep archived source cells intact while omitting optional mass estimates."""
    for block in table_blocks(page):
        if block.get('superseded_display'):
            continue
        if not page.get('omit_approximate_mass'):
            yield block
            continue
        if block.get('stud_length_availability'):
            fine=block['rows'][0]
            headers=[{'literal':'l [mm]'}]
            for coarse,alternative in zip(block['headers'][1:],fine[1:]):
                headers.append({'literal':coarse.removeprefix('symbol_')+
                    (' / '+alternative if isinstance(alternative,str) and alternative not in ('','—','–','-') else '')})
            rows=[[row[0],*['—' if cell in ('','—','–','-') else '✓' for cell in row[1:]]]
                  for row in block['rows'] if isinstance(row[0],str) and row[0].isdigit()]
            yield {**block,'headers':headers,'rows':rows,'heading':'stud_length_availability','preferred_rows':[]}
            continue
        if block.get('approximate_mass_only'):
            continue
        rows=[row for row in block['rows'] if not any(isinstance(cell,dict) and cell.get('key','').startswith('mass_') for cell in row)]
        if rows:
            omitted=set(block.get('approximate_mass_columns',[]))
            if omitted:
                assert all(0<=i<len(block['headers']) for i in omitted)
                indexes=[i for i in range(len(block['headers'])) if i not in omitted]
                yield {**block,'headers':[block['headers'][i] for i in indexes],
                    'rows':[[row[i] for i in indexes] for row in rows]}
            else:yield {**block,'rows':rows}


def screen_table_blocks(page):
    blocks = list(presentation_table_blocks(page))
    if not page.get('thread_dimension_rows'):
        return blocks
    dimensions = [block for block in blocks if block['headers'][0] == 'parameter']
    assert dimensions
    parameters = []
    def parameter_names(block):
        occurrences = {}
        for row in block['rows']:
            name = block.get('parameter_labels', {}).get(json.dumps(row[0], sort_keys=True), row[0])
            token = json.dumps(name, sort_keys=True)
            occurrence = occurrences.get(token, 0)
            occurrences[token] = occurrence + 1
            yield (name, occurrence)
    for block in dimensions:
        for name in parameter_names(block):
            if name not in parameters:
                parameters.append(name)
    rows = []
    for block in dimensions:
        for column, thread in enumerate(block['headers'][1:], 1):
            row = [{'key': thread}, *['—'] * len(parameters)]
            for name, source in zip(parameter_names(block), block['rows']):
                row[1 + parameters.index(name)] = source[column]
            # Retain differing historical variants, even for the same thread.
            if row not in rows:
                rows.append(row)
    combined = {**dimensions[0], 'heading': page['title'],
                'headers': ['symbol_d', *[
                    name if isinstance(name, dict) else {'literal': name}
                    for name, occurrence in parameters]], 'rows': rows, 'preferred_rows': []}
    result = []
    for block in blocks:
        if block is dimensions[0]:
            result.append(combined)
        elif block not in dimensions:
            result.append(block)
    return result


def diagram(kind):
    # Inline vector geometry inherits the reference page's actual text color.
    if kind == 'taper':
        drawing = '<path d="M35 70 L255 22 L255 142 L35 94 Z M15 82 H275 M35 156 H255"/>'
        text = '<text x="20" y="78">d</text><text x="265" y="87">D</text><text x="138" y="174">L</text><text x="219" y="69">α</text>'
    else:
        drawing = '<path d="M35 82 L255 32 L255 112 L35 112 Z M35 127 H255 M35 82 V112 M255 32 V112"/>'
        text = '<text x="15" y="100">h</text><text x="263" y="73">H</text><text x="138" y="148">L</text><text x="207" y="94">β</text>'
    return '<svg class="reference-diagram" viewBox="0 0 300 185" aria-hidden="true"><g fill="none" stroke="currentColor" stroke-width="1.5">' + drawing + '</g><g fill="currentColor" font-family="Arial,sans-serif" font-size="16">' + text + '</g></svg>'


def load_data(source=DATA):
    data = json.loads(source.read_text(encoding="utf-8"))
    common = json.loads((DATA.parent / 'reference-ui.json').read_text(encoding='utf-8'))
    assert common['languages'] == list(LANGUAGES)
    data['labels'] = {**common['labels'], **data['labels']}
    data.setdefault('branding', common.get('branding'))
    assert data["languages"] in (list(LANGUAGES), [*LANGUAGES, "pl"], [*LANGUAGES, "pl", "it"])
    for code, section in (("pl", "polish"), ("it", "italian")):
        if code in data["languages"]:
            for key, translation in common[section].items():
                data["labels"][key] = [*data["labels"][key], translation]
    paths = {page["path"] for page in data["pages"]}
    assert len(paths) == len(data["pages"]) and "" in paths
    for key, values in data["labels"].items():
        assert len(values) == len(data["languages"]) and all(isinstance(v, str) and v.strip() for v in values), key
    for page in data["pages"]:
        path = page["path"]
        assert not path or re.fullmatch(r"[A-Z0-9]+(?:[-.][A-Z0-9]+)*(?:/[A-Z0-9]+(?:[-.][A-Z0-9]+)*)*", path), path
        assert not path or str(Path(path).parent).replace("\\", "/") in paths | {"."}, path
        for key in [page["title"], *page["headers"], *page["notes"]]:
            assert key in data["labels"], key
        for block in table_blocks(page):
            assert all(key in data['labels'] for key in block['headers'])
            if block.get('heading'):
                assert block['heading'] in data['labels']
            for row in block["rows"]:
                assert len(row) == len(block["headers"]), path
                for cell in row:
                    assert isinstance(cell, str) or (set(cell) == {"key"} and cell["key"] in data["labels"]), cell
        assert all(source in data["sources"] for source in page["sources"])
        if page.get('review'):
            assert page['review'] in data['labels'], page['path']
        for figure in page.get('figures', []):
            assert figure['caption'] in data['labels'], page['path']
            root = REPOSITORY / data.get('root', str(ROOT.relative_to(REPOSITORY)))
            target = (root / page['path'] / '0000-index' / figure['path']).resolve()
            assert target.is_relative_to(REPOSITORY) and target.is_file(), figure['path']
            for language, name in figure.get('localized_paths', {}).items():
                assert language in data["languages"]
                localized_target = (root / page['path'] / '0000-index' / name).resolve()
                assert localized_target.is_relative_to(REPOSITORY), name
    return data


def localized(data, key, language):
    return data["labels"][key][data["languages"].index(language)]


def mathematical(text, language):
    # Preserve mathematical data; change only decimal punctuation and typography.
    if language == "en":
        text = re.sub(r"(?<=\d),(?=\d)", ".", text)
    else:
        text = re.sub(r"(?<=\d)\.(?=\d)", ",", text)
    escaped = html.escape(text)
    escaped = re.sub(r"\^(-?\d+)", lambda m: "<sup>" + m[1].replace("-", "−") + "</sup>", escaped)
    escaped = re.sub(r"_([0-9]+)", r"<sub>\1</sub>", escaped)
    escaped = escaped.replace(' | ', '<br>')
    return escaped


def metadata(data, page):
    # Preserve the UUID namespace of previously generated pages.
    identity = data.get("root", str(ROOT.relative_to(REPOSITORY))).replace("02-ENGINEERING-TABLES", "03-ENGINEERING-TABLES")
    identifier = page.get("id") or ("94fca23e-1489-50b3-8754-8914d71186ad" if not page["path"] else str(
        uuid.uuid5(uuid.NAMESPACE_URL, "zima-cad:factory-reference-tables/" + identity + "/" + page["path"])))
    lines = ["[Directory]", "Version=3", "Kind=directory", "Id=" + identifier, "PreventRemoval=true"]
    for language in data["languages"]:
        label = localized(data, page["title"], language)
        if any(c in label for c in ',;"'):
            label = '"' + label.replace('"', '\\"') + '"'
        lines.append("Label\\" + language + "=" + label)
    # Directory Properties may have changed parameters or include settings.
    # Retain catalogue labels for languages outside the source dataset.
    label_keys = {'Label\\' + language for language in data['languages']}
    root = REPOSITORY / data.get("root", str(ROOT.relative_to(REPOSITORY)))
    existing = root / page['path'] / '0000-index/metadata.ini'
    preserved = []
    section = 'Directory'
    if existing.is_file():
        for line in existing.read_text(encoding='utf-8-sig').splitlines():
            if line.startswith('[') and line.endswith(']'):
                section = line[1:-1]
                if section != 'Directory':
                    preserved.append(line)
            elif line.strip():
                key = line.split('=', 1)[0]
                owned = key in {'Version', 'Kind', 'Id', 'PreventRemoval'} or key in label_keys
                if section != 'Directory' or not owned:
                    preserved.append(line)
    if not any(line.startswith('Parameters=') for line in preserved):
        lines.append('Parameters=@Invalid()')
    return "\n".join([*lines, *preserved, ""])


def render(data, page, language, illustrations_only=False):
    tr = lambda key: html.escape(localized(data, key, language))
    depth = len(Path(page["path"]).parts) if page["path"] else 0
    root = REPOSITORY / data.get("root", str(ROOT.relative_to(REPOSITORY)))
    stylesheet = REPOSITORY / "config/lib/02-ENGINEERING-TABLES/0000-index/css/reference-tables.css"
    css = os.path.relpath(stylesheet, root / page['path'] / '0000-index').replace('\\', '/')
    script = os.path.relpath(stylesheet.parent.parent / 'js/reference-tables.js', root / page['path'] / '0000-index').replace('\\', '/')
    navigation = []
    navigation_stem = '01' if illustrations_only else 'index'
    navigation.extend(f'<a lang="{lang}" hreflang="{lang}" href="{navigation_stem}_{lang}.html"'
                      + (' aria-current="page"' if lang == language else '') + f'>{lang.upper()}</a>'
                      for lang in data["languages"])
    brand = ''
    if data.get('branding'):
        branding = data['branding']
        logo = (REPOSITORY / branding['logo']).resolve()
        assert logo.is_relative_to(REPOSITORY) and logo.is_file()
        logo_path = os.path.relpath(logo, root / page['path'] / '0000-index').replace('\\', '/')
        brand = '<img src="' + html.escape(logo_path, quote=True) + '" alt="ZIMA-Engineering">'
        if branding.get('url'):
            assert re.match(r'^https?://', branding['url'])
            brand = '<a class="reference-brand" href="' + html.escape(branding['url'], quote=True) + '">' + brand + '</a>'
        else:
            brand = '<span class="reference-brand">' + brand + '</span>'
    parts = ["<!doctype html>", f'<html lang="{language}">', '<head><meta charset="utf-8">',
             '<meta name="viewport" content="width=device-width, initial-scale=1">',
             '<meta name="color-scheme" content="light dark">',
             f'<title>{tr(page["title"])} · ZIMA-CAD</title>',
             f'<link rel="stylesheet" href="{css}"><script defer src="{script}"></script></head><body>', '<main>',
             '<header class="reference-header">' + f'<h1>{tr(page["title"])}</h1>' + '<nav aria-label="' + tr("section") + '">' + ' '.join(navigation) + '</nav>' + brand + '</header>']
    if page.get('stock_catalogue') and not illustrations_only:
        from stock_catalogues import catalogue
        parts.append(catalogue(root, page, language, tr, script))
    if page.get('review'):
        parts.append('<p class="review-status">' + tr(page['review']) + '</p>')
    if page["rows"]:
        if page.get('row_legend'):
            parts.append('<p class="row-legend">' + tr(page['row_legend']) + '</p>')
        figure_group = page.get('figures_side_by_side') and len(page.get('figures', [])) > 1
        if figure_group:
            parts.append('<div class="reference-figures-side-by-side'+(' reference-figures-side-by-side--wrap' if page.get('figures_wrap') else '')+'">')
        for figure in page.get('figures', []):
            image = figure.get('localized_paths', {}).get(language, figure['path'])
            if not (root / page['path'] / '0000-index' / image).is_file():
                image = figure['path']
            figure_class = 'reference-figure reference-figure--wide' if figure.get('wide') else 'reference-figure'
            figure_style = ''
            if figure.get('aspect_ratio'):
                width,height=figure['aspect_ratio']
                assert 0<width<10000 and 0<height<10000
                figure_style=' style="--reference-figure-ratio:'+format(width/height,'.8g')+'"'
            parts.append('<figure class="' + figure_class + '"'+figure_style+'><img src="' + html.escape(image, quote=True)
                         + '" alt="' + tr(figure['caption']) + '"><figcaption>' + tr(figure['caption']) + '</figcaption></figure>')
        if figure_group:
            parts.append('</div>')
        if illustrations_only:
            return '\n'.join(parts + ['</main></body></html>', ''])
        if page.get('diagram'):
            parts.append(diagram(page['diagram']))
        screen_blocks = screen_table_blocks(page)
        if page.get('continuous_table'):
            headers=page.get('continuous_headers') or list(dict.fromkeys(key for block in screen_blocks for key in block['headers']))
            assert all(block['headers'][0]==headers[0] and set(block['headers'])<=set(headers) for block in screen_blocks)
            rows=[];preferred=[]
            for block in screen_blocks:
                preferred.extend(len(rows)+i for i in block.get('preferred_rows', []))
                rows.extend([[dict(zip(block['headers'],row)).get(key,'—') for key in headers] for row in block['rows']])
            if page.get('continuous_join_keys'):
                def same_cell(first,second):
                    if first==second:return True
                    if not isinstance(first,str) or not isinstance(second,str):return False
                    try:return Decimal(first.replace(',','.'))==Decimal(second.replace(',','.'))
                    except InvalidOperation:return False
                joined=[dict(zip(screen_blocks[0]['headers'],row)) for row in screen_blocks[0]['rows']]
                for block in screen_blocks[1:]:
                    keys=[key for key in page['continuous_join_keys'] if key in block['headers']]
                    assert keys
                    for row in block['rows']:
                        values=dict(zip(block['headers'],row))
                        matches=[target for target in joined if all(same_cell(target.get(key),values[key]) for key in keys)]
                        if not matches:
                            joined.append(values);continue
                        for target in matches:
                            assert all(key not in target or same_cell(target[key],value) for key,value in values.items())
                            for key,value in values.items():target.setdefault(key,value)
                rows=[[row.get(key,'—') for key in headers] for row in joined]
            if page.get('transpose_table'):
                old_headers=headers
                headers=[page.get('transpose_header',headers[0]), *[
                    row[0] if isinstance(row[0],dict) else {'literal':row[0]} for row in rows]]
                rows=[[{'key':old_headers[column]}, *[row[column] for row in rows]] for column in range(1,len(old_headers))]
            screen_blocks=[{**page,'headers':headers,'rows':rows,'preferred_rows':preferred}]
        split_print = any(len(block['headers']) > 7 for block in screen_blocks)
        output_blocks = [(block, False) for block in screen_blocks]
        if split_print:
            for block in screen_blocks:
                columns = len(block['headers'])
                for start in range(1, columns, 6) if columns > 7 else [1]:
                    indexes = [0, *range(start, min(columns, start + 6))] if columns > 7 else list(range(columns))
                    output_blocks.append(({**block, 'headers': [block['headers'][i] for i in indexes],
                                           'rows': [[row[i] for i in indexes] for row in block['rows']]}, True))
        for block, print_copy in output_blocks:
            if split_print:
                parts.append('<div class="print-only">' if print_copy else '<div class="screen-only">')
            if block.get('heading'):
                parts.append('<h2>'+tr(block['heading'])+'</h2>')
            if block is not page and block.get('review') and block['review'] != page.get('review'):
                parts.append('<p class="review-status">' + tr(block['review']) + '</p>')
            frozen = ' table-scroll--frozen' if page.get('freeze_header') and not print_copy else ''
            focus = f' tabindex="0" role="region" aria-label="{tr(block.get("heading", page["title"]))}"' if frozen else ''
            if page.get("dimension_filters") and not print_copy:
                parts.append('<form class="dimension-filter" hidden>')
                for i,key in enumerate(block['headers']):
                    hint = tr("dim_hint" if i else "dim_find")
                    parts.append(f'<label>{tr(key)}<input type="search" autocomplete="off"'
                                 f' placeholder="{hint if not i else "20–30"}" title="{hint}"></label>')
                parts.append(f'<button type="reset">{tr("dim_clear")}</button>'
                             '<output aria-live="polite"></output></form>')
            parts += [f'<div class="table-scroll{frozen}"{focus}><table>', f'<caption>{tr(page["title"])}</caption>',
                      '<thead><tr>' + ''.join('<th scope="col">' +
                          (tr(key['key']) if 'key' in key else mathematical(key['literal'],language))
                          + '</th>' if isinstance(key,dict) else f'<th scope="col">{tr(key)}</th>'
                          for key in block["headers"]) + '</tr></thead><tbody>']
            preferred=set(block.get('preferred_rows', []))
            for row_index,row in enumerate(block["rows"]):
                cells = []
                for column, cell in enumerate(row):
                    tag = 'th scope="row"' if column == 0 else 'td'
                    ending = 'th' if column == 0 else 'td'
                    if isinstance(cell, dict):
                        value = tr(cell["key"])
                    else:
                        value = mathematical(cell, language)
                        tag += ' class="formula"'
                    cells.append(f'<{tag}>{value}</{ending}>')
                parts.append(('<tr class="preferred-row">' if row_index in preferred else '<tr>') + ''.join(cells) + '</tr>')
            parts += ['</tbody></table></div>']
            if split_print:
                parts.append('</div>')
    def child_navigation(parent):
        links = []
        for child in data['pages']:
            if not child['path'] or str(Path(child['path']).parent).replace('\\', '/') != (parent or '.'):
                continue
            if child['rows'] or child.get('stock_catalogue'):
                href = os.path.relpath(root / child['path'] / '0000-index' / f'index_{language}.html',
                                       root / page['path'] / '0000-index').replace('\\', '/')
                links.append(f'<li><a href="{html.escape(href, quote=True)}">{tr(child["title"])}</a></li>')
            else:
                descendants = child_navigation(child['path'])
                if descendants:
                    links.append(f'<li><span>{tr(child["title"])}</span>{descendants}</li>')
        return '<ul class="topics">' + ''.join(links) + '</ul>' if links else ''
    if not page.get('hide_child_navigation'):
        parts.append(child_navigation(page['path']))
    parts += ['<aside>' + ''.join(f'<p>{tr(key)}</p>' for key in page["notes"]) + '</aside>']
    links = [f'<a href="{html.escape(data["sources"][key]["url"], quote=True)}">'
             + html.escape(data["sources"][key]["label"]) + '</a>' for key in page["sources"]]
    source_line = (tr("sources") + ': ' + ' · '.join(links) + '<br>') if data.get('show_sources', True) else ''
    parts += [f'<footer>{source_line}{tr(page.get("updated_label", "updated"))} · ZIMA Engineering',
              f'<p>{tr("reference_notice")} <span>GPL-3.0-or-later</span></p></footer>',
              '</main></body></html>', '']
    return '\n'.join(parts)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--check', action='store_true', help='Check generated HTML and metadata without writing')
    parser.add_argument('--data', type=Path, default=DATA, help='Reviewed localized table dataset')
    parser.add_argument('--subtree',action='append',default=[],help='Restrict output to this relative catalogue path (repeatable)')
    args = parser.parse_args()
    data = load_data(args.data)
    root = REPOSITORY / data.get("root", str(ROOT.relative_to(REPOSITORY)))
    def selected(path):
        return not args.subtree or any(path == base or path.startswith(base+'/') for base in args.subtree)
    for base in args.subtree:
        if not any(p['path']==base for p in data['pages']):
            parser.error('Unknown catalogue: '+base)
    for retired in data.get('retired_directories', []):
        target=(root/retired).resolve()
        assert target.is_relative_to(root.resolve()) and retired not in {p['path'] for p in data['pages']}
        if target.exists():
            raise SystemExit(f'Retired reference directory reappeared: {target.relative_to(REPOSITORY)}')
    # Reviewed legacy neutral-language pages would otherwise override the
    # automatic directory overview. Remove only the exact captured source file.
    for legacy in data.get('legacy_index_files', []):
        if not selected(Path(legacy['path']).parent.parent.as_posix()):
            continue
        path = (root / legacy['path']).resolve()
        assert path.is_relative_to(root.resolve()) and path.name == 'index.html'
        assert path.parent.name == '0000-index'
        assert path.parent.parent.relative_to(root.resolve()).as_posix() in {p['path'] or '.' for p in data['pages']}
        if path.exists():
            if args.check:
                raise SystemExit(f'Unexpected legacy directory page: {path.relative_to(REPOSITORY)}')
            assert hashlib.sha256(path.read_bytes()).hexdigest() == legacy['sha256'], path
            path.unlink()
    # Native Part catalogues maintain their own illustrations, dimensions and
    # seven-language pages. Keep the legacy rows for source audits only.
    catalogues = set(data.get('native_catalogue_pages', []))
    if catalogues - {page['path'] for page in data['pages']}:
        raise ValueError('Unknown native catalogue page')
    outputs = {}
    for page in data['pages']:
        if not selected(page['path']):
            continue
        index = root / page['path'] / '0000-index'
        if page['path'] in catalogues:
            ini = (index / 'metadata.ini').read_text(encoding='utf-8')
            if not all(marker in ini for marker in ('AutoIndex=true', '[Parts]', '[Files]')):
                raise ValueError(f'Incomplete native catalogue index at {index}')
            for lang in (*LANGUAGES, 'pl', 'it'):
                text = (index / f'index_{lang}.html').read_text(encoding='utf-8')
                if f'Label\\{lang}=' not in ini or f'<html lang="{lang}">' not in text or '<table' not in text:
                    raise ValueError(f'Incomplete native catalogue at {index} ({lang})')
            continue
        outputs[index / 'metadata.ini'] = metadata(data, page)
        # generate-centre-holes.py owns these dimension tables. They are
        # not empty landing pages, even though the archive has no rows.
        if page.get('centre_hole_catalogue'):
            for language in data['languages']:
                text = (index / f'index_{language}.html').read_text(encoding='utf-8')
                if f'<html lang="{language}">' not in text or '<table' not in text or 'centre.svg' not in text:
                    raise ValueError(f'Incomplete centre hole catalogue at {index} ({language})')
            continue
        for language in data["languages"]:
            path = index / f'index_{language}.html'
            if page['rows'] or page.get('stock_catalogue'):
                outputs[path] = render(data, page, language)
            elif path.exists():
                if args.check:
                    raise SystemExit(f'Unexpected directory landing page: {path.relative_to(REPOSITORY)}')
                path.unlink()  # Only the known generated landing pages, never directory contents.
        if page.get('localized_illustrations'):
            assert page.get('figures')
            for language in data["languages"]:
                outputs[index / f'01_{language}.html'] = render(data, page, language, True)
            outputs[index / '01.html'] = render(data, page, 'en', True)
    for path, text in outputs.items():
        if args.check:
            if not path.exists() or path.read_text(encoding='utf-8') != text:
                raise SystemExit(f'Generated file differs: {path.relative_to(REPOSITORY)}')
        elif not path.exists() or path.read_text(encoding='utf-8') != text:
            # Leave unchanged files alone, including metadata currently being
            # read by the native File Manager.
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text(text, encoding='utf-8', newline='\n')
    page_count = sum(path.name.startswith('index_') for path in outputs)
    directories = sum(selected(page['path']) for page in data['pages'])
    preserved = sum(selected(path) for path in catalogues)
    print(f'{directories} directories, {page_count} localized HTML pages, {preserved} native catalogues preserved, '
          + ('checked' if args.check else 'generated'))


if __name__ == '__main__':
    main()
