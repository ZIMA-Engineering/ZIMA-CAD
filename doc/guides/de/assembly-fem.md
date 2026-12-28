# FEM in der Baugruppe

Erstellen Sie eine FEM-Analyse in der Baugruppe. Bestätigen Sie Quellen und Verbindungen. Weisen Sie den richtigen Körpern Lagerungen und Lasten zu. Erzeugen Sie ein T4- oder T10-Netz und starten Sie die linear-statische Berechnung. Regenerieren Sie die Baugruppe nach Quellenänderungen ausdrücklich und rechnen Sie erneut.

## Auswahlumfang

Wählen Sie für die nächste Auswahl ein ganzes Teil oder einen einzelnen Ergebniskörper. Wählen Sie das richtige Vorkommen im Baum oder in der Ansicht.

## Quellen und Material

Prüfen Sie jede Zeile mit dem Auge. Ein ganzes Teil enthält auch ausgeblendete, nicht unterdrückte Ergebniskörper. Verbrauchte Eingaben boolescher Operationen zählen nur über das Ergebnis. Das Material stammt vom Teil.

## Lastübertragung

Fügen Sie eine feste Verbindung hinzu und wählen Sie zwei Körper mit gemeinsamer Fläche. Platzierung oder Kantenkontakt allein übertragen keine Last.

## Raumfachwerk aus Skizzen

Wählen Sie in der Gruppe **FEM** den Befehl **Stab-FEM**. Wählen Sie die Bauteilvorkommen in der 3D-Ansicht aus. Wechseln Sie zur Auswahl von Körpern oder Skizzen und klicken Sie auf eine Linie. Bestätigen Sie mit **OK**. Ordnen Sie Lager und Lasten direkt den erzeugten Knoten zu. ZC übernimmt ihre Lage in der Baugruppe. Legen Sie fest, ob kreuzende Stäbe einen Knoten teilen. Kreuzungen nur in der Projektion bleiben getrennt. Bestätigen und speichern Sie die Baugruppe. Siehe [Brückenbeispiel](fem.md#warren).

Für Biegung und Torsion aktivieren Sie **3D-Rahmen mit starren Knoten**. Geben Sie [Knotenmomente](fem.md#frame) in den globalen Achsen der Baugruppe ein.

## Widerstandsrollennahtschweißung

Zeichnen Sie in einer Baugruppenskizze auf der Kontaktebene einen zusammenhängenden, unverzweigten Pfad aus Strecken und Kreisbögen. Wählen Sie **Schweißnaht…**, **3D-Schweißnaht** und **Widerstandsrollennahtschweißung**. Wählen Sie die beiden anliegenden Blechflächen und unter **Nahtverlauf** die Skizze.

Geben Sie die volle Breite ein. Für 4 mm benötigen Sie auf jeder Seite und um die Enden 2 mm Platz. Der Streifen muss auf beiden Blechen liegen und Löcher aussparen. Bestätigen Sie mit **OK**. Nehmen Sie beide Bleche und die Naht in die Studie **Volumen-FEM** auf. Nur der Streifen überträgt Last ohne zusätzliche Masse. Regenerieren Sie nach einer Skizzenänderung die Baugruppe und erzeugen Sie das Netz erneut.

![Widerstandsrollennahtschweißung](../images/de/seam.png)

## Enden einer durchgehenden Schweißnaht

Wählen Sie beide Fügeflächen. In einem Baugruppenmuster können Sie eine bestimmte Teilkopie wählen. Lassen Sie bei geradem Verlauf **Gesamte Länge** aktiv und wählen Sie **Nahtbegrenzungen**. Klicken Sie in das Feld für Anfang oder Ende und wählen Sie eine Fläche, eine gerade Kante oder einen Eckpunkt. Ein leeres Feld behält das ursprüngliche Ende bei.

Eine Ebene schneidet die Naht in ihrem Winkel. Deaktivieren Sie den Beschnitt am jeweiligen Ende für einen Schnitt senkrecht zur Naht. Ein Eckpunkt wird auf die Nahtachse projiziert. Bei einer geraden Kante gilt der achsnächste Punkt. Bei parallelen Kanten wählen Sie einen Eckpunkt.

Mit **Abschnitt hinzufügen** nehmen Sie die Gegenseite der Rippe auf. Behalten Sie bei einer K-Naht die gerade Stirnfläche bei und wählen Sie die gegenüberliegende Fase. Regenerieren Sie die Baugruppe nach dem Verschieben. Nur die Fügeflächen übertragen Lasten.

![Enden einer durchgehenden Schweißnaht](../images/de/weld-limits.png)
