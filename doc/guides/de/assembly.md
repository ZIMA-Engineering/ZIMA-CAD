# Baugruppe

## Bevor Sie beginnen

Bereiten Sie native Bauteile oder Unterbaugruppen vor und erstellen Sie dann eine
Baugruppe (`.asmz`). Jedes eingefügte Vorkommen besitzt eine eigene Identität
und Platzierung.

Aktivieren Sie den Dateinamen für Dokumentwerkzeuge oder **Baugruppe** zum Modellieren. Doppelklicken Sie auf einen Zweig oder wählen Sie **Aktivieren** im Kontextmenü. Unter **Simulationen** finden Sie **Mechanismen**, FEM, CFD und **Analyse**.

Geben Sie für einen Rohrbogen in den Beziehungen unter **Komponenteneingaben** den Winkel TURN im Bauteil und BEND in der Unterbaugruppe frei. Verbinden Sie BEND mit TURN und in der Baugruppe ANGLE mit BEND. Ändern Sie ANGLE von 90° auf 45° und wählen Sie **Regenerieren**. Prüfen und speichern Sie jede gemeinsam genutzte Quelle einzeln. Familienvarianten sind ausgeschlossen.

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

## Rahmenprofile zuschneiden und mehrfach verwenden

1. Speichern Sie die Baugruppe, wählen Sie **Rahmenkonstruktion** und markieren Sie die Skizze. Wählen Sie ein Profil und klicken Sie auf **Allen zuweisen**. Für einen einzelnen Stab können Sie unter **Drehung** den Winkel in Grad eingeben.
2. Wählen Sie für einen T-Stoß zwischen Pfosten und Bogen den Knoten aus. Wählen Sie in der Zeile des Pfostens **Am Profil beschneiden** und stellen Sie den Wert für **Schweißspalt** ein. Bei einem gebogenen Rohr folgt der Ausschnitt der Außenfläche des Rohrs. Trifft der gerade Stab an einer Ecke schräg auf das Bogenende, können Sie **Gehrung** wählen. Die Breiten beider Profile bestimmen die Schnittebene.

Zeichnen Sie für einen V-Stoß den durchgehenden Stab als eine einzige Strecke. Lassen Sie beide Streben von derselben Seite am gleichen Punkt im Inneren der Strecke enden. ZC schneidet beide Streben am durchgehenden Profil zu und bestimmt die Gehrung zwischen ihnen anhand ihrer Breiten.

Klicken Sie in der Übersicht auf **Treffer suchen**. Prüfen Sie die vorgeschlagenen Paare und klicken Sie auf **Treffer übernehmen**. Die Kennzeichnung `02 ← 01` steht für ein weiteres Vorkommen von Teil 01 an Position 02.

![Rechteckrahmen mit vier Positionen und zwei unterschiedlichen Teilen](../images/de/frame-copies.png)

Aktivieren Sie beim **Spiegeln** oder im **Muster** das Quellfeld und klicken Sie im Baum auf die Zeile der Rahmenkonstruktion. Der gesamte Rahmen belegt eine Zeile. Prüfen Sie nach einer Skizzenänderung die neuen Profile in den Rahmeneigenschaften und bestätigen Sie mit **OK**. Spiegelung und Muster übernehmen sie automatisch. Für eine Einzelkopie wählen Sie nur das Profil. Beim Auflösen bleiben die aktuellen Profile als einzelne Quellen erhalten. **Rückgängig** stellt die Verknüpfung zum Rahmen wieder her.

Soll eine Bohrung auf der anderen Seite liegen, wählen Sie die Kopie aus und ändern Sie die Einstellung **Ausrichtung der Kopie**. Prüfen Sie beide Enden. Die Kopie übernimmt die Schnitte des gemeinsam genutzten Teils. Dabei kann ein Spalt oder eine Überlappung entstehen. Um die für diese Position vorgesehenen Schnitte wiederherzustellen, wählen Sie unter **Zugewiesenes Teil** die Option **Eigenständig**.

Nach dem Auflösen des Rahmens bearbeiten Sie normale Maße am ausgewählten Vorkommen. Die Änderungen gelten für alle Vorkommen desselben Teils. Öffnen Sie die **Eigenschaften** eines Elements mit einem externen Baugruppenbezug, wechselt ZC zu dem Vorkommen, in dem dieser Bezug erstellt wurde.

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

## Route und Rohrströmung

Speichern Sie die Baugruppe. Wählen Sie unter **Route** eine Skizze und eine 3D-Kurve. Verwenden Sie für einen zusammenhängenden Verlauf Geraden und Kreisbögen in einer Ebene. Wählen Sie ein Rundrohr wie CHS 42,4 × 2,5. Geben Sie die Mindest- und Höchstlänge gerader Stücke ein oder übernehmen Sie diese vom Profil. Binden Sie vorhandene Armaturen über ihre Anschlüsse ein. Prüfen Sie die tatsächlichen Öffnungen der T-Abzweige.

Wählen Sie unter **Simulationen → CFD → Rohrnetz (1D)** die Route und eine Flüssigkeit. Stellen Sie für einen horizontalen T-Abzweig mit drei je 200 mm langen Schenkeln am Einlass 250 Pa Gesamtdruck und an beiden Auslässen **Offen zur Atmosphäre** ein. Mit **Berechnen** sehen Sie, wie sich der Zufluss von 4,392 m³/h gleichmäßig aufteilt. Positive Werte bedeuten Zufluss. Im getrennten Rohr im Bild ruht die Flüssigkeit.

![Durchfluss und Druck an fünf Rohrenden](../images/de/pipe-network.png)

Die Dichte bleibt konstant, auch bei langsam strömender Luft. Armaturen können `FLOW_ZETA` oder bei Flüssigkeiten `FLOW_KV` liefern. Aktivieren Sie bei geraden Rohren vor **OK** die FEM-Übertragung des mittleren statischen Drucks auf jede Innenwand. Ergänzen Sie Lager und Verbindungen in FEM. Wiederholen Sie die Übertragung nach Strömungsänderungen.

## Schraubenförmiges Muster

Richten Sie für acht Viertelwindungen einschließlich Original Z an der Welle aus. Deaktivieren Sie im kreisförmigen **Muster** die Option **Vollkreis**. Stellen Sie für 300 mm Steigung 90° und **Axialversatz je Schritt** 75 mm ein. Im linearen Muster entlang Z verwenden Sie 75 mm Abstand und **Drehung je Schritt** 90°.
