// Keep ordinary drop-down menus on the page. A separate Chromium popup can leave
// an unpainted strip next to the options on scaled displays.
(() => {
  if (!/^https?:$/.test(location.protocol) ||
      !CSS.supports('appearance', 'base-select') ||
      !CSS.supports('selector(select::picker(select))')) return;
  // Preserve list boxes, multi-selects and the site's own form controls.
  const selector = 'select:not([multiple]):is(:not([size]),[size="1"],[size="0"])';
  const sheet = new CSSStyleSheet();
  sheet.replaceSync(`
    ${selector}, ${selector}::picker(select) { appearance: base-select !important; }
    ${selector}::picker(select) { max-block-size: min(60dvh, 36em); max-inline-size: 98vw; overflow: auto; }
    :where(${selector}) option { padding: .35em .7em; }
    ${selector} option:checked { font-weight: bold; }
    ${selector} option:is(:focus-visible, :hover):enabled { background: Highlight !important; color: HighlightText !important; }
  `);
  document.adoptedStyleSheets = [...document.adoptedStyleSheets, sheet];
})();
