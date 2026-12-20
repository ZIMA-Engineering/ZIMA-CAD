# FEM

## Než začnete

Připravte vypočtené objemové těleso v dílu a přiřaďte mu vhodné materiálové
vlastnosti. Zvolte analýzu odpovídající podporovanému fyzikálnímu modelu.

## Postup

1. Deaktivujte aktuální těleso, přejděte tak na kořen dílu a zvolte **Objemový FEM**. V okně **Vlastnosti FEM tělesa** vyberte zdrojové těleso a analýzu, potom potvrďte **OK**.
2. Definujte podmínky: pro mechanickou úlohu podepření, síly nebo tlak;
   pro vedení tepla podporované tepelné podmínky.
3. Výslovně vygenerujte objemovou síť. Před řešením zkontrolujte diagnostiku sítě.
4. V panelu FEM spusťte odpovídající analýzu: **Lineární statika**, **Ustálená teplotní analýza**, **Tepelně-pevnostní analýza**.
5. Podle úlohy zvolte výsledky posunutí, napětí nebo teploty. Prohlédněte extrémy
   a umístěné měřicí body; porovnejte výsledky po zjemnění sítě.

## Co zkontrolovat

Mechanická analýza je izotropní lineárně elastická statika s malými posunutími.
Tepelná analýza je ustálená. Volitelná tepelná roztažnost používá jednosměrné
provázání při malých přetvořeních; kombinovaný režim zahrnuje také sílu a tlak.

Zvětšení deformace mění zobrazení, nikoli vypočtené posunutí. Animace znázorňuje
statickou úlohu, nikoli dynamiku. Kontakt, plasticita, přechodový ohřev
a teplotně závislé vlastnosti jsou mimo tento rozsah.

Definice upravujte ve vlastnostech a při změně vstupů proveďte nový výpočet.
Nativní uložení zachovává podporované definice FEM a reference měření. Samotné
úspěšné vytvoření sítě nebo dokončení řešiče nedokazuje technickou správnost výsledku.

Viz [možnosti a omezení FEM](../../FEM_STATUS.md).

[FEM v sestavě](assembly-fem.md)

<a id="warren"></a>

## Příhradový most ze dvou skic

Otevřete [Warren-12m.prtz](../../../examples/fem/Warren-12m.prtz). Ve stromu klikněte pravým tlačítkem na skupinu **FEM** a zvolte **Prutový FEM**. Skici pásů a diagonál už jsou vybrané. Klikněte na **Vypočítat**.

![Warrenův most ve 3D pohledu s podporami, zatížením a osovými silami](../images/cs/wire-fem.png)

Příkaz **Upravit v tabulkách…** zobrazí všechny uzly a pruty najednou. Pro výsledky v tabulkách spusťte výpočet také v tomto okně.

![Warrenův most po výpočtu se dvěma podporami a pěti silami](../images/cs/warren-truss.png)

V pohledu XY najdete 13 uzlů a 23 prutů. Pět sil po 10 kN míří dolů. V tabulce uzlů posuňte zobrazení doprava ke sloupci Ry. Obě podpěry mají reakci 25 000 N. Modré pruty jsou tažené, oranžové tlačené.

Ve 3D pohledu klikněte na úsečku. Vyberete tak celou skicu. Přepnutím na těleso vyberete všechny jeho skici najednou. Potvrďte tlačítkem **OK**. Zvolte **Podpěra** nebo **Síla** a klikněte na uzel. Pro **Průřez prutu** klikněte na prut. Pro zadání momentu při vytváření studie zapněte **3D rám s tuhými uzly**.

Zadejte podpory, síly v N, modul E v MPa a plochu A v mm². U rovinné soustavy XY zajistěte Z ve všech uzlech. U prostorové soustavy zadejte skutečné vazby. Kloubové pruty přenášejí pouze osovou sílu. Tlačítkem **OK** potvrdíte zadání včetně viditelnosti značek. Pak dokument uložte. Po otevření výpočet spusťte znovu.

<a id="frame"></a>

## Moment v jednom uzlu

**Upravit v tabulkách…** — Na kopii mostu zapněte **3D rám s tuhými uzly**. Všechny uzly se tím změní na tuhé spoje. Na kartě **Momenty v uzlech** zamkněte u uzlu 1 natočení θx, θy a θz. U uzlu 3 zadejte do Mz hodnotu `100000` pro moment 100 N·m kolem globální osy Z. Záporné znaménko obrátí směr. Mx, My a Mz se zadávají v N·mm.

![Moment v uzlu 3 a zajištěné natočení v uzlu 1](../images/cs/frame-moments.png)

Na kartě **Pruty a síly** zkontrolujte E a A. Na kartě **Průřezy a koncové momenty** zadejte G, Iy, Iz, torzní konstantu J a natočení průřezu. Výchozí příklad počítá s plným čtvercem a ν = 0,3. Pozdější změna A tyto hodnoty neupraví.

Klikněte na **Vypočítat rám**. Vpravo v tabulce najdete natočení θ v radiánech a reakční momenty RM v globálních osách. Koncové momenty M1 a M2 jsou v místních osách prutu. Potvrďte tlačítkem **OK** a uložte díl nebo sestavu. Po otevření výpočet spusťte znovu.
