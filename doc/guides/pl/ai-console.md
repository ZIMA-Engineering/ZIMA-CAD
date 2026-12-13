# Konsola AI

Kliknij **AI** na głównym pasku narzędzi lub otwórz konsolę skrótem Ctrl+Shift+C i wpisz `ai`. Klawisz Enter wysyła wiadomość, a Shift+Enter zaczyna nowy wiersz. Przed wysłaniem sprawdź tekst i wskazane elementy. Dostawca otrzymuje tekst oraz dane zaznaczenia. Dźwięk pozostaje na komputerze.

## Połączenie i uprawnienia

W ustawieniach AI wybierz Codex i tryb dostępu. Połącz się i sprawdź nazwę dostawcy. Domyślnie każda zmiana wymaga potwierdzenia. Zapis jest ograniczony do katalogu roboczego i jego podkatalogów. Katalogi biblioteczne są chronione.

## Dyktowanie

Wskaż lokalny program whisper-cli i model rozpoznawania mowy. Uruchom dyktowanie, wypowiedz polecenie i zatrzymaj nagrywanie. Po 90 sekundach nagrywanie zakończy się automatycznie. Przed wysłaniem możesz poprawić tekst.

## Wskazywanie geometrii

W części lub złożeniu włącz wskazywanie w 3D. Prawym przyciskiem myszy przełączaj dostępne elementy, lewym zatwierdź wybór. Do wiadomości możesz dodać do 16 odniesień.

## Zewnętrzny klient MCP

Skonfiguruj asystenta tak, aby uruchamiał lokalny program `zima-cad-cli` z opcją `--mcp`. Program działa w oddzielnym obszarze roboczym. Aby przejrzeć część, dodaj `--mcp-document` i ścieżkę do pliku. Zapis włączaj tylko dla zaufanych projektów. Podaj `--mcp-write` oraz `--working-directory` ze ścieżką projektu. W tym trybie zmiany nie wymagają osobnego potwierdzenia. Ochrona katalogów bibliotecznych nadal obowiązuje.
