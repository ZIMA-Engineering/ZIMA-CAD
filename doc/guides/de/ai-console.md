# KI-Konsole

Klicken Sie in der Hauptleiste auf **KI** oder geben Sie in der Konsole (Strg+Umschalt+C) `ai` ein. Die Eingabetaste sendet, Umschalt+Eingabe fügt einen Zeilenumbruch ein. Prüfen Sie Text und Verweise vor dem Senden. Der Anbieter erhält Text und Auswahldaten. Ton bleibt lokal. Schreibzugriffe sind auf das Arbeitsverzeichnis samt Unterordnern beschränkt. Kataloge bleiben geschützt.

## Verbindung und Rechte

Wählen Sie in den KI-Einstellungen Codex und den Berechtigungsmodus. Verbinden Sie sich und prüfen Sie den Anbieter. Standardmäßig bestätigen Sie jede Änderung.

## Diktat

Richten Sie whisper-cli und ein Modell lokal ein. Starten und beenden Sie das Diktat und korrigieren Sie den Text. Die Aufnahme endet nach 90 Sekunden.

## Geometrieverweise

Aktivieren Sie im Teil oder in der Baugruppe die 3D-Zeigefunktion. Wechseln Sie mit Rechtsklick zwischen Kandidaten und wählen Sie mit Linksklick einen aus. Bis zu 16 Verweise sind möglich.

## Externer MCP-Client

Richten Sie den externen Assistenten so ein, dass er `zima-cad-cli` lokal mit `--mcp` startet. Er arbeitet in einem eigenen Arbeitsbereich. Geben Sie zum Prüfen eines Teils `--mcp-document` und den Dateipfad an. Erlauben Sie Schreibzugriffe nur für vertrauenswürdige Projekte mit `--mcp-write` und `--working-directory` gefolgt vom Projektpfad. Änderungen erfolgen dann ohne Einzelbestätigung. Kataloge bleiben geschützt.
