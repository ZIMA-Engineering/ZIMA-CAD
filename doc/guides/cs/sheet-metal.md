# Plechové díly

## Než začnete

Aktivujte upravitelné těleso dílu a pomocí tlačítek pracovních prostředí zvolte **Plechy**. Pro
následující postup rozvinutí použijte vypočtený plechový model s definovanými
tabulemi a ohyby.

## Postup

1. Otevřete **Vlastnosti plechu…**. Zkontrolujte tloušťku materiálu a K faktor
   používaný v dílu; potvrďte požadované nastavení.
2. Prohlédněte ohnutý model. Před vytvořením rozvinutého stavu ověřte směry ohybů
   a strany materiálu.
3. Zvolte **Rozvinout**. Ponechte všechny použitelné oblasti, nebo zapněte výběr
   jednotlivých prvků a požadované oblasti vyberte ve stromu či pohledu.
4. Potvrďte **OK** a prohlédněte rozvinutou geometrii. Uložte díl a potom použijte příkaz **DXF** v panelu plechových nástrojů pro podporovaný export rozvinu.
5. Pokud navazující historie opět potřebuje ohnutý stav, použijte **Ohnout zpět**.

## Co zkontrolovat

Na vybrané hraně zvolte **První konec**, **Střed hrany** nebo **Druhý konec**. Aktivní
poloha svítí azurově. U navázaného rotačního plechu se zamkne rovina skici, směr rotace
a prohození stran. U přechodového jazýčku vyberte kruhovou hranu. Při změně šířky
zůstane zvolený konec zarovnaný. Posun se ukládá vůči středu oblouku. Po úpravě
původního oblouku ho zkontrolujte.

Pro stejný rozsah řezu plechem na obě strany zaškrtněte **Symetricky**. Po vypnutí
můžete nastavit **Stranu 1** a **Stranu 2** zvlášť. Pro jednostranný řez zvolte na druhé
straně **Bez operace**.

Rozvinout a Ohnout zpět jsou operace historie; předchozí definice zůstávají
dostupné. Změny provádějte opětovným otevřením vlastností nebo pomocí Zpět/Znovu
u již potvrzených akcí.

Ověřte rozměry rozvinu podle vašeho výrobního postupu. Výchozí K faktor není
kalibrací pro konkrétní materiál. **Plech z tělesa** rozpoznává podporované
tečně navazující rovinné a válcové povrchy; libovolná volná geometrie do tohoto
rozpoznávání nespadá.

Viz [plechy](../../SHEET_METAL.md), [stavy plechu](../../SHEET_STATE_DEVELOPMENT.md)
a [převod a DXF](../../SHEET_EXCHANGE.md).

## Rozvinuté varianty pro výkresy

Klikněte pravým tlačítkem na libovolný **Rozvin** ve stromu a zvolte
**Vytvořit rozvinutou variantu…**. Otevře se běžná Family Table s novým řádkem
a zapnutým vybraným Rozvinem. Upravte případně název a potvrďte **OK**;
**Zrušit** návrh zahodí. Existující řádky zůstanou zachované. Při shodném názvu
se nabídne další číslo.

V **Globálním nastavení → Plechy** nastavte **Příponu názvu rozvinuté varianty**.
Výchozí `_flat` vytvoří ze souboru `konzola.prtz` název `konzola_flat`.
Konfigurace pracovního adresáře má přednost před globální hodnotou. Variantu
potom vyberete jako zdroj výkresu běžným postupem přes Family Table.

Rozvin nemusí být poslední. Navazující operace si ponechají definice i stav
potlačení a normálně se vypočítají. Pozdější Ohnout zpět může výsledek znovu
ohnout; neplatné návaznosti zůstanou chybami výpočtu, které řeší uživatel.

![Nastavení názvu rozvinuté varianty](../images/cs/sheet-flat-settings.png)

## Volitelné tabulky ohýbání

V **Globální nastavení → Plechy** otevřete **Upravit tabulky ohýbání…**. Vyberte
nebo přidejte technologickou skupinu materiálu, tloušťky a nástroje ověřené ve
vaší dílně. Skupiny jsou nezávislé na fyzikálním materiálu dílu. Řádek obsahuje
název matrice, rozevření V, vnitřní poloměr Ri, K-faktor, rozsah úhlů a volitelně
výrobce, razník a poznámku. Vnější poloměr je Ri + tloušťka plechu. Samotná
matrice neurčuje univerzální K-faktor; dodané skupiny neobsahují smyšlené kalibrace.

Pro každou skupinu a tloušťku lze označit jeden výchozí nástroj. Zapnutí tabulek
a volba skupiny v globálním nastavení nastaví výchozí údaje nových dílů.
**Vlastnosti plechu…** určují výchozí nástroj dílu; ve vlastnostech jednotlivého
ohybu nebo ohybu podle čáry lze vybrat jiný vhodný nástroj. **Ruční hodnoty**
zachovají aktuální čísla pro ruční úpravy. U **Plechu z tělesa** se nabízejí jen
nástroje odpovídající zdrojovému poloměru. Volba mění K a výrobní poznámku,
zdrojový poloměr zachová.

**OK** editoru uloží katalog, **Zrušit** zahodí jeho změny. Přiřazené údaje se
ukládají také přímo do dílu; pozdější změna katalogu existující modely automaticky
nezmění. Ve výkresu přes **Zobrazit/Skrýt → Symboly** zobrazíte úhel ohybu, Ri,
matrici a V, také u rozvinuté varianty. Tabulka nepočítá sílu lisu, odpružení ani
kolize stroje.

![Editor tabulek s ukázkovými údaji dílny](../images/cs/bending-tools.png)
