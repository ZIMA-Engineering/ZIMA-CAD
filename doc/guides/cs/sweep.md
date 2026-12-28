# Tažení

## Než začnete

Aktivujte upravitelné těleso dílu. Podle požadované dráhy zvolte **2D tažení**,
**3D tažení** nebo **H-tažení**; jde o samostatné nástroje.

## Postup: 2D tažení

1. Umístěte kontejner a zvolte rovinu dráhy **XY / XZ / YZ**.
2. Použijte tlačítko **Skica dráhy…**. Nakreslete jednu souvislou otevřenou dráhu nebo podporovaný uzavřený řetězec. Otevřená dráha může začínat mimo počátek; první stanici určuje její zadaný směr. Dokončete skicu.
3. Tlačítkem **Skica** otevřete skicu první stanice a vytvořte neprázdný profil. Jeho rovina je
   kolmá k tečně dráhy.
4. Další profily přidávejte podle potřeby. Prázdná pozdější stanice přebírá předchozí profil; závěrečná stanice uzavřené dráhy používá první profil. Jiný zadaný profil vytváří přechod.
5. Vyberte **Těleso**, **Tenkostěnný prvek** nebo **Plocha**, zkontrolujte materiálovou
   operaci a potvrďte **OK**. **Zrušit** zahodí nepotvrzené úpravy.

## Co zkontrolovat

Tenkostěnný výsledek vyžaduje tloušťku a stranu. Plošný výsledek nemá uzavírací
čela a dovoluje pouze přičítání. U 3D tažení použijte **Pořadí bodů** ke spárování
hranic profilů. Šroubové tažení vyžaduje základní kružnici a počáteční bod,
radiální vodítko, stoupání a průřez.

**Vlastní přesnost** mění toleranci aproximace tělesa v milimetrech, nikoli pouze
kvalitu zobrazení. Zachovejte přesnost požadovanou vaším modelem.

Viz [2D tažení](../../SWEEP_2D.md), [3D tažení](../../3D_CURVE_AND_SWEEP.md)
a [šroubové tažení](../../HELICAL_SWEEP.md).

## Hadice nebo kabel

V okně **Vlastnosti pružnosti** zvolte **Hadice nebo kabel**. Vyberte plochu otevřeného objemového 2D nebo 3D tažení nebo jeho položku ve stromu. Tažení ponechte v samostatném tělese. Nastavte minimální poloměr ohybu. Nula kontrolu vypne. Při hodnotě 0,5 se průhyb rozloží souměrně.

Klikněte na **Vyzkoušet** a táhněte za fialový ovladač. Konec se posouvá ve směru tětivy posledního úseku. Každý úsek si drží délku. Mezilehlé úchyty stojí na místě a dovolí natočení, pokud směr neurčuje tečna 3D křivky. Pro posun po přímce můžete vstup propojit s posuvným kloubem. Napnutá hadice omezí zdvih. Při nepřípustném ohybu zůstane poslední platná poloha.

![Hadice nebo kabel](../images/cs/hose.png)

Ve **Vlastnostech mechanismu** zvolte **Přidat vstup pružnosti**. U hadice zvolte **Pohyblivé koncovky** a pro každý konec vyberte součást mechanismu. Vyberete-li samotnou hadici, zůstane tento konec pevný vůči jejímu tělesu. Výchozí poloha určuje vzdálenost i natočení vůči součásti. Před spuštěním umístěte konce na přípojky a ponechte rezervu délky pro ohyb. Po přípravě pohybu můžete za pohyblivou koncovku táhnout a pomocí kroužků ji otáčet v mezích kloubů. Osa X leží ve směru tečny.

![Pohyblivé koncovky](../images/cs/hose-ends.png)
