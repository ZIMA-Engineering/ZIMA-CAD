# Blacha

## Przygotowanie

Aktywuj edytowalną bryłę części. Przejdź do narzędzi blachy. Przygotuj obliczony model z odcinkami płaskimi i zagięciami.

## Rozwijanie

1. Otwórz **Właściwości blachy…**. Sprawdź grubość i współczynnik K.
2. Obejrzyj zagięty model. Sprawdź kierunki zagięć i strony materiału.
3. Wybierz **Rozwiń**. Pozostaw wszystkie dostępne obszary albo włącz wybór pojedynczych elementów i wskaż je w drzewie lub w widoku.
4. Kliknij **OK** i sprawdź rozwinięcie. Zapisz część. Polecenie **DXF** na pasku blachy eksportuje rozwinięcie.
5. Jeśli dalsze operacje wymagają zagiętego modelu, wybierz **Zagnij ponownie**.

## Kontrola

Na krawędzi wybierz **Pierwszy koniec**, **Punkt środkowy krawędzi** lub **Drugi
koniec**. Aktywna pozycja jest błękitna. Powiązanie z krawędzią blokuje płaszczyznę
szkicu, kierunek obrotu i zamianę stron blachy obrotowej. Dla języczka przejściowego
wybierz krawędź kołową. Wybrany koniec pozostaje wyrównany po zmianie szerokości.
Przesunięcie jest zapisywane względem środka łuku. Sprawdź je po zmianie łuku
źródłowego.

Aby uzyskać jednakową głębokość cięcia blachy z obu stron, zaznacz **Symetryczny**.
Wyłącz tę opcję, aby oddzielnie ustawić **Strona 1** i **Strona 2**. Dla cięcia
jednostronnego wyłącz operację po drugiej stronie.

Obie operacje pozostają w historii. Wcześniejsze definicje są dostępne do edycji we właściwościach. Zatwierdzone zmiany można cofać i ponawiać.

Porównaj wymiary rozwinięcia z wynikami swojego procesu. Domyślna wartość K wymaga sprawdzenia dla danego materiału. Tworzenie blachy z bryły rozpoznaje obsługiwane styczne powierzchnie płaskie i walcowe. Nie obejmuje dowolnych powierzchni swobodnych.

Zobacz [blachę](../../SHEET_METAL.md), [stany blachy](../../SHEET_STATE_DEVELOPMENT.md) oraz [konwersję i DXF](../../SHEET_EXCHANGE.md).

## Wariant rozwinięty do rysunku

Kliknij prawym przyciskiem operację **Rozwiń** w drzewie i wybierz tworzenie wariantu płaskiego. W tabeli rodziny pojawi się nowy wiersz z włączonym rozwinięciem. Sprawdź nazwę i kliknij **OK**. **Anuluj** odrzuca zmiany. Istniejące wiersze zostają zachowane. Gdy nazwa jest zajęta, program proponuje przyrostek liczbowy.

W ustawieniach globalnych blachy określ przyrostek nazwy. Domyślny `_flat` daje `bracket_flat` dla części `bracket.prtz`. Ustawienie projektu ma pierwszeństwo. Wariant można wybrać jako źródło rysunku w rodzinie części.

Za rozwinięciem mogą występować następne operacje. Zachowują one definicje i stan włączenia. Późniejsze zagięcie może ponownie złożyć model. Przerwane zależności wymagają naprawy.

![Nazwa wariantu w ustawieniach globalnych](../images/pl/sheet-flat-settings.png)

## Opcjonalne tabele gięcia

W ustawieniach globalnych blachy otwórz edytor tabel gięcia. Wybierz lub dodaj grupę technologiczną, grubości i narzędzia sprawdzone w warsztacie. Grupa jest niezależna od materiału fizycznego części. Wiersz zawiera nazwę matrycy, rozwarcie V, promień wewnętrzny Ri, współczynnik K, zakres kątów oraz opcjonalnie producenta, stempel i uwagę. Promień zewnętrzny wynosi Ri plus grubość blachy. Sama matryca nie wyznacza wartości K. Dostarczone grupy wymagają własnych danych kalibracyjnych.

Dla każdej grupy i grubości wybierz narzędzie domyślne. Włączenie tabel i wybór grupy w ustawieniach globalnych ustala wartości dla nowych części. We właściwościach blachy określ domyślne narzędzie części. Dla zagięcia i gięcia wzdłuż linii można wybrać inne zgodne narzędzie albo wprowadzić wartości ręcznie. Przy tworzeniu blachy z bryły dostępne są tylko narzędzia zgodne z promieniem źródłowym. Wybór zmienia K i uwagę technologiczną, zachowując promień.

**OK** zapisuje katalog. **Anuluj** odrzuca zmiany. Część przechowuje przypisane dane narzędzia niezależnie od późniejszych zmian katalogu. Na rysunku włącz symbole, aby pokazać kąt gięcia, Ri, matrycę i rozwarcie V również w wariancie rozwiniętym. Tabela nie oblicza wymaganej siły prasy, sprężynowania ani kolizji maszyny.

![Edytor tabel gięcia z przykładowymi danymi warsztatu](../images/pl/bending-tools.png)
