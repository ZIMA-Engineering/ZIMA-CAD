# Tažení, rotace a tenkostěnný prvek

## Než začnete

Aktivujte upravitelné těleso v dílu. Nové materiálové prvky patří do dílů, včetně
dílu aktivovaného uvnitř sestavy.

## Postup

1. Zvolte **Tažení** nebo **Rotace**. Ve vlastnostech nastavte reference
   umístění, základní rovinu a případné odsazení roviny.
2. Tlačítkem **Skica** otevřete skicu a nakreslete profil. Pro rotaci určete zelenou konstrukční osu. Zvolená osa se zachovává; jinak se použije první vhodná konstrukční osa.
3. Dokončete skicu. Nastavte délku vytažení nebo úhel rotace a zkontrolujte směr
   zobrazený v náhledu.
4. Zvolte **Přičíst** nebo **Odečíst**. Pro stěny vyberte **Tenkostěnný prvek**, zadejte
   tloušťku a zvolte její stranu nebo symetrické rozložení.
5. Potvrzením **OK** prvek vypočítáte a uložíte do historie. Tlačítko **Zrušit**
   zahodí nepotvrzenou definici.

## Co zkontrolovat

Uzavřený profil může vytvořit objemové těleso; otevřený profil používá podporovaný
tenkostěnný nebo plošný výsledek. **Až k…** vyžaduje platný cíl, kterého operace
dosáhne. **Skrz vše** je dostupné pro odečítání. Zkontrolujte zvolenou stranu
materiálu.

Pro úpravu znovu otevřete **Vlastnosti**. Pohled dočasně zobrazí vstupní stav před
prvkem. Jedno kliknutí vybírá; dvojklik zobrazí parametrické kóty.

Viz [vytažení, rotace a tenkostěnný prvek](../../USER_MANUAL.md#extrusion-revolution-and-thin).

## Délka polotovaru a rozměry dílu

V **Relacích** dílu napiš `L = ` a v nabídce **Rozměry dílu** zvol **Délka polotovaru včetně pokosů**. Pro přídavek 5 mm v milimetrovém modelu použij `L = model.stock_length + 5`. Pokud už relace `L` existuje, uprav ji. Potvrď **OK** a spusť regeneraci.

U přímého profilu se změří rozpětí hotového tělesa ve směru vytažení včetně pokosů. U kruhového oblouku se délka počítá po střednici průřezu mezi krajními úhly řezu. Čtvrtkruh o poloměru 1 000 mm bez pokosů má rozvinutou délku 1 570,796 mm. Technologickou korekci ohybu zadej zvlášť.

`model.box_x`, `model.box_y` a `model.box_z` vracejí rozměry kótovacího kvádru podél os dílu. Použij je třeba pro kontrolu zástavby. U vícetělesového dílu není společná délka polotovaru k dispozici.

![Délka polotovaru a rozměry dílu](../images/cs/length.png)
