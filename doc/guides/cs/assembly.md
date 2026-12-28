# Sestava

## Než začnete

Připravte nativní díly nebo podsestavy a vytvořte sestavu (`.asmz`). Každý
vložený výskyt má vlastní identitu a umístění.

Pro nástroje dokumentu aktivujte název souboru, pro modelování **Sestavu**. Na větev dvakrát klikněte nebo pravým tlačítkem zvolte **Aktivovat**. Pod **Simulace** najdete **Mechanismy**, FEM, CFD a **Analýza**.

Pro řízení kolena v relacích přes **Vstupy komponent** povolte úhel TURN v dílu a BEND v podsestavě. Propojte BEND s TURN a v nadřazené sestavě ANGLE s BEND. Změňte ANGLE z 90° na 45° a zvolte **Regenerovat**. Zkontrolujte sdílené zdroje a každý uložte samostatně. Varianty Family Table nelze tímto způsobem řídit.

## Postup

1. Pomocí **Vložit komponentu** přidejte díl nebo vnořenou sestavu. Zkontrolujte její výskyt
   ve stromu.
2. Otevřete **Vlastnosti** výskytu. Aktivujte pole reference komponenty,
   vyberte její geometrii a poté odpovídající referenci vlastnící sestavy.
3. Zvolte nabízenou vazbu a hodnotu. Přidávejte nezávislé reference, dokud
   nezůstanou požadované posuvné a rotační stupně volnosti.
4. Zkontrolujte umístění a potvrďte **OK**. **Zrušit** vrátí nepotvrzené změny,
   včetně závislých umístění.
5. Klikněte na komponentu pravým tlačítkem a zvolte **Aktivovat**. Zelená fajfka u **Aktivní** označí, co právě upravujete v sestavě. **Otevřít** zobrazí zdroj v samostatné kartě. Zpět se vrátíte kliknutím na **Aktivní** nebo **Zpět do sestavy**.

Při zadávání reference má viditelná hrana nebo bod těsně u kurzoru přednost před plochou. Osu vyberete i přes materiál. Pravým tlačítkem přepínejte mezi možnostmi, levým výběr potvrďte.

## Jak oříznout a sdílet profily rámu

1. Uložte sestavu, spusťte příkaz **Rámová konstrukce** a vyberte skicu. Zvolte profil a klikněte na **Přiřadit všem**. U jednotlivého prutu můžete v poli **Pootočení** zadat úhel ve stupních.
2. U T-spoje stojny s obloukem vyberte uzel. V řádku stojny zvolte **Oříznout dle profilu** a nastavte pole **Mezera pro svar**. U ohnuté trubky bude výřez kopírovat její vnější povrch. V rohu, kde se přímý prut a konec oblouku stýkají pod úhlem, můžete zvolit **Spoj na pokos**. Poloha řezu zohlední šířky obou profilů.

Pro spoj ve tvaru V nakreslete průběžný prut jako jedinou úsečku. Obě vzpěry ukončete ze stejné strany ve stejném bodě uvnitř této úsečky. ZC je ořízne podle průběžného profilu a mezi sebou na pokos podle jejich šířek.

V přehledu klikněte na **Najít shody**. Zkontrolujte navržené dvojice a klikněte na **Použít shody**. Značka `02 ← 01` znamená, že na pozici 02 je další výskyt dílu 01.

![Obdélníkový rám se čtyřmi pozicemi a dvěma různými díly](../images/cs/frame-copies.png)

U příkazu **Zrcadlo** nebo **Pole** aktivujte pole zdroje a ve stromu klikněte na řádek konstrukce. Celá konstrukce zabere jeden řádek. Po změně skici zkontrolujte nové profily ve vlastnostech konstrukce a potvrďte **OK**. Zrcadlo i pole je automaticky převezmou. Kliknutím na jednotlivý profil zkopírujete jen ten. Po rozložení konstrukce zůstanou současné profily jako samostatné zdroje. Příkaz **Zpět** obnoví vazbu na konstrukci.

Pokud má být otvor na opačné straně, vyberte kopii a změňte pole **Orientace kopie**. Zkontrolujte oba konce. Kopie si ponechá řezy sdíleného dílu, takže může vzniknout mezera nebo přesah. Chcete-li obnovit vlastní řezy pozice, nastavte v poli **Přiřazený díl** možnost **Samostatný díl**.

Po rozložení rámu se změna běžné kóty provádí ve vybraném výskytu a projeví se ve všech výskytech téhož dílu. Když otevřete **Vlastnosti** prvku s externí vazbou na sestavu, ZC vás přenese do výskytu, ve kterém vazba vznikla.

## Pohon sférického čtyřčlenu

Uložte [Spherical-4R.asmz](../../../examples/mechanisms/spherical-four-bar/Spherical-4R.asmz) a všech osm dílů do jedné složky. Otevřete sestavu, zvolte **Mechanismy** a ve stromu aktivujte **Spherical 4R**. Klikněte na **Vyhodnotit vazby** a **Spustit motor**. Klika se jednou za šest sekund otočí a vahadlo se kývá tam a zpět.

