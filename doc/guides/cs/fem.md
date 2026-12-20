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

Otevřete [Warren-12m.prtz](../../../examples/fem/Warren-12m.prtz). Ve stromu pod **FEM** poklepejte na **Příhradovina 1** a zvolte **Vypočítat**.

Příkaz **Nové prutové FEM** přidá samostatnou studii. V pohledu i ve stromu kliknutí prvek vybere a dvojklik otevře jeho nastavení. Na uzlu změníte typ spojení, na značce upravíte podporu, sílu nebo moment. Přímé pruty mají ve výchozím stavu kloubové spoje. Dvojklikem na obrys profilu upravíte jen vybraný prut.

![Warrenův most ve 3D pohledu s podporami, zatížením a osovými silami](../images/cs/wire-fem.png)

Kliknutím na prut zjistíte osovou sílu a průměrné osové napětí σ = N/A. Znaménko + označuje tah, − tlak a 0 zanedbatelnou osovou sílu. Kliknutím na uzel zjistíte posunutí a reakci.

Most má 13 uzlů a 23 prutů. Pět sil po 10 kN míří dolů. Klikněte postupně na uzly 1 a 13. Svislá reakce v každém z nich je 25 kN. Osové napětí nezahrnuje ohyb.

Pomocí voleb **Zobrazit deformaci** a **Původní tvar** porovnáte oba tvary. V okně **Přehrávač deformace** nastavte zvětšení na 1 pro skutečné posunutí. Animace plynule ukazuje průběh deformace ze statického výpočtu. Síly během přehrávání odpovídají plnému zatížení.

Ve 3D pohledu klikněte na úsečku. Vyberete tak celou skicu. Přepnutím na těleso vyberete všechny jeho skici najednou. Potvrďte tlačítkem **OK**. Zvolte **Podpěra** nebo **Síla** a klikněte na uzel. Pro **Průřez prutu** klikněte na prut. Pro zadání momentu při vytváření studie zapněte **3D rám s tuhými uzly**.

V příkazu **Podpěra** zvolte pro uzel 1 typ **Pevná kloubová**. U uzlu 13 zvolte **Posuvná kloubová** a nastavte **Směr posuvu** na X. Uzel se může posouvat podél X a volně natáčet. Posuny Y a Z jsou zajištěné. Pro jinou kombinaci zvolte **Vlastní omezení**.

![Posuvná kloubová podpěra v uzlu 13 s volným posuvem podél X](../images/cs/warren-truss.png)

Zadejte podpory, síly v N, modul E v MPa a plochu A v mm². U rovinné soustavy XY zajistěte Z ve všech uzlech. U prostorové soustavy zadejte skutečné vazby. Kloubové pruty přenášejí pouze osovou sílu. Tlačítkem **OK** potvrdíte zadání včetně viditelnosti značek. Pak dokument uložte. Po otevření výpočet spusťte znovu.

### Přiřazení průřezu z knihovny

V dílu nebo sestavě zvol **Přiřadit průřez**. Kliknutím ve 3D vyber několik prutů. Dalším kliknutím prut z výběru odebereš. Přes **Vybrat profil…** otevři díl ze strojnických tabulek. ZIMA-CAD načte první skicu prvního tělesa. Použij jednu uzavřenou oblast z úseček, oblouků nebo kružnic. Může obsahovat otvory.

Tyrkysové obrysy leží uprostřed prutů s těžištěm na ose. Zadej úhel nebo použij ±90°. U rámu zadej z tabulek konstantu kroucení J v mm⁴. Plochu a hlavní momenty setrvačnosti určí skica. E a G se nezmění. **OK** uloží obrysy a natočení do studie. Dvojklikem na obrys ho můžeš později pootočit. Volbou **Zobrazit průřezy** obrysy skryješ nebo zobrazíš. Ruční změna plochy nebo momentů setrvačnosti odpojí přiřazený profil.

### Zakřivené pruty

Ve skice vyber kruhový oblouk. ZIMA-CAD zapne 3D rám s tuhými uzly a pro výpočet rozdělí oblouk na krátké přímé prvky. Úsek mezi dvěma spojenými uzly vybíráš jako jeden prut. Průřez sleduje tečnu a jeho natočení se nastavuje uprostřed oblouku. Po výpočtu kliknutím na oblouk zjistíš hodnoty N a N/A v jeho středu. Podél oblouku se můžou měnit a nezahrnují napětí od ohybu. Toto přiblížení použij pro štíhlé pruty s velkým poloměrem ohybu vůči výšce průřezu.

<a id="frame"></a>

## Moment v jednom uzlu

Na kopii mostu otevřete **Nastavení studie…** a zapněte **3D rám s tuhými uzly**. Nechte původní skici vybrané. Vynulování studie odstraní podpěry, zatížení i průřezy. U uzlu 1 zvolte **Vetknutí**. Zvolte **Moment**, klikněte na uzel 3 a do Mz zadejte 100000. To odpovídá 100 N·m kolem globální osy Z. Záporné znaménko obrátí směr.

![Moment v uzlu 3 a zajištěné natočení v uzlu 1](../images/cs/frame-moments.png)

V příkazu **Průřez prutu** zkontrolujte E, A, G, Iy, Iz, torzní konstantu J a natočení průřezu. Výchozí hodnoty předpokládají plný čtverec a ν = 0,3. Samotná změna A ostatní hodnoty neupraví.

Klikněte na **Vypočítat**. Na uzlu odečtete natočení θ v radiánech a reakční momenty RM v globálních osách. Na prutu odečtete koncové momenty M1 a M2 v jeho místních osách. Zadání uchováte uložením dílu nebo sestavy.
