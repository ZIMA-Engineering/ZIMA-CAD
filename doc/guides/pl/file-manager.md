# Menedżer plików

Kliknij prawym przyciskiem myszy część `.prtz` na liście i wybierz **Otwórz**. Możesz też dwukrotnie kliknąć jej nazwę. Jeśli część jest już otwarta, program przełączy się na jej kartę i zachowa niezapisane zmiany.

## Katalog roboczy

Ikona domu przenosi do katalogu roboczego. Ikona folderu ze strzałką ustawia aktualnie otwarty folder jako katalog roboczy.

## Wybór folderu

Kliknij P-102, aby wyświetlić jego zawartość. Ostatnia ikona w nagłówku przywraca pełny widok źródła i zaznacza katalog roboczy.

## Katalogi biblioteczne

Kliknij nagłówek pod drzewem, aby zwinąć lub rozwinąć listę katalogów.

## Biblioteki producentów

**Dodaj z katalogu…** pobiera całe drzewo folderów ITEM lub HIWIN z modelami, podglądami i odsyłaczami. **Aktualizuj ten folder…** zastępuje części katalogowe, dla których wydano nową wersję, bez kopii zapasowej lokalnych zmian. Zapisuj warianty pod inną nazwą. Dodane przez Ciebie pliki pozostają lokalne.

## Wspólna zmiana nazw powiązanych plików

Zaznacz co najmniej dwa pliki (.prtz, .asmz, .drwz lub .toolz) w jednym folderze. Wybierz **Zmień nazwy zbiorczo…** na dolnym pasku lub w menu kontekstowym zaznaczonego wiersza. Wybierz folder nadrzędny zawierający powiązane złożenia i rysunki. Zamknięte dokumenty poza nim są pomijane.

W nazwie `ZE0026-0100-0001` zaznacz `01` na pozycjach 8 i 9 i zastąp je przez `02`. Końcówki `0001` i `0002` pozostaną bez zmian. Dla serii podaj pierwszy numer i krok. Sprawdź podgląd wraz z rysunkami o tych samych nazwach, pozostaw włączoną kopię zapasową, kliknij **Sprawdź powiązania** i zatwierdź przyciskiem **OK**.

## Przywracanie folderu z kopii zapasowej

Kliknij folder prawym przyciskiem myszy i wybierz **Historia wersji…**. Wybierz datę kopii, a następnie plik, podfolder lub cały folder. Sprawdź miejsce docelowe i listę zmian. Przycisk **OK** tworzy brakujące elementy i nadpisuje wskazane pliki. Pozostałe pliki zostają na miejscu. Najpierw zamknij odpowiednie dokumenty. Aby zachować bieżący stan, przed przywróceniem wybierz **Utwórz kopię zapasową folderu…**.

## Kopia własnych źródeł przez SFTP

W ustawieniach globalnych otwórz kopie zapasowe. Wybierz **SFTP · Kopia plików**, folder docelowy i źródła o różnych nazwach folderów. Najpierw sprawdź serwer w pliku SSH known_hosts. Kopia używa pliku klucza lub agenta SSH. Jeśli logowanie się nie uda, wpisz hasło serwera tylko na czas tej operacji. Każde źródło ma własny czytelny folder. ZC porównuje rozmiar i czas modyfikacji, pomija dowiązania symboliczne i zachowuje na serwerze pliki usunięte lokalnie. Nadpisane pliki nie mają historii wersji.

## Konwersja rysunków do PDF

W menu folderu wybierz **PS2PDF**. ZIMA-CAD wyświetli pliki PS, EPS i PLT z danymi PostScript. Wymagany jest Ghostscript. Wskaż folder docelowy i pliki źródłowe.

Jeśli plik PDF już istnieje, wiersz jest nieaktywny. Zaznacz **Nadpisz istniejące pliki PDF dla wybranych plików**, sprawdź ostrzeżenia i kliknij **OK**. Dla każdego PDF wybierz jedno źródło. Po zmianie folderu ponownie zezwól na nadpisanie. W razie błędu konwersji poprzedni PDF zostanie zachowany.

![Konwersja rysunków do PDF](../images/pl/ps2pdf.png)

## Testowanie PDM

Na karcie **PDM** używaj tylko danych testowych. Wersja próbna działa lokalnie. Każdy użytkownik komputera może przełączać się między czterema kontami testowymi.

Jako Eva przydziel zadanie Janowi, wybierając folder i zakres numerów. Przełącz się na profil Jana i odpowiedz na karcie zadania. Po oddaniu pracy dodaj uwagę do konkretnej wersji. Filtruj zadania według wykonawcy i stanu.

![Testowanie PDM](../images/pl/pdm.png)
