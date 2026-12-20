# FEM

## Bevor Sie beginnen

Bereiten Sie einen berechneten Volumenkörper in einem Bauteil vor und weisen Sie
geeignete Materialeigenschaften zu. Wählen Sie eine Analyse, die zum
unterstützten physikalischen Modell passt.

## Schritte

1. Deaktivieren Sie den aktuellen Körper, um zur Bauteilwurzel zu wechseln, und wählen Sie **Volumen-FEM**. Wählen Sie unter **FEM-Körpereigenschaften** den Quellkörper und die Analyse und bestätigen Sie mit **OK**.
2. Definieren Sie seine Bedingungen: mechanische Lagerungen, Kräfte oder Druck
   für einen mechanischen Fall; unterstützte thermische Bedingungen für
   Wärmeleitung.
3. Erzeugen Sie das Volumennetz ausdrücklich. Prüfen Sie die Netzdiagnose vor
   dem Lösen.
4. Starten Sie die passende Analyse im FEM-Bereich: **Lineare Statik**, **Stationäre thermische Analyse**, **Thermomechanische Analyse**.
5. Wählen Sie je nach Fall Verschiebungs-, Spannungs- oder Temperaturergebnisse.
   Prüfen Sie Extremwerte und platzierte Messpunkte; vergleichen Sie die
   Ergebnisse nach einer Netzverfeinerung.

## Was Sie prüfen sollten

Die mechanische Analyse ist eine isotrope linear-elastische statische Analyse
mit kleinen Verschiebungen. Die thermische Analyse ist stationär. Optionale
Wärmeausdehnung ist eine einseitige Kopplung bei kleinen Dehnungen; der
kombinierte Modus berücksichtigt außerdem Kraft und Druck.

Die Verformungsvergrößerung ändert die Darstellung, nicht die berechnete
Verschiebung. Eine Animation veranschaulicht einen statischen Fall, keine
Dynamik. Kontakt, Plastizität, instationäre Erwärmung und temperaturabhängige
Eigenschaften liegen außerhalb dieses Umfangs.

Bearbeiten Sie Definitionen über die Eigenschaften und berechnen Sie nach
Eingabeänderungen neu. Das native Speichern erhält die unterstützten
FEM-Definitionen und Messreferenzen. Ein erfolgreicher Vernetzungs- oder
Solverlauf allein belegt keine ingenieurtechnische Genauigkeit.

Siehe [FEM-Funktionen und Grenzen](../../FEM_STATUS.md).

[FEM in der Baugruppe](assembly-fem.md)

<a id="warren"></a>

## Fachwerkbrücke aus zwei Skizzen

Öffnen Sie [Warren-12m.prtz](../../../examples/fem/Warren-12m.prtz). Klicken Sie im Baum mit der rechten Maustaste auf die Gruppe **FEM** und wählen Sie **Stab-FEM**. Die Skizzen der Gurte und Diagonalen sind bereits ausgewählt. Klicken Sie auf **Berechnen**.

![Warren-Brücke mit Lagern, Lasten und Stabkräften in der 3D-Ansicht](../images/de/wire-fem.png)

Mit **In Tabellen bearbeiten…** sehen Sie alle Knoten und Stäbe zusammen. Berechnen Sie das Modell in diesem Fenster erneut, um die Tabellenergebnisse zu sehen.

![Berechnete Warren-Brücke mit zwei Auflagern und fünf Lasten](../images/de/warren-truss.png)

Die XY-Ansicht zeigt 13 Knoten und 23 Stäbe. Fünf Lasten von je 10 kN wirken nach unten. Scrollen Sie in der Knotentabelle nach rechts zur Spalte Ry. Die Auflagerkräfte betragen jeweils 25 000 N. Blau steht für Zug, Orange für Druck.

Klicken Sie in der 3D-Ansicht auf eine Linie, um die ganze Skizze auszuwählen. Wählen Sie Körper, um alle Skizzen eines Körpers zu erfassen. Bestätigen Sie mit **OK**. Wählen Sie **Knotenlager** oder **Kraft** und klicken Sie auf einen Knoten. Für **Stabquerschnitt** klicken Sie auf einen Stab. Aktivieren Sie für Momente beim Erstellen **3D-Rahmen mit starren Knoten**.

Geben Sie die Lagerbedingungen, Kräfte in N, E in MPa und die Fläche A in mm² ein. Sperren Sie bei einem ebenen XY-Fachwerk Z an allen Knoten. Verwenden Sie im Raum die tatsächlichen Lagerbedingungen. Gelenkstäbe übertragen nur Normalkräfte. Bestätigen Sie mit **OK** und speichern Sie das Dokument mit den Eingaben und der Sichtbarkeit der Symbole. Berechnen Sie es nach dem Öffnen erneut.

<a id="frame"></a>

## Moment an einem Knoten aufbringen

**In Tabellen bearbeiten…** — Aktivieren Sie in einer Kopie der Brücke **3D-Rahmen mit starren Knoten**. Alle Knoten werden biegesteif verbunden. Sperren Sie unter **Knotenmomente** am Knoten 1 die Drehungen θx, θy und θz. Geben Sie am Knoten 3 bei Mz `100000` für 100 N·m um die globale Z-Achse ein. Ein negatives Vorzeichen kehrt die Richtung um. Mx, My und Mz werden in N·mm angegeben.

![Moment am Knoten 3 und gesperrte Drehungen am Knoten 1](../images/de/frame-moments.png)

Prüfen Sie E und A unter **Stäbe und Kräfte**. Geben Sie unter **Querschnitte und Endmomente** G, Iy, Iz, die Torsionskonstante J und die Querschnittsdrehung ein. Die Anfangswerte gelten für einen massiven Quadratquerschnitt und ν = 0,3. Eine spätere Änderung von A passt diese Werte nicht an.

Klicken Sie auf **Rahmen berechnen**. Rechts in der Tabelle stehen die Drehungen θ in Radiant und die Reaktionsmomente RM in globalen Achsen. M1 und M2 beziehen sich auf die lokalen Stabachsen. Bestätigen Sie mit **OK** und speichern Sie das Teil oder die Baugruppe. Berechnen Sie es nach dem Öffnen erneut.
