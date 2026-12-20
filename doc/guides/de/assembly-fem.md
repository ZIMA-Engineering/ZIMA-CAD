# FEM in der Baugruppe

Erstellen Sie eine FEM-Analyse in der Baugruppe. Bestätigen Sie Quellen und Verbindungen. Weisen Sie den richtigen Körpern Lagerungen und Lasten zu. Erzeugen Sie ein T4- oder T10-Netz und starten Sie die linear-statische Berechnung. Regenerieren Sie die Baugruppe nach Quellenänderungen ausdrücklich und rechnen Sie erneut.

## Auswahlumfang

Wählen Sie für die nächste Auswahl ein ganzes Teil oder einen einzelnen Ergebniskörper. Wählen Sie das richtige Vorkommen im Baum oder in der Ansicht.

## Quellen und Material

Prüfen Sie jede Zeile mit dem Auge. Ein ganzes Teil enthält auch ausgeblendete, nicht unterdrückte Ergebniskörper. Verbrauchte Eingaben boolescher Operationen zählen nur über das Ergebnis. Das Material stammt vom Teil.

## Lastübertragung

Fügen Sie eine feste Verbindung hinzu und wählen Sie zwei Körper mit gemeinsamer Fläche. Platzierung oder Kantenkontakt allein übertragen keine Last.

## Raumfachwerk aus Skizzen

Wählen Sie in der Gruppe **FEM** den Befehl **Fachwerk oder Rahmen aus Skizzen…**. Klappen Sie die Bauteilvorkommen auf und wählen Sie die Skizzen. ZC übernimmt ihre Lage in der Baugruppe. Legen Sie fest, ob kreuzende Stäbe einen Knoten teilen. Kreuzungen nur in der Projektion bleiben getrennt. Bestätigen und speichern Sie die Baugruppe. Siehe [Brückenbeispiel](fem.md#warren).

Für Biegung und Torsion aktivieren Sie **3D-Rahmen mit starren Knoten**. Geben Sie [Knotenmomente](fem.md#frame) in den globalen Achsen der Baugruppe ein.
