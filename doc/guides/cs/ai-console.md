# Konzole AI

Klikněte na **AI** na hlavní liště nebo zadejte `ai` v konzoli (Ctrl+Shift+C). Enter zprávu odešle, Shift+Enter vloží nový řádek. Před odesláním zkontrolujte text a odkazy. Poskytovatel dostane text a údaje o výběru, zvuk zůstává místní. Zápis je omezen na pracovní adresář a jeho podsložky. Katalogy jsou chráněné.

## Připojení a práva

V nastavení AI vyberte Codex a režim oprávnění. Připojte se a zkontrolujte poskytovatele. Ve výchozím režimu potvrzujete každou změnu.

## Diktování

Po nastavení místního whisper-cli a modelu spusťte a zastavte diktování. Přepis můžete upravit. Nahrávání se po 90 sekundách zastaví.

## Odkazy na geometrii

V dílu nebo sestavě zvolte **Ukázat ve 3D**. Pravým tlačítkem projděte kandidáty a levým vyberte jeden. Opakováním připojíte až 16 odkazů.

## Externí klient MCP

Pro připojení externího asistenta nastavte v klientu místní program `zima-cad-cli` s argumentem `--mcp`. Pracuje v samostatné relaci. Pro čtení konkrétního dílu přidejte `--mcp-document` a cestu k souboru. Zápis povolujte jen v důvěryhodném projektu pomocí `--mcp-write` a `--working-directory` s cestou k pracovní složce. Změny pak probíhají bez jednotlivých potvrzení. Katalogy zůstávají chráněné.
