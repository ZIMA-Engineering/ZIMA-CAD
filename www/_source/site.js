/* Shared, dependency-free browser behavior; also works with local file URLs. */
(() => {
  'use strict';
  const root = document.documentElement;
  const read = key => { try { return localStorage.getItem(key); } catch { return null; } };
  const write = (key, value) => { try { localStorage.setItem(key, value); } catch { /* Offline/private mode. */ } };
  document.querySelectorAll('.languages a[hreflang]').forEach(link => {
    link.addEventListener('click', () => write('zima-site-language', link.hreflang));
  });
  root.dataset.theme = read('zima-site-theme') === 'light' ? 'light' : 'dark';
  document.querySelector('.theme-toggle')?.addEventListener('click', () => {
    root.dataset.theme = root.dataset.theme === 'light' ? 'dark' : 'light';
    write('zima-site-theme', root.dataset.theme);
  });
  const menu = document.querySelector('.menu-toggle');
  const nav = document.querySelector('#main-nav');
  menu?.addEventListener('click', () => {
    const expanded = nav.classList.toggle('open');
    menu.setAttribute('aria-expanded', String(expanded));
  });
  document.addEventListener('keydown', event => {
    if (event.key === 'Escape') {
      nav?.classList.remove('open');
      menu?.setAttribute('aria-expanded', 'false');
      document.querySelectorAll('details[open]').forEach(item => item.removeAttribute('open'));
    }
  });
  const lightbox = document.querySelector('.lightbox');
  const zoom = lightbox?.querySelector('.lightbox-zoom');
  const imageViewport = lightbox?.querySelector('.lightbox-viewport');
  const setImageSize = actual => {
    if (!lightbox || !zoom || !imageViewport) return;
    lightbox.dataset.actualSize = String(actual);
    zoom.textContent = actual ? zoom.dataset.fit : zoom.dataset.actual;
    imageViewport.scrollTop = 0;
    imageViewport.scrollLeft = 0;
  };
  let opener;
  document.querySelectorAll('.image-open').forEach(button => {
    button.addEventListener('click', () => {
      opener = button;
      const image = button.querySelector('img');
      const large = lightbox.querySelector('img');
      setImageSize(false);
      large.src = image.currentSrc || image.src;
      large.alt = image.alt;
      lightbox.querySelector('p').textContent = image.alt;
      lightbox.showModal();
    });
  });
  zoom?.addEventListener('click', () => setImageSize(lightbox.dataset.actualSize !== 'true'));
  lightbox?.querySelector('.lightbox-close').addEventListener('click', () => lightbox.close());
  lightbox?.addEventListener('click', event => { if (event.target === lightbox) lightbox.close(); });
  lightbox?.addEventListener('close', () => { setImageSize(false); opener?.focus(); });

  const showcase = document.querySelector('.showcase');
  if (showcase) {
    const slides = [...showcase.querySelectorAll('.slide')];
    const dots = [...showcase.querySelectorAll('.slide-dot')];
    if (slides.length > 1) {
      const motion = matchMedia('(prefers-reduced-motion: reduce)');
      let paused = motion.matches;
      let hover = false;
      let timer;
      let current = 0;
      const pause = showcase.querySelector('.slide-pause');
      const schedule = () => {
        clearTimeout(timer);
        if (!paused && !hover && !document.hidden && !lightbox.open) timer = setTimeout(() => show(current + 1), Number(showcase.dataset.interval));
      };
      const show = index => {
        current = (index + slides.length) % slides.length;
        slides.forEach((slide, i) => {
          slide.hidden = i !== current;
          const video = slide.querySelector('video');
          if (video) {
            if (i === current && !paused) video.play().catch(() => {});
            else video.pause();
          }
        });
        dots.forEach((dot, i) => dot.setAttribute('aria-pressed', String(i === current)));
        schedule();
      };
      const updatePause = () => {
        pause.textContent = paused ? '▷' : 'Ⅱ';
        pause.setAttribute('aria-label', paused ? pause.dataset.play : pause.dataset.pause);
        const video = slides[current]?.querySelector('video');
        if (video) {
          if (paused) video.pause();
          else video.play().catch(() => {});
        }
      };
      showcase.querySelector('.slide-prev').addEventListener('click', () => show(current - 1));
      showcase.querySelector('.slide-next').addEventListener('click', () => show(current + 1));
      dots.forEach((dot, i) => dot.addEventListener('click', () => show(i)));
      pause.addEventListener('click', () => { paused = !paused; updatePause(); schedule(); });
      showcase.addEventListener('mouseenter', () => { hover = true; schedule(); });
      showcase.addEventListener('mouseleave', () => { hover = false; schedule(); });
      showcase.addEventListener('focusin', () => { hover = true; schedule(); });
      showcase.addEventListener('focusout', event => { if (!showcase.contains(event.relatedTarget)) { hover = false; schedule(); } });
      document.addEventListener('visibilitychange', () => {
        const video = slides[current]?.querySelector('video');
        if (video) {
          if (document.hidden || paused) video.pause();
          else video.play().catch(() => {});
        }
        schedule();
      });
      lightbox.addEventListener('close', schedule);
      motion.addEventListener('change', () => { paused = motion.matches; updatePause(); schedule(); });
      updatePause(); show(current);
    }
  }

  const search = document.querySelector('#guide-search');
  if (search) {
    const normalize = value => value.normalize('NFD').replace(/[\u0300-\u036f]/g, '').toLocaleLowerCase(root.lang);
    const groups = [...document.querySelectorAll('.guide-group')];
    const filters = [...document.querySelectorAll('[data-guide-filter]')];
    const counter = document.querySelector('#guide-result-count');
    const searchOnly = document.querySelector('[data-search-only]');
    const categories = document.querySelector('.guide-category-grid');
    const entries = [...document.querySelectorAll('.guide-tile')].map(tile => ({
      tile, text: normalize(tile.dataset.search), group: tile.closest('.guide-group')?.dataset.guideGroup
    }));
    let selectedGroup = 'all';
    const update = () => {
      const words = normalize(search.value.trim()).split(/\s+/).filter(Boolean);
      if (searchOnly) searchOnly.hidden = words.length === 0;
      if (categories && searchOnly) categories.hidden = words.length !== 0;
      let count = 0;
      entries.forEach(({ tile, text, group }) => {
        tile.hidden = (selectedGroup !== 'all' && selectedGroup !== group) || !words.every(word => text.includes(word));
        if (!tile.hidden) count++;
      });
      groups.forEach(group => { group.hidden = !group.querySelector('.guide-tile:not([hidden])'); });
      filters.forEach(button => button.setAttribute('aria-pressed', String(button.dataset.guideFilter === selectedGroup)));
      if (counter) counter.textContent = counter.dataset.template.replace('{count}', String(count));
      document.querySelector('#no-results').hidden = count !== 0;
    };
    search.addEventListener('input', update);
    filters.forEach(button => button.addEventListener('click', () => {
      selectedGroup = button.dataset.guideFilter;
      update();
    }));
    update();
  }
  document.querySelectorAll('[data-marker]').forEach(button => {
    button.addEventListener('click', () => {
      document.querySelectorAll('[data-marker]').forEach(other => other.setAttribute('aria-pressed', String(other.dataset.marker === button.dataset.marker)));
      if (button.classList.contains('hotspot')) document.querySelector('#marker-' + button.dataset.marker)?.scrollIntoView({ block: 'nearest', behavior: matchMedia('(prefers-reduced-motion: reduce)').matches ? 'instant' : 'smooth' });
    });
  });
  document.querySelectorAll('.annotated-image img').forEach(image => {
    const classify = () => { if (image.naturalHeight > image.naturalWidth) image.classList.add('portrait'); };
    if (image.complete) classify(); else image.addEventListener('load', classify);
  });
})();
