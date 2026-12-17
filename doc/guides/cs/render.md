# Render

## Než začnete

V dílu vypočítejte zdrojová objemová tělesa, nebo otevřete sestavu s vypočtenými
komponentami. Nastavte jejich barvy a vzhled a připravte výchozí pohled.

## Postup

1. Aktivujte kořen dílu nebo vlastnící sestavu a zvolte **Vytvořit render**.
2. Ponechte **Viditelná tělesa**, nebo pomocí **Vybraná tělesa** určete konkrétní
   zdroje. V sestavě jde o volby **Viditelné komponenty** a **Vybrané komponenty**.
   Nastavte rozměry obrázku a kvalitu vzorkování, potom potvrďte **OK**.
3. Podle potřeby přidejte nebo upravte kamery a světla. Aktivní kameru vyberte
   ve vlastnostech renderu.
4. Zvolte **Vyrenderovat obrázek**. Samostatná záložka renderu zobrazuje průběh
   a výsledek; **Galerie renderů** tuto záložku znovu otevře.
5. Dokončený obrázek exportujte do PNG nebo JPEG. Pokud chcete snímek uchovat
   také uvnitř nativního dílu, použijte **Uložit do dílu**; pro sestavu zvolte
   **Uložit do sestavy**. Uložením dokumentu se galerie zapíše do `.prtz` nebo `.asmz`.

Zadávací pole zdrojů umožňují výběr ve stromu i ve View, náhradu, nezávislé
prohlédnutí přes oko a odebrání. Opakované i vnořené komponenty zachovávají vlastní
polohy, barvy a textury. Render jejich konstrukční polohu nemění.

![Vlastnosti renderu sestavy](../images/dialogs/cs/assembly-render.png)

V dílu i sestavě zůstávají značky kamer a světel při přiblížení stejně velké. Při najetí nebo výběru se jejich obrys zbarví azurově.

## Co zkontrolovat

Render používá snímek již vypočtené geometrie. Úpravy zdroje nepřepisují starší
vyrenderovaný obrázek. Zavření záložky renderu ponechá úlohu běžet; **Zastavit render** ji zruší a zavření vlastnícího dokumentu úlohu zastaví.

Větší počet vzorků může snížit viditelný šum. Uložené obrázky zůstávají historickými
záznamy a zvětšují dokument. Animace a lom světla ve skle zůstávají mimo tento
rozsah. Render sestavy je doplnění vývojové verze; dostupnost uvádí odkazovaný
záznam ověření.

Viz [render](../../RENDER.md).
