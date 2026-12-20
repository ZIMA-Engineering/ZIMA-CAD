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
