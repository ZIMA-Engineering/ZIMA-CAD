# Blech

## Bevor Sie beginnen

Aktivieren Sie einen bearbeitbaren Bauteilkörper und wählen Sie **Blech** über die
Schaltflächen der Arbeitsbereiche. Verwenden Sie für den folgenden Abwicklungsablauf ein
berechnetes Blechmodell mit definierten Flachbereichen und Biegungen.

## Schritte

1. Öffnen Sie **Blecheigenschaften…**. Prüfen Sie die vom Bauteil verwendete
   Materialdicke und den K-Faktor; bestätigen Sie die vorgesehenen Einstellungen.
2. Prüfen Sie das gebogene Modell. Bestätigen Sie Biegerichtungen und
   Materialseiten, bevor Sie den abgewickelten Zustand erstellen.
3. Wählen Sie **Abwickeln**. Behalten Sie alle geeigneten Bereiche bei oder
   aktivieren Sie **Einzelne Elemente auswählen** und wählen Sie die benötigten
   Bereiche im Baum oder in der Ansicht aus.
4. Bestätigen Sie mit **OK** und prüfen Sie die abgewickelte Geometrie. Speichern Sie das Bauteil und verwenden Sie dann den Befehl **DXF** der Blechsymbolleiste für den unterstützten Export der Abwicklung.
5. Verwenden Sie **Zurückbiegen**, wenn die nachfolgende Historie wieder den
   gebogenen Zustand benötigt.

## Was Sie prüfen sollten

Wählen Sie an der Kante **Erstes Ende**, **Kantenmittelpunkt** oder **Zweites Ende**.
Die aktive Position leuchtet cyan. Bei einem kantengebundenen Rotationsblech sind
Skizzierebene, Drehrichtung und Seitentausch gesperrt. Wählen Sie für eine
Übergangslasche die Kreiskante. Bei einer Breitenänderung bleibt das gewählte Ende
bündig. Der Versatz wird ab der Bogenmitte gespeichert. Prüfen Sie ihn nach Änderungen
am Ausgangsbogen.

Aktivieren Sie **Symmetrisch** für einen gleich tiefen Blechschnitt auf beiden Seiten.
Andernfalls lassen sich **Seite 1** und **Seite 2** getrennt einstellen. Deaktivieren
Sie den Schnitt auf der zweiten Seite für einen einseitigen Schnitt.

Abwickeln und Zurückbiegen sind Historienoperationen; die vorangehenden
Definitionen bleiben verfügbar. Öffnen Sie für Änderungen erneut die
Eigenschaften oder verwenden Sie Rückgängig/Wiederholen für übernommene Aktionen.

Prüfen Sie die Abwicklungsmaße anhand Ihres Fertigungsverfahrens. Ein
standardmäßiger K-Faktor ist keine materialspezifische Kalibrierung.
**Blech aus Körper** erkennt unterstützte tangential verbundene ebene/zylindrische
Hüllen; eine beliebige Freiformumwandlung liegt außerhalb dieses Erkennungswegs.

Siehe [Blech](../../SHEET_METAL.md), [Blechzustände](../../SHEET_STATE_DEVELOPMENT.md)
und [Umwandlung und DXF](../../SHEET_EXCHANGE.md).

## Abgewickelte Varianten für Zeichnungen

Klicken Sie im Baum mit der rechten Maustaste auf eine **Abwicklung** und wählen
Sie **Abgewickelte Variante erstellen…**. Die normale Familientabelle öffnet
sich mit einer neuen Zeile und aktivierter ausgewählter Abwicklung. Prüfen Sie
den Namen und bestätigen Sie mit **OK**; **Abbrechen** verwirft den Entwurf.
Vorhandene Zeilen bleiben erhalten. Bei Namensgleichheit wird eine Nummer ergänzt.

Unter **Globale Einstellungen → Blech** legen Sie das **Namenssuffix für
abgewickelte Varianten** fest. `_flat` ergibt beispielsweise `Konsole_flat`
aus `Konsole.prtz`. Die Projektkonfiguration hat Vorrang vor der globalen
Einstellung. Die Variante kann über die normale Familienauswahl als
Zeichnungsquelle verwendet werden.

Die Abwicklung muss nicht die letzte Operation sein. Nachfolgende Definitionen
und Unterdrückungszustände bleiben unverändert und werden normal berechnet.
Ein späteres Zurückbiegen kann das Ergebnis wieder falten; ungültige Abhängigkeiten
bleiben Berechnungsfehler, die der Benutzer beheben muss.

![Namenssuffix für abgewickelte Varianten](../images/de/sheet-flat-settings.png)

## Optionale Biegetabellen

Öffnen Sie unter **Globale Einstellungen → Blech** den Biegetabelleneditor.
Wählen oder ergänzen Sie eine technologische Werkstoffgruppe, Blechdicken und
die in Ihrer Werkstatt geprüften Werkzeuge. Diese Gruppen sind unabhängig vom
physikalischen Werkstoff des Bauteils. Jede Zeile enthält Matrizenname,
V-Öffnung, Innenradius Ri, K-Faktor, zulässigen Biegewinkelbereich sowie optional
Hersteller, Stempel und Notiz. Der Außenradius ist Ri + Blechdicke. Eine Matrize
allein bestimmt keinen universellen K-Faktor. Die mitgelieferten Gruppen
enthalten keine erfundenen Werkzeugkalibrierungen.

Pro Gruppe und Dicke kann ein Standardwerkzeug gewählt werden. Aktivieren Sie
die Tabellen und wählen Sie eine Gruppe in den globalen Einstellungen für neue
Bauteile. Die Blecheigenschaften bestimmen den Bauteilstandard; in den
Eigenschaften einer Biegung oder Linienbiegung können Sie ein anderes passendes
Werkzeug wählen. Manuelle Werte behalten die aktuellen Zahlen zur Bearbeitung.
Bei **Blech aus Körper** werden nur Werkzeuge mit passendem Quellradius angeboten.
Die Auswahl ändert K und den Fertigungshinweis und erhält den Quellradius.

**OK** im Editor speichert den Katalog, **Abbrechen** verwirft den Entwurf.
Zugewiesene Werkzeugdaten werden zusätzlich im Bauteil gespeichert. Spätere
Katalogänderungen ändern bestehende Modelle nicht automatisch. In der Zeichnung
zeigt **Einblenden/Ausblenden → Symbole** Biegewinkel, Ri, Matrize und V-Öffnung
auch für eine abgewickelte Variante. Presskraft, Rückfederung und
Maschinenkollisionen werden nicht berechnet.

![Biegetabelleneditor mit beispielhaften Werkstattdaten](../images/de/bending-tools.png)
