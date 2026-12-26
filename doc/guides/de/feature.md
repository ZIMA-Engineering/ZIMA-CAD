# Extrusion, Rotation und Dünn

## Bevor Sie beginnen

Aktivieren Sie einen bearbeitbaren Körper in einem Bauteil. Neue
Material-Features gehören zu Bauteilen; dies gilt auch für ein innerhalb einer
Baugruppe aktiviertes Bauteil.

## Schritte

1. Wählen Sie **Extrudieren** oder **Rotation**. Legen Sie in den Eigenschaften
   die Platzierungsreferenzen, die Basisebene und einen etwaigen Ebenenversatz fest.
2. Öffnen Sie **Skizze** und zeichnen Sie das Profil. Definieren Sie für die Rotation eine grüne Konstruktionsmittellinie als Achse. Die gewählte Achse bleibt erhalten; andernfalls wird die erste geeignete Mittellinie verwendet.
3. Stellen Sie die Skizze fertig. Legen Sie die Extrusionslänge oder den
   Rotationswinkel fest und prüfen Sie die in der Vorschau angezeigte Richtung.
4. Wählen Sie **Hinzufügen** oder **Abziehen**. Für Wände wählen Sie **Dünnwandiges Formelement**,
   geben die Dicke ein und wählen deren Seite oder eine symmetrische Verteilung.
5. Bestätigen Sie mit **OK**, um zu berechnen und zu übernehmen. Verwenden Sie
   **Abbrechen**, um die ausstehende Definition zu verwerfen.

## Was Sie prüfen sollten

Ein geschlossenes Profil kann einen Volumenkörper erzeugen; ein offenes Profil
verwendet ein unterstütztes Dünn- oder Flächenergebnis. **Bis zu…** benötigt ein
gültiges Ziel, das die Operation erreicht. **Durch alles** ist für die
Subtraktion verfügbar. Prüfen Sie die ausgewählte Materialseite.

Öffnen Sie zum Bearbeiten erneut die **Eigenschaften**. Die Ansicht zeigt
vorübergehend die Eingangsgeometrie vor dem Feature. Ein einfacher Klick wählt
aus; ein Doppelklick zeigt die Parametermaße an.

Siehe [Extrusion, Rotation und Dünn](../../USER_MANUAL.md#extrusion-revolution-and-thin).

## Rohlänge und Bauteilmaße

Geben Sie in den Relationen des Bauteils `L = ` ein. Wählen Sie **Bauteilmaße** und **Rohlänge einschließlich Gehrungen**. Für 5 mm Zugabe im Millimetermodell verwenden Sie `L = model.stock_length + 5`. Ändern Sie die vorhandene Zuweisung, falls `L` bereits definiert ist. Bestätigen Sie mit **OK** und regenerieren Sie das Modell.

Bei geraden Profilen zählt die Ausdehnung des fertigen Körpers in Extrusionsrichtung einschließlich der Gehrungen. Bei Kreisbögen zählt die Länge auf der Profilmittellinie zwischen den äußersten Schnittwinkeln. Ein Viertelkreis mit 1 000 mm Radius ohne Gehrungen ergibt 1 570,796 mm. Berücksichtigen Sie Biegezugaben separat.

`model.box_x`, `model.box_y` und `model.box_z` liefern die Außenmaße entlang der Bauteilachsen zur Kontrolle des Bauraums. Für mehrere Körper ist keine gemeinsame Rohlänge verfügbar.

![Rohlänge und Bauteilmaße](../images/de/length.png)