Osy všech čtyř otočných kloubů se musí protínat v jednom bodě. Upevněte základnu a použijte jeden pohon. Při nedosažitelné poloze nebo singularitě zůstane poslední platná poloha zachovaná. Příklad ukazuje kinematiku bez kontroly dotyku těles.

## Uzavření rovinného čtyřčlenu

Upevněte díl rámu. Připojte kliku a vahadlo ke dvěma různým čepům rámu. Ve vlastnostech ojnice nastavte souosost prvního otvoru s čepem kliky. Pro poslední souosou vazbu vyberte druhý otvor a čep vahadla. Osy musí být rovnoběžné a vahadlo se musí smět natočit. Pokud existují dvě polohy, můžete mezi nimi přepínat v náhledu. OK uloží obě umístění společně. Storno obě vrátí do původního stavu. Pokud čepy na sebe nedosáhnou, upravte úhel kliky nebo zkontrolujte rozteče.

## Koule nebo válec na rovině

Vyberte kulovou nebo válcovou plochu jedné komponenty a rovinnou plochu nebo pomocnou rovinu
druhé. Řádek automaticky nabídne vazbu **Tečná**. Pohyblivé komponentě může patřit
koule, válec i rovina. Přepínačem strany zvolte, ze které strany se kulová nebo válcová plocha roviny dotýká;
obě oka slouží k nezávislé kontrole referencí. Potvrďte **OK**.

Kouli zůstává pět stupňů volnosti. Válci zůstávají čtyři: jeho osa je rovnoběžná
s rovinou a vzdálená od ní o poloměr. Tečná vazba nepropojuje otáčení s posuvem
jako valení bez prokluzu. Nemá odsazení ani meze. Dotyk se vztahuje
k nosné rovině; nekontroluje hranici oříznuté plochy ani kolize s další geometrií.

![Válec tečný k rovině: čtyři zbývající stupně volnosti.](../images/dialogs/cs/tangent-cylinder.png)

Válec tečný k rovině: čtyři zbývající stupně volnosti.

![Koule tečná k rovině: pět zbývajících stupňů volnosti.](../images/dialogs/cs/tangent-sphere.png)

Koule tečná k rovině: pět zbývajících stupňů volnosti.

## Co zkontrolovat

Komponentu umisťuje pouze její bezprostředně nadřazená sestava. Před úpravou
vnitřních umístění aktivujte příslušnou podsestavu. Scéna nejvyšší sestavy zůstává
viditelná jako kontext a externí geometrie slouží pouze jako reference pro čtení.

Aktuálně vypočtená geometrie dílu se zobrazuje v jeho výskytech. **Regenerovat**
výslovně řeší vazby a operace vlastněné sestavou; přepínání záložek nikoli.
Nové materiálové prvky se vytvářejí v dílech, nikoli na úrovni sestavy.

Viz [práce se sestavou](../../USER_MANUAL.md#basic-assembly-workflow)
a [reference sestavy](../../ASSEMBLY_REFERENCES.md).

[FEM v sestavě](assembly-fem.md)

## Trasa a proudění v potrubí

Uložte sestavu. V příkazu **Trasa** vyberte skicu a 3D křivku. Pro souvislou trasu použijte úsečky a kruhové oblouky v jedné rovině. Zvolte kruhovou trubku, třeba CHS 42,4 × 2,5. Minimální a maximální délku rovných kusů zadejte nebo převezměte z profilu. Už vložené armatury zahrňte pomocí přípojek. U odboček T zkontrolujte skutečné průchozí otvory.

V **Simulace → CFD → Potrubní síť (1D)** vyberte trasu a kapalinu. U vodorovné odbočky T se třemi rameny po 200 mm zadejte na vstupu celkový tlak 250 Pa a na obou výstupech **Do atmosféry**. Stiskněte **Vypočítat**. Vstupní průtok 4,392 m³/h se rozdělí rovnoměrně. Kladné hodnoty znamenají přítok. Samostatnou trubkou na obrázku nic neteče.

![Průtok a tlak na pěti koncích trasy](../images/cs/pipe-network.png)

Výpočet předpokládá stálou hustotu i u pomalu proudícího vzduchu. Armatura může v relacích předat `FLOW_ZETA` nebo u kapalin `FLOW_KV`. U přímých trubek před **OK** zaškrtněte přenos do FEM. Na každou vnitřní stěnu se přenese průměrný statický tlak. Ve FEM doplňte podpory a spoje. Po změně proudění přenos zopakujte.

## Pole pro šnek

Pro osm čtvrtotáček včetně originálu zarovnejte osu Z s hřídelí. V kruhovém **Poli** vypněte **Celý kruh** a nastavte 90° a **Osový posun na krok** 75 mm. Stoupání bude 300 mm. U lineárního pole ve směru Z zadejte rozteč 75 mm a **Pootočení** 90°.
