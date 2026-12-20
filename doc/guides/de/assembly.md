# Baugruppe

## Bevor Sie beginnen

Bereiten Sie native Bauteile oder Unterbaugruppen vor und erstellen Sie dann eine
Baugruppe (`.asmz`). Jedes eingefügte Vorkommen besitzt eine eigene Identität
und Platzierung.

Oben rechts wechseln Sie zwischen **Baugruppe**, **Mechanismen**, **FEM** und **Rendern**. Der Wechsel legt keine Objekte an. Für die erste Studie oder Szene wählen Sie **FEM erstellen** oder **Rendering erstellen**.

## Schritte

1. Fügen Sie mit **Komponente einfügen** ein Bauteil oder eine verschachtelte Baugruppe
   hinzu. Prüfen Sie das Vorkommen im Baum.
2. Öffnen Sie die **Eigenschaften** des Vorkommens. Aktivieren Sie ein
   Komponentenreferenzfeld zur Auswahl, wählen Sie seine Geometrie und danach
   die entsprechende Referenz der unmittelbar zugehörigen Baugruppe aus.
3. Wählen Sie die angebotene Verknüpfung und den Wert. Fügen Sie unabhängige
   Referenzen hinzu, bis die vorgesehenen translatorischen und rotatorischen
   Freiheitsgrade verbleiben.
4. Prüfen Sie die Platzierung und bestätigen Sie mit **OK**. **Abbrechen** nimmt
   die ausstehenden Änderungen einschließlich abhängiger Platzierungen zurück.
5. Klicken Sie mit der rechten Maustaste auf eine Komponente und wählen Sie **Aktivieren**. Ein grüner Haken bei **Aktiv** kennzeichnet den Bearbeitungskontext. **Öffnen** zeigt die Quelle auf einer eigenen Registerkarte. Mit **Aktiv** oder **Zurück zur Baugruppe** kehren Sie zurück.

Bei der Referenzauswahl haben sichtbare Kanten und Punkte direkt am Mauszeiger Vorrang vor der Fläche. Achsen lassen sich auch durch Material hindurch wählen. Die rechte Maustaste wechselt den Vorschlag, die linke bestätigt ihn.

## Antrieb eines sphärischen Viergelenks

Speichern Sie [Spherical-4R.asmz](../../../examples/mechanisms/spherical-four-bar/Spherical-4R.asmz) und die acht Teile in einem Ordner. Öffnen Sie die Baugruppe, wählen Sie **Mechanismen** und aktivieren Sie **Spherical 4R** im Baum. Wählen Sie **Bindungen auswerten** und **Motor starten**. Die Kurbel dreht sich in sechs Sekunden einmal, während die Schwinge hin und her schwenkt.

Alle vier Drehachsen müssen sich in einem Punkt schneiden. Fixieren Sie das Gestell und verwenden Sie einen Antrieb. Bei einer Singularität oder einer unerreichbaren Stellung bleibt die letzte gültige Stellung erhalten. Das Beispiel zeigt die Kinematik ohne Kontaktprüfung der Körper.

## Ebenes Viergelenk schließen

Fixieren Sie das Gestell als Bauteil. Verbinden Sie Kurbel und Schwinge mit je einem eigenen Drehpunkt am Gestell. Richten Sie in den Eigenschaften der Koppel die erste Bohrung koaxial zum Kurbelzapfen aus. Wählen Sie für die letzte koaxiale Bindung die zweite Bohrung und den Zapfen der Schwinge. Die Achsen müssen parallel sein und die Schwinge muss drehbar bleiben. Bei zwei möglichen Lagen können Sie in der Vorschau umschalten. OK speichert beide Platzierungen gemeinsam. Abbrechen stellt beide wieder her. Prüfen Sie bei unerreichbaren Lagen den Kurbelwinkel und die Achsabstände.

## Kugel oder Zylinder an einer Ebene

Wählen Sie eine Kugel- oder Zylinderfläche einer Komponente und eine ebene Fläche oder
Bezugsebene der anderen. Die Zeile bietet automatisch **Tangential** an. Sowohl
die gekrümmte Fläche als auch die Ebene kann zur beweglichen Komponente gehören. Wählen Sie
mit dem Seitenschalter die Berührungsseite; die beiden Augensymbole prüfen die
Referenzen unabhängig voneinander. Bestätigen Sie mit **OK**.

Eine Kugel behält fünf Freiheitsgrade. Ein Zylinder behält vier: Seine Achse liegt
parallel zur Ebene im Abstand seines Radius. Die Tangentialverknüpfung koppelt
Drehung und Verschiebung nicht wie beim Rollen ohne Schlupf. Sie hat keinen Versatz
und keine Grenzen. Der Kontakt bezieht sich auf die Trägerebene; die Begrenzung
der getrimmten Fläche und Kollisionen mit anderer Geometrie werden nicht geprüft.

![Zylinder tangential zu einer Ebene: vier verbleibende Freiheitsgrade.](../images/dialogs/de/tangent-cylinder.png)

Zylinder tangential zu einer Ebene: vier verbleibende Freiheitsgrade.

![Kugel tangential zu einer Ebene: fünf verbleibende Freiheitsgrade.](../images/dialogs/de/tangent-sphere.png)

Kugel tangential zu einer Ebene: fünf verbleibende Freiheitsgrade.

## Was Sie prüfen sollten

Nur die unmittelbar zugehörige Baugruppe positioniert eine Komponente.
Aktivieren Sie eine Unterbaugruppe, bevor Sie deren interne Platzierungen
bearbeiten. Die übergeordnete Gesamtszene bleibt als Kontext sichtbar, und
externe Geometrie dient als schreibgeschütztes Referenzmaterial.

Die aktuell berechnete Bauteilgeometrie erscheint in ihren Vorkommen.
**Regenerieren** löst Verknüpfungen und baugruppeneigene Operationen
ausdrücklich neu; das Wechseln zwischen Registerkarten tut dies nicht.
Neue Material-Features werden in Bauteilen erstellt, nicht auf Baugruppenebene.

Siehe [Baugruppenablauf](../../USER_MANUAL.md#basic-assembly-workflow) und
[Baugruppenreferenzen](../../ASSEMBLY_REFERENCES.md).

[FEM in der Baugruppe](assembly-fem.md)
