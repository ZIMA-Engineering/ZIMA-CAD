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

Öffnen Sie [Warren-12m.prtz](../../../examples/fem/Warren-12m.prtz). Doppelklicken Sie im Baum unter **FEM** auf **Fachwerk 1** und wählen Sie **Berechnen**.

**Neue Stab-FEM** fügt eine unabhängige Studie hinzu. Ein Klick in der Ansicht oder im Baum wählt ein Element aus, ein Doppelklick öffnet seine Einstellungen. Ändern Sie den Gelenktyp am Knoten und Lager, Kraft oder Moment am jeweiligen Symbol. Gerade Stäbe sind anfangs gelenkig verbunden. Ein Doppelklick auf die Profilkontur ändert nur den ausgewählten Stab.

![Warren-Brücke mit Lagern, Lasten und Stabkräften in der 3D-Ansicht](../images/de/wire-fem.png)

Klicken Sie auf einen Stab, um Normalkraft und mittlere Normalspannung σ = N/A abzulesen. + bedeutet Zug, − Druck und 0 eine vernachlässigbare Normalkraft. Ein Klick auf einen Knoten zeigt Verschiebung und Reaktion.

Die Brücke hat 13 Knoten und 23 Stäbe. Fünf Lasten von je 10 kN wirken nach unten. Prüfen Sie an den Knoten 1 und 13 die vertikale Auflagerkraft von jeweils 25 kN. Die angegebene Spannung enthält keinen Biegeanteil.

Vergleichen Sie beide Formen mit **Verformung anzeigen** und **Originalform**. Im **Verformungsplayer** entspricht der Faktor 1 den tatsächlichen Verschiebungen. Die Animation interpoliert das statische Ergebnis. Die Kräfte entsprechen durchgehend der vollen Last.

Klicken Sie in der 3D-Ansicht auf eine Linie, um die ganze Skizze auszuwählen. Wählen Sie Körper, um alle Skizzen eines Körpers zu erfassen. Bestätigen Sie mit **OK**. Wählen Sie **Knotenlager** oder **Kraft** und klicken Sie auf einen Knoten. Für **Stabquerschnitt** klicken Sie auf einen Stab. Aktivieren Sie für Momente beim Erstellen **3D-Rahmen mit starren Knoten**.

Wählen Sie unter **Knotenlager** für Knoten 1 das **Festlager**. Wählen Sie an Knoten 13 das **Loslager** und X als **Verschieberichtung**. Die Verschiebung in X und alle Drehungen bleiben frei. Y und Z sind gesperrt. Weitere Kombinationen sind unter **Eigene Lagerbedingungen** möglich.

![Loslager an Knoten 13 mit freier Verschiebung in X](../images/de/warren-truss.png)

Geben Sie die Lagerbedingungen, Kräfte in N, E in MPa und die Fläche A in mm² ein. Sperren Sie bei einem ebenen XY-Fachwerk Z an allen Knoten. Verwenden Sie im Raum die tatsächlichen Lagerbedingungen. Gelenkstäbe übertragen nur Normalkräfte. Bestätigen Sie mit **OK** und speichern Sie das Dokument mit den Eingaben und der Sichtbarkeit der Symbole. Berechnen Sie es nach dem Öffnen erneut.

### Querschnitt aus der Bibliothek zuweisen

Im Teil oder in der Baugruppe **Querschnitt zuweisen** wählen. Mehrere Stäbe in der 3D-Ansicht anklicken. Ein erneuter Klick hebt die Auswahl auf. Über **Profil auswählen…** ein Teil aus den technischen Tabellen öffnen. ZIMA-CAD liest die erste Skizze des ersten Körpers. Eine geschlossene Fläche aus Linien, Bögen oder Kreisen verwenden. Löcher sind zulässig.

Die türkisfarbenen Umrisse liegen in Stabmitte mit dem Schwerpunkt auf der Stabachse. Winkel eingeben oder ±90° verwenden. Bei Rahmen die Torsionskonstante J in mm⁴ aus der Profiltabelle eintragen. Fläche und Hauptträgheitsmomente ergeben sich aus der Skizze. E und G bleiben unverändert. **OK** speichert Umrisse und Winkel in der Studie. Zum Drehen auf den Umriss doppelklicken. **Querschnitte anzeigen** schaltet die Umrisse ein oder aus. Eine manuelle Änderung der Fläche oder der Trägheitsmomente löst die Profilzuordnung.

### Gekrümmte Stäbe

Wählen Sie einen Kreisbogen in der Skizze. ZIMA-CAD aktiviert den 3D-Rahmen mit starren Knoten und unterteilt den Bogen für die Berechnung in kurze gerade Elemente. Zwischen zwei Anschlussknoten wählen Sie jeweils einen Stab aus. Der Querschnitt folgt der Tangente. Stellen Sie die Drehung in der Bogenmitte ein. Nach der Berechnung zeigt ein Klick auf den Bogen N und N/A in der Bogenmitte an. Diese Werte können entlang des Bogens variieren und enthalten keine Biegespannung. Verwenden Sie diese Näherung für schlanke Stäbe mit einem im Verhältnis zur Querschnittshöhe großen Biegeradius.

<a id="frame"></a>

## Moment an einem Knoten aufbringen

Öffnen Sie in einer Kopie der Brücke **Studieneinstellungen…** und aktivieren Sie **3D-Rahmen mit starren Knoten**. Behalten Sie die Skizzen bei. Durch Zurücksetzen gehen Lager, Lasten und Querschnitte verloren. Wählen Sie für Knoten 1 die **Einspannung**. Wählen Sie **Moment**, klicken Sie auf Knoten 3 und geben Sie für Mz 100000 ein. Das entspricht 100 N·m um die globale Z-Achse. Ein negatives Vorzeichen kehrt die Richtung um.

![Moment am Knoten 3 und gesperrte Drehungen am Knoten 1](../images/de/frame-moments.png)

Prüfen Sie unter **Stabquerschnitt** E, A, G, Iy, Iz, die Torsionskonstante J und den Querschnittswinkel. Die Anfangswerte gelten für einen massiven Quadratquerschnitt und ν = 0,3. Eine Änderung von A lässt die übrigen Werte unverändert.

Wählen Sie **Berechnen**. Ein Klick auf einen Knoten zeigt Drehungen θ in Radiant und Reaktionsmomente RM in globalen Achsen. Ein Klick auf einen Stab zeigt die Endmomente M1 und M2 in seinen lokalen Achsen. Speichern Sie das Teil oder die Baugruppe mit den Eingaben.
