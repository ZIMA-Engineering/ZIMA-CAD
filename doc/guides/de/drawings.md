# Zeichnungen

## Bevor Sie beginnen

Bereiten Sie ein Quellbauteil oder eine Quellbaugruppe vor. Eine Zeichnung
(`.drwz`) speichert ihre Quellenverknüpfung, Blätter, Ansichten und Anmerkungen.

## Startdateien und Ansichtsvorgaben

Wählen Sie unter **Globale Einstellungen > Zeichnung** eine Startzeichnung (`.drwz`) mit eigenen Blättern, Rahmen und Schriftfeld. Mit **Durchsuchen**, **Neu erstellen** und **Zum Bearbeiten öffnen** wählen oder bearbeiten Sie die Vorlage. Erstellen/Öffnen speichert auch die Einstellungen. Eine Startzeichnung enthält keine Modellquellen oder Ansichten.

Wählen Sie Front, Back, Left, Right, Top, Bottom oder Isometrie sowie Darstellungsart und Tangentenkanten (dick, dünn oder verborgen). Diese Vorgaben erscheinen bereits in der Platzierungsvorschau. Ist **Eigenschaften nach dem Platzieren einer Ansicht öffnen** deaktiviert, erstellt der Platzierungsklick die Ansicht direkt. Escape bricht ab. Projektionsansichten übernehmen die Einstellungen ihrer übergeordneten Ansicht.

![Startdateien und Ansichtsvorgaben](../images/dialogs/de/drawing-settings.png)

## Schritte

1. Wählen Sie **Datei > Neu**, im Dialog **Zeichnung**, und geben Sie einen Namen ein. Bestätigen Sie mit **OK** und wählen Sie das Quellmodell, oder verwenden Sie **Zeichnung** im Baumkopf der geöffneten Quelle.
2. Prüfen Sie Blattformat, Rahmen und Schriftfeld. **Format** ändert das aktive
   Blatt; das **+** am unteren Rand fügt ein weiteres Blatt hinzu.
3. Wählen Sie **Ansicht einfügen** und platzieren Sie die Ansicht. Falls sich die Eigenschaften öffnen, prüfen Sie Ausrichtung, Maßstab und Darstellung und bestätigen Sie mit **OK**.
4. Fügen Sie benötigte Maße und Texte hinzu. **Bemaßungen ein-/ausblenden…** macht
   unterstützte Quellmaße, Achsen und Hilfsgeometrie in einer ausgewählten
   Ansicht sichtbar.
5. Speichern Sie die Zeichnung und verwenden Sie dann den passenden Export für
   PDF, DXF des aktuellen Blatts oder ein Bild des Blatts/eines Bereichs.

## Was Sie prüfen sollten

Prüfen Sie vor dem Export Maßstab, Anmerkungsreferenzen und die Lesbarkeit der
Texte. Die X-Koordinate des Blatts nimmt vom Ursprung unten rechts nach links
zu; dies ist beabsichtigt. Eine Formatänderung erhält diese
Verankerungskonvention.

Die Ansichtseigenschaften bearbeiten auch vorhandene Ansichten. Abbrechen
verwirft ausstehende Änderungen. Verwenden Sie **Regenerieren**, um anhand
der aktuellen Quelldaten zu aktualisieren. Eine fehlende Referenz wird als
ungelöst gekennzeichnet, statt unbemerkt an eine andere Kante gebunden zu werden.

Siehe [Zeichnungsablauf](../../USER_MANUAL.md#basic-drawing-workflow) und
[Zeichnungen](../../DRAWINGS.md).

## Blattformat

Wählen Sie A3 in der Formatliste. Bei der Werksvorlage wechselt A4 im Hochformat (210 × 297 mm) zu A3 im Querformat (420 × 297 mm). Der Rahmen wird angepasst, der Schriftkopf bleibt rechts verankert. Fehlt bei einem eigenen Rahmen eine eindeutige Variante, wählen Sie zuerst einen geeigneten Rahmen.
