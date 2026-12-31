/* Select a language only for neutral website entry pages. */
(() => {
  'use strict';
  const supported = ['cs', 'en', 'de', 'fr', 'it', 'pl', 'ru', 'es', 'pt', 'zh', 'ja', 'ar', 'fa', 'he', 'tr', 'hi'];
  let selected;
  try { selected = localStorage.getItem('zima-site-language'); } catch { /* Private mode. */ }
  if (!supported.includes(selected)) {
    selected = (navigator.languages?.length ? navigator.languages : [navigator.language])
      .map(language => String(language).toLowerCase().split(/[-_]/)[0])
      .find(language => supported.includes(language)) || 'en';
  }
  location.replace('0000-index/index_' + selected + '.html' + location.search + location.hash);
})();
