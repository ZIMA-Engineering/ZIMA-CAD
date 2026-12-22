# Skica

## Než začnete

Aktivujte upravitelné těleso. Ve vlastnostech nadřazeného prvku nejprve zvolte
umístění a pracovní rovinu, potom otevřete skicu tlačítkem **Skica**.

## Postup

1. Zvolte nástroj geometrie, například **Obdélník**, **Kružnice** nebo **Lomená čára**. Definiční body potvrzujte levým tlačítkem myši.
2. Pro přesná napojení využívejte existující body a nabízené vazby. Pomocnou
   geometrii označte jako konstrukční, aby se nestala součástí profilu.
3. Přidejte kóty. Po umístění nové řídicí kóty zadejte hodnotu a stiskněte Enter.
   Referenční a zamčené kóty zůstávají pouze pro čtení.
4. Vyberte bod a tažením ověřte zbývající volnost. Znovu změňte hodnotu kóty
   a zkontrolujte, zda se profil chová podle očekávání.
5. Tlačítkem **OK** se vraťte do vlastností prvku a dalším **OK** prvek potvrďte. **Zrušit** zahodí změny aktuální editace skici.

## Co zkontrolovat

Koncový bod splajny s tečnou vazbou ke kružnici nebo oblouku táhněte po této křivce.
Směr tečny určuje vazba. Pohyb může omezit další řídicí kóta.

Profil musí odpovídat navazujícímu příkazu: objemové těleso obvykle vyžaduje
uzavřenou oblast, zatímco podporované tenkostěnné operace mohou použít otevřený
řetězec. Externí reference zůstávají pouze pro čtení. Konfliktní vazby nebo kóty
se odmítnou; plně zavazbená geometrie se nemůže volně pohybovat.

Viz [režim skici](../../USER_MANUAL.md#sketch-mode) a
[kóty a výběr](../../USER_MANUAL.md#dimensions-and-selection).
