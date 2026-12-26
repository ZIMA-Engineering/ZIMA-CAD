# Wyciągnięcie, obrót i elementy cienkościenne

## Przygotowanie

Aktywuj edytowalną bryłę części. Dotyczy to również części edytowanej w kontekście złożenia.

## Tworzenie elementu

1. Wybierz wyciągnięcie lub obrót. We właściwościach wskaż odniesienia, płaszczyznę bazową i ewentualne odsunięcie.
2. Otwórz szkic i narysuj profil. W przypadku obrotu zdefiniuj oś za pomocą zielonej linii osiowej. Program zapamięta wybraną oś. Bez wskazania użyje pierwszej odpowiedniej linii osiowej.
3. Zakończ szkic. Podaj długość wyciągnięcia lub kąt obrotu i sprawdź kierunek na podglądzie.
4. Wybierz dodawanie albo odejmowanie materiału. Dla elementu cienkościennego podaj grubość ścianki i wybierz stronę lub rozkład symetryczny.
5. Kliknij **OK**, aby obliczyć i zapisać operację. **Anuluj** odrzuca zmiany.

## Kontrola

Sprawdź zamknięcie profilu, wybraną oś oraz stronę dodawania materiału. Przy wycięciu upewnij się, że profil przecina bryłę.

Zobacz [opis operacji](../../USER_MANUAL.md#extrusion-revolution-and-thin).

## Długość półfabrykatu i wymiary części

W relacjach części wpisz `L = ` i wybierz **Wymiary części** oraz **Długość półfabrykatu z uwzględnieniem skosów**. Aby dodać 5 mm zapasu w modelu milimetrowym, użyj `L = model.stock_length + 5`. Jeśli `L` już istnieje, zmień właściwy wiersz. Kliknij **OK** i przelicz model.

Dla prostego profilu długość obejmuje skrajne punkty gotowej bryły w kierunku wyciągnięcia wraz ze skosami. Dla łuku kołowego pomiar biegnie wzdłuż linii środkowej profilu między skrajnymi kątami cięcia. Ćwiartka okręgu o promieniu 1 000 mm bez skosów daje po rozwinięciu 1 570,796 mm. Poprawkę na gięcie dodaj osobno.

`model.box_x`, `model.box_y` i `model.box_z` podają wymiary gabarytowe wzdłuż osi części. Wspólna długość półfabrykatu dla wielu brył jest niedostępna.

![Długość półfabrykatu i wymiary części](../images/pl/length.png)
