# FEM v sestavě

V sestavě spusťte **Objemový FEM**. Po potvrzení zdrojů a spojení zadejte uložení a zatížení na správných tělesech. Vytvořte síť T4 nebo T10 a spusťte lineární statický výpočet. Po změně zdroje sestavu výslovně přegenerujte a výpočet zopakujte.

## Rozsah výběru

Pro další výběr zvolte celý výskyt dílu nebo jedno výsledné těleso. Ve stromu či pohledu vyberte správný výskyt.

## Zdroje a materiál

Očkem ověřte každou položku. Celý díl zahrne i skrytá nepotlačená výsledná tělesa. Spotřebované vstupy booleovských operací se znovu nepočítají. Materiál určuje díl.

## Přenos zatížení

Přidejte pevné spojení a vyberte dvě tělesa se společnou plochou. Samotné umístění ani dotyk hranou sílu nepřenese.

## Prostorová příhradovina ze skic

Ve skupině **FEM** zvolte **Prutový FEM**. Ve 3D pohledu vyberte jednotlivé výskyty dílů. Přepněte na těleso nebo skicu a kliknutím na čáru výběr upřesněte. Potvrďte tlačítkem **OK**. Podpěry a zatížení zadávejte přímo na vzniklých uzlech. ZC použije jejich polohu v sestavě. U průsečíků zvolte, zda mají pruty sdílet uzel. Křížení pouze v pohledu pruty nespojí. Potvrďte zadání a uložte sestavu. Viz [příklad mostu](fem.md#warren).

Pro ohyb a kroucení zapněte **3D rám s tuhými uzly**. [Momenty v uzlech](fem.md#frame) zadávejte v globálních osách sestavy.

## Odporový švový svar

Ve skice sestavy nakreslete v rovině styku jednu souvislou dráhu z úseček a kruhových oblouků bez větvení. Zvolte **Svar…**, **Skutečný 3D svar** a **Odporový švový svar**. Vyberte obě dotýkající se plochy plechů a v poli **Dráha švu** vyberte skicu.

Zadejte celou šířku švu. Pro 4 mm ponechte po obou stranách a kolem konců 2 mm místa. Pás musí ležet na obou pleších mimo otvory. Potvrďte tlačítkem **OK**. Do studie **Objemový FEM** zahrňte oba plechy i svar. Zatížení přenáší jen pás švu. Svar nepřidává hmotnost. Po změně skici regenerujte sestavu a vytvořte síť znovu.

![Odporový švový svar](../images/cs/seam.png)
