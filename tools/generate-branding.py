"""Generate the shared vector branding from the approved November 2026 design.

The authored paths are the master; no installed font or raster tracing is needed.
"""
from pathlib import Path
import argparse

ROOT = Path(__file__).resolve().parents[1]
TARGET = ROOT / "resources/branding"

# ZC-1.png: upright Z, azure top, and square terminals on the large C.
MONOGRAM = '''<path fill="{ink}" d="M286 124H466L197 401H484V524H0V418Z"/>
<path fill="{ink}" d="M982 0H743C594 0 472 117 472 262S594 524 743 524H982V403H743C665 403 596 340 596 262S665 124 743 124H982Z"/>
<path fill="{azure}" d="M0 0H511V78L466 124H0Z"/>'''

# ZIMA-CAD-1.png: one geometric A is reused in both positions. The small C's
# terminal is parallel to the ascending outer leg of A (rise 224, run 102).
A = '<path d="M0 224L102 0H156L258 224H200L180 180H78L58 224ZM101 132H157L129 70Z" fill-rule="evenodd"/>'
WORDMARK = '''<path d="M0 0H209V34L85 172H209V224H0V183L117 52H0Z"/>
<path d="M238 0H295V224H238Z"/>
<path d="M325 0H379L457 110L535 0H587V224H531V95L470 179H444L381 95V224H325Z"/>
<g transform="translate(600)">{a}</g>
<path d="M847 88H935V139H847Z"/>
<path d="M1146 0H1065C1005 0 957 49 957 112S1005 224 1065 224H1122L1146 172H1065C1034 172 1013 147 1013 112S1034 52 1065 52H1146Z"/>
<g transform="translate(1150)">{a}</g>
<path d="M1422 0H1520C1587 0 1632 45 1632 112S1587 224 1520 224H1422ZM1476 52V172H1520C1556 172 1576 149 1576 112S1556 52 1520 52Z" fill-rule="evenodd"/>'''.format(a=A)


def svg(width, height, content, title):
    return (f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {width} {height}" '
            f'width="{width}" height="{height}" role="img" aria-label="{title}">\n'
            f'<title>{title}</title>\n{content}\n</svg>\n')


def outputs():
    result = {}
    for theme, ink, azure in (("dark", "#FFFFFF", "#00C8EE"),
                               ("light", "#071729", "#009BC1")):
        mark = MONOGRAM.format(ink=ink, azure=azure)
        word = f'<g fill="{ink}">{WORDMARK}</g>'
        result[f"zc-{theme}.svg"] = svg(982, 524, mark, "ZC")
        result[f"wordmark-{theme}.svg"] = svg(1632, 224, word, "ZIMA-CAD")
        # The wordmark cap height is 64% of the emblem height, matching the
        # approved combined logo. Neither component is stretched.
        lockup = mark + f'\n<g transform="translate(1158 94) scale(1.5)">{word}</g>'
        result[f"lockup-{theme}.svg"] = svg(3606, 524, lockup, "ZC ZIMA-CAD")
    # A subtle boundary keeps the transparent OS icon readable on either panel.
    # The monogram always keeps its natural proportions inside its square canvas.
    icon = '<g transform="translate(21 250)" stroke="#071729" stroke-width="5" stroke-linejoin="round">' + MONOGRAM.format(ink="#FFFFFF", azure="#00C8EE") + '</g>'
    result["app-icon.svg"] = svg(1024, 1024, icon, "ZC")
    result["zc-title.svg"] = result["app-icon.svg"]
    return result


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    for name, content in outputs().items():
        path = TARGET / name
        if args.check:
            assert path.read_text(encoding="utf-8") == content, f"Stale artwork: {path}"
        else:
            path.write_text(content, encoding="utf-8", newline="\n")
    print(f"{'Checked' if args.check else 'Generated'} {len(outputs())} branding SVGs")
