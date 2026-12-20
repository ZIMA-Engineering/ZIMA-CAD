// Keep language menus on the page. A separate Chromium popup can leave
// an unpainted strip next to the options on scaled displays.
(() => {
  if (!/^https?:$/.test(location.protocol) ||
      !CSS.supports('appearance', 'base-select') ||
      !CSS.supports('selector(select::picker(select))')) return;
  const selector = 'select:not([multiple]):is(:not([size]),[size="1"],[size="0"])' +
    ':is([name*="language" i],[id*="language" i],[name="lang" i],' +
        ':has(option[value="en" i]):has(option:is([value="de" i],[value="cs" i],[value="fr" i],[value="es" i],[value="ru" i],[value="it" i],[value="pl" i])))';
  const sheet = new CSSStyleSheet();
  sheet.replaceSync(`
    ${selector}, ${selector}::picker(select) { appearance: base-select !important; }
    ${selector}::picker(select) { max-block-size: min(60vh, 30em); overflow: auto; }
    ${selector} option { padding: .35em .7em; }
    ${selector} option:checked { font-weight: bold; }
    ${selector} option:is(:focus-visible, :hover):enabled { background: Highlight !important; color: HighlightText !important; }
  `);
  document.adoptedStyleSheets = [...document.adoptedStyleSheets, sheet];
})();
