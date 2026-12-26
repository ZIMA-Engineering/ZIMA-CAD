# Správce souborů

Klikněte pravým tlačítkem na díl `.prtz` v seznamu souborů a zvolte **Otevřít**. Stejně funguje dvojklik na název. Pokud je díl už otevřený, aktivuje se jeho záložka a neuložené změny zůstanou zachovány.

## Pracovní adresář

Domeček vás vrátí domů. Ikona složky se šipkou nastaví právě zobrazenou složku jako pracovní adresář.

## Výběr složky

Kliknutím na P-102 zobrazíte její obsah. Poslední ikona v záhlaví vrátí celý zdroj a vybere pracovní adresář.

## Katalogy

Kliknutím na záhlaví sbalíte nebo rozbalíte seznam pod stromem.

## Knihovny výrobců

Příkazem **Přidat z katalogu…** načtete celý strom složek ITEM nebo HIWIN včetně modelů, náhledů a odkazů. **Aktualizovat tento adresář…** přepíše originály, pro které vyšla nová verze, i s vašimi úpravami bez zálohy. Varianty uložte pod jiným názvem. Vlastní přidané soubory zůstanou jen u vás.

## Hromadné přejmenování se zachováním vazeb

Zaškrtněte alespoň dva soubory (.prtz, .asmz, .drwz nebo .toolz) v jedné složce. Klikněte na **Hromadné přejmenování…** na spodní liště nebo v nabídce zaškrtnutého řádku. Vyberte nadřazenou složku zahrnující i související sestavy a výkresy. Uzavřené dokumenty mimo ni se neprohledají.

V ukázce `ZE0026-0100-0001` označte `01` na pozicích 8 a 9 a nahraďte je `02`. Koncovky `0001` a `0002` zůstanou zachované. Pro číselnou řadu zadejte první číslo a krok. Zkontrolujte náhled včetně stejnojmenných výkresů, ponechte zapnutou zálohu, použijte **Zkontrolovat vazby** a potvrďte **OK**.

## Obnovení ze zálohy

Klikni na adresář pravým tlačítkem a vyber **Historie verzí…**. Zvol datum zálohy a potom soubor, podadresář nebo celý adresář. Zkontroluj cíl a seznam změn. **OK** doplní chybějící položky a přepíše uvedené soubory. Ostatní soubory ponechá na místě. Dotčené dokumenty nejdřív zavři. Chceš-li zachovat současný stav, před obnovou použij **Zálohovat adresář…**.

## Záloha osobních zdrojů přes SFTP

V globálním nastavení otevři **Zálohy**, vyber **SFTP · Kopie souborů**, zadej cílovou složku a označ zdroje s různými názvy složek. Nejdřív ověř server v souboru known_hosts pro SSH. Po spuštění se použije soubor klíče nebo agent SSH. Pokud přihlášení selže, zadej heslo k serveru jen pro tuto zálohu. Každý zdroj má vlastní čitelnou složku. ZC porovnává velikost a čas změny, vynechá symbolické odkazy a ponechá na serveru soubory smazané v počítači. Přepsané soubory nemají historii verzí.

## Převod výkresů do PDF

V místní nabídce složky zvol **PS2PDF**. ZC nabídne soubory PS, EPS a PLT s obsahem PostScript. Potřebuješ Ghostscript. Vyber cílovou složku a zdrojové soubory.

Pokud už stejnojmenné PDF existuje, řádek je zašedlý. Zaškrtni **Přepsat existující PDF u vybraných souborů**, zkontroluj řádky s výstrahou a potvrď **OK**. Pro každé PDF vyber jen jeden zdroj. Po změně cílové složky musíš přepsání znovu povolit. Při chybě převodu zůstane původní PDF zachované.

![Převod výkresů do PDF](../images/cs/ps2pdf.png)

## Jak vyzkoušet PDM

V záložce **PDM** pracuj pouze s ukázkovými daty. Zkušební režim běží na tomto počítači. Kdokoli u něj může přepnout jednu ze čtyř identit.

Jako Eva zadej práci Janovi, zvol složku a rozsah čísel. Přepni se na Jana a odpověz na kartě práce. Po odevzdání připoj připomínku ke konkrétní verzi. V přehledu práce můžeš filtrovat podle řešitele a stavu.

![Jak vyzkoušet PDM](../images/cs/pdm.png)
