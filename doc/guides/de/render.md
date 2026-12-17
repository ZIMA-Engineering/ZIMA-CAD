# Rendern

## Bevor Sie beginnen

Berechnen Sie die Quellvolumenkörper in einem Bauteil oder öffnen Sie eine Baugruppe
mit berechneten Komponenten. Legen Sie Farben und Erscheinungsbild fest und richten
Sie eine Ausgangsansicht ein.

## Schritte

1. Aktivieren Sie die Bauteilwurzel oder die zugehörige Baugruppe und wählen Sie **Rendering erstellen**.
2. Behalten Sie **Sichtbare Körper** bei oder verwenden Sie **Ausgewählte Körper**,
   um Quellen ausdrücklich auszuwählen. In einer Baugruppe heißen diese Optionen
   **Sichtbare Komponenten** und **Ausgewählte Komponenten**. Legen Sie Bildabmessungen und
   Abtastqualität fest und bestätigen Sie mit **OK**.
3. Fügen Sie bei Bedarf Kameras und Lichter hinzu oder bearbeiten Sie sie.
   Wählen Sie die aktive Kamera in den Rendereigenschaften aus.
4. Wählen Sie **Bild rendern**. Die separate Render-Registerkarte zeigt den
   Fortschritt und das Ergebnis; **Render-Galerie** öffnet diese Registerkarte
   erneut.
5. Exportieren Sie das fertige Bild als PNG oder JPEG. Verwenden Sie **Im Bauteil speichern**, wenn Sie die Momentaufnahme zusätzlich im nativen Bauteil
   behalten möchten, oder **In Baugruppe speichern** für eine Baugruppe.
   Speichern Sie das Dokument, um die Galerie in `.prtz` oder `.asmz` abzulegen.

Quellfelder ermöglichen Auswahl und Austausch im Baum oder in der Ansicht,
unabhängige Prüfung über das Auge und Entfernen aus der Szene. Wiederholte und
verschachtelte Komponenten behalten ihre eigenen Positionen, Farben und Texturen.
Das Rendern verändert ihre Konstruktionspositionen nicht.

![Rendereigenschaften einer Baugruppe](../images/dialogs/de/assembly-render.png)

In Bauteilen und Baugruppen behalten Kamera- und Lichtquellensymbole beim Zoomen ihre Bildschirmgröße. Beim Überfahren mit der Maus oder Auswählen wird der Umriss türkis hervorgehoben.

## Was Sie prüfen sollten

Das Rendern verwendet eine Momentaufnahme bereits berechneter Geometrie.
Änderungen an der Quelle überschreiben kein älteres gerendertes Bild. Beim
Schließen der Render-Registerkarte läuft der Auftrag weiter; **Rendering anhalten**
bricht ihn ab, und das Schließen des zugehörigen Dokuments beendet den Auftrag.

Mehr Abtastwerte können sichtbares Rauschen verringern. Gespeicherte Bilder
bleiben historische Aufzeichnungen und vergrößern das Dokument. Animation und
Glasbrechung liegen weiterhin außerhalb dieses Umfangs. Baugruppenszenen sind
eine Erweiterung der Entwicklungsversion; den Verfügbarkeitsstatus finden Sie
im verlinkten Prüfbericht.

Siehe [Rendern](../../RENDER.md).
