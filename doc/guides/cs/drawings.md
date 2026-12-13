# Výkresy

## Než začnete

Připravte zdrojový díl nebo sestavu. Výkres (`.drwz`) uchovává odkaz na zdroj,
listy, pohledy a anotace.

## Startovací soubory a výchozí pohled

V **Globálním nastavení > Výkres** vyberte startovací výkres (`.drwz`) s vlastními listy, rámečkem a razítkem. Tlačítka **Procházet**, **Vytvořit novou** a **Otevřít pro úpravu** slouží k výběru nebo úpravě šablony. Vytvořit/Otevřít zároveň uloží nastavení. Startovací výkres neobsahuje zdroje modelu ani pohledy.

Zvolte výchozí pohled Front, Back, Left, Right, Top, Bottom nebo izometrický, způsob zobrazení a tečné hrany (silné, tenké nebo skryté). Tyto volby se projeví už v náhledu při vkládání. Když vypnete **Po umístění pohledu otevřít vlastnosti**, kliknutí pohled rovnou vytvoří. Escape vložení zruší. Projekční pohledy přebírají nastavení rodiče.

![Startovací soubory a výchozí pohled](../images/dialogs/cs/drawing-settings.png)

## Postup

1. Zvolte **Soubor > Nový**, v dialogu vyberte **Výkres** a zadejte název. Potvrďte **OK** a vyberte zdrojový model, nebo použijte **Výkres** v záhlaví stromu otevřeného zdroje.
2. Zkontrolujte formát listu, rámeček a popisové pole. **Formát** mění aktivní
   list; spodní tlačítko **+** přidá další list.
3. Zvolte **Vložit pohled** a umístěte pohled. Pokud se otevřou Vlastnosti, ověřte orientaci, měřítko a zobrazení a potvrďte **OK**.
4. Přidejte potřebné kóty a text. **Zobrazit / skrýt kóty…** zpřístupňuje podporované
   zdrojové kóty, osy a pomocnou geometrii ve vybraném pohledu.
5. Uložte výkres a použijte odpovídající export do PDF, DXF aktuálního listu
   nebo obrázku listu či oblasti.

## Co zkontrolovat

Před exportem ověřte měřítko, reference anotací a čitelnost textu. Souřadnice X
listu roste doleva od počátku v pravém dolním rohu; jde o záměrnou konvenci.
Změna formátu toto ukotvení zachovává.

Vlastnosti pohledu slouží i k úpravě existujících pohledů. Zrušit zahodí
nepotvrzené změny. Pro aktualizaci z aktuálních zdrojových dat použijte
**Regenerovat**. Chybějící reference se označí jako nevyřešená místo tichého
připojení k jiné hraně.

Viz [práce s výkresem](../../USER_MANUAL.md#basic-drawing-workflow)
a [výkresy](../../DRAWINGS.md).

## Formát listu

V seznamu formátů vyberte A3. U výchozí šablony se A4 na výšku (210 × 297 mm) změní na A3 na šířku (420 × 297 mm). Rámeček se přizpůsobí a razítko zůstane ukotvené vpravo. Pokud vlastní rámeček nemá právě jednu odpovídající variantu, nejdřív zvolte vhodný rámeček.
