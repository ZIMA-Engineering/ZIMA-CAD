# Dateimanager

Klicken Sie in der Dateiliste mit der rechten Maustaste auf ein Teil (`.prtz`) und wählen Sie **Öffnen**. Ein Doppelklick auf den Namen hat dieselbe Wirkung. Ist das Teil bereits geöffnet, wird seine Registerkarte aktiviert und ungespeicherte Änderungen bleiben erhalten.

## Arbeitsverzeichnis

Das Haus führt zurück zum Start. Der Ordner mit Pfeil legt das angezeigte Verzeichnis als Arbeitsverzeichnis fest.

## Ordner auswählen

Klicken Sie auf P-102, um den Inhalt anzuzeigen. Das letzte Symbol in der Kopfzeile zeigt die gesamte Quelle und wählt das Arbeitsverzeichnis aus.

## Kataloge

Klicken Sie auf die Überschrift, um die Liste unter dem Baum ein- oder auszuklappen.

## Herstellerbibliotheken

Mit **Aus Katalog hinzufügen…** laden Sie die gesamte Ordnerstruktur von ITEM oder HIWIN mit Modellen, Vorschaubildern und Links. **Diesen Ordner aktualisieren…** ersetzt überarbeitete Katalogteile einschließlich lokaler Änderungen ohne Sicherung. Speichern Sie Varianten unter anderem Namen. Eigene Dateien bleiben lokal erhalten.

## Verknüpfte Dateien gemeinsam umbenennen

Markieren Sie mindestens zwei Dateien (.prtz, .asmz, .drwz oder .toolz) im selben Ordner. Wählen Sie **Stapelumbenennung…** in der unteren Leiste oder im Kontextmenü einer markierten Zeile. Wählen Sie einen übergeordneten Ordner mit den zugehörigen Baugruppen und Zeichnungen. Geschlossene Dokumente außerhalb dieses Ordners werden nicht durchsucht.

Markieren Sie in `ZE0026-0100-0001` die Zeichen `01` an Position 8 und 9 und ersetzen Sie sie durch `02`. Die Endungen `0001` und `0002` bleiben erhalten. Für eine Zahlenfolge geben Sie Startwert und Schrittweite ein. Prüfen Sie die Vorschau einschließlich gleichnamiger Zeichnungen, lassen Sie die Sicherung aktiviert, klicken Sie auf **Verknüpfungen prüfen** und bestätigen Sie mit **OK**.

## Ordnersicherung wiederherstellen

Klicken Sie mit der rechten Maustaste auf den Ordner und wählen Sie **Versionsverlauf…**. Wählen Sie das Sicherungsdatum und eine Datei, einen Unterordner oder den gesamten Ordner. Prüfen Sie Ziel und Änderungsliste. **OK** erstellt fehlende Einträge und überschreibt die aufgeführten Dateien. Andere Dateien bleiben erhalten. Schließen Sie betroffene Dokumente vorher. Mit **Ordner sichern…** können Sie vor der Wiederherstellung den aktuellen Stand sichern.

## Persönliche Quellen über SFTP sichern

Öffnen Sie in den globalen Einstellungen die Sicherungen. Wählen Sie **SFTP · Dateikopie**, einen Zielordner und Quellen mit verschiedenen Ordnernamen. Prüfen Sie zuerst den Server in der SSH-Datei known_hosts. Die Sicherung verwendet die Schlüsseldatei oder den SSH-Agenten. Bei fehlgeschlagener Anmeldung geben Sie das Serverkennwort nur für diesen Lauf ein. Jede Quelle erhält einen lesbaren Ordner. ZC vergleicht Größe und Änderungszeit, überspringt symbolische Links und behält lokal gelöschte Dateien auf dem Server. Ersetzte Dateien haben keinen Versionsverlauf.

## Zeichnungen in PDF umwandeln

Wählen Sie **PS2PDF** im Kontextmenü des Ordners. ZIMA-CAD listet PS-, EPS- und PLT-Dateien mit PostScript-Inhalt auf. Ghostscript ist erforderlich. Wählen Sie Zielordner und Quelldateien.

Bei vorhandener PDF ist die Zeile gesperrt. Aktivieren Sie **Vorhandene PDFs für ausgewählte Dateien überschreiben**, prüfen Sie die Warnsymbole und klicken Sie auf **OK**. Wählen Sie nur eine Quelle pro PDF. Nach einem Ordnerwechsel müssen Sie die Freigabe erneut erteilen. Bei einem Konvertierungsfehler bleibt die bisherige PDF erhalten.

![Zeichnungen in PDF umwandeln](../images/de/ps2pdf.png)

## PDM ausprobieren

Verwenden Sie im Reiter **PDM** nur Beispieldaten. Die Vorschau läuft lokal. Jeder an diesem Rechner kann zwischen vier simulierten Identitäten wechseln.

Weisen Sie als Eva Jan eine Aufgabe mit Ordner und Nummernbereich zu. Wechseln Sie zu Jan und antworten Sie auf der Aufgabenkarte. Kommentieren Sie nach der Abgabe die betreffende Version. Filtern Sie die Übersicht nach Bearbeiter und Status.

![PDM ausprobieren](../images/de/pdm.png)
