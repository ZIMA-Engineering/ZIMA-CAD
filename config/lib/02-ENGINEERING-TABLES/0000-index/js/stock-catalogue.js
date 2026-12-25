// The choice belongs to the current reference table. Never change a CAD document.
for (const block of document.querySelectorAll('.stock-catalogue')) {
    const rows = [...block.querySelectorAll('tbody tr')];
    const search = block.querySelector('input[type=search]');
    const count = block.querySelector('output');
    const chosen = block.querySelector('input[readonly]');
    const normalize = s => s.toLowerCase().replaceAll(',', '.').replaceAll('×', 'x').replace(/\s*x\s*/g, 'x');
    const update = row => {
        if (!row || !chosen) return;
        document.querySelectorAll('tr.reference-selected-row').forEach(previous => {
            previous.classList.remove('reference-selected-row');
        });
        row.classList.add('reference-selected-row');
        const cells = [...row.cells].slice(0, -1);
        chosen.value = cells.map(cell => cell.querySelector('select')?.value || cell.textContent)
            .filter(value => value && value !== '—').join(' · ');
    };
    const entries = rows.map(row => {
        const choices = row.querySelector('select');
        const options = choices ? [...choices.options] : [];
        const text = normalize([...row.cells].filter(cell => !cell.querySelector('select')).map(cell => cell.textContent).join(' '));
        return {row, choices, options, text};
    });
    function filter() {
        const terms = normalize(search.value).trim().split(/\s+/);
        let visible = 0;
        for (const {row, choices, options, text} of entries) {
            const matches = value => terms.every(term => value.includes(term));
            const match = option => matches(text + ' ' + normalize(option.value));
            row.hidden = choices ? !options.some(match) : !matches(text);
            if (!row.hidden) {
                visible++;
                if (choices && !match(choices.selectedOptions[0])) choices.value = options.find(match).value;
            }
        }
        count.value = visible + ' / ' + rows.length;
        if (chosen) chosen.value = '';
        block.querySelector('tr.reference-selected-row')?.classList.remove('reference-selected-row');
        block.querySelector('.table-scroll').scrollTop = 0;
    }
    block.addEventListener('change', event => update(event.target.closest('tr')));
    block.addEventListener('click', event => {
        if (event.target.closest('a')) return;
        const row = event.target.closest('tbody tr');
        update(row);
    });
    search.addEventListener('input', filter);
    filter();
}
