// One reading marker per page. Delegation also handles long, scrollable tables.
document.addEventListener('click', event => {
    const row = event.target.closest('tbody > tr');
    if (!row || event.target.closest('a, button, input, select, textarea')) return;
    document.querySelectorAll('tr.reference-selected-row').forEach(previous => {
        previous.classList.remove('reference-selected-row');
    });
    row.classList.add('reference-selected-row');
});


// Filter the current block only. Compare numeric cells in mm, independent
// of the decimal separator used by the selected language.
document.querySelectorAll('form.dimension-filter').forEach(form => {
    const viewport = form.nextElementSibling;
    const rows = [...viewport.querySelectorAll('tbody > tr')];
    const fields = [...form.querySelectorAll('input')];
    const normalize = s => s.trim().toLowerCase().replaceAll(',', '.').replaceAll('×', 'x');
    const values = rows.map(row => [...row.cells].map(cell => normalize(cell.textContent)));
    function predicate(field, index) {
        const query = normalize(field.value);
        if (!query) return () => true;
        if (!index) return text => text.includes(query);
        const match = /^(\d+(?:\.\d+)?)(?:\s*(?:-|–|…|\.\.)\s*(\d+(?:\.\d+)?))?$/.exec(query);
        if (!match) return () => false;
        const low = Number(match[1]), high = Number(match[2] || match[1]);
        return text => text !== '' && Number(text) >= low && Number(text) <= high;
    }
    function filter() {
        const tests = fields.map(predicate);
        let count = 0;
        rows.forEach((row, i) => {
            row.hidden = !tests.every((test, j) => test(values[i][j]));
            if (!row.hidden) count++;
        });
        form.querySelector('output').value = count + ' / ' + rows.length;
        viewport.scrollTop = 0;
    }
    form.addEventListener('input', filter);
    form.addEventListener('submit', event => event.preventDefault());
    form.addEventListener('reset', () => queueMicrotask(filter));
    filter();
    form.hidden = false;
});
