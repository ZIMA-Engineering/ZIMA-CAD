# Przeciągnięcie profilu

## Przygotowanie

Aktywuj edytowalną bryłę części. W zależności od toru wybierz osobne polecenie **Przeciągnięcie 2D**, **Przeciągnięcie 3D** lub **Przeciągnięcie po linii śrubowej**.

## Przeciągnięcie 2D

1. Ustal położenie operacji i wybierz płaszczyznę toru **XY / XZ / YZ**.
2. Otwórz szkic toru. Narysuj ciągłą otwartą ścieżkę lub obsługiwany zamknięty łańcuch. Początek otwartej ścieżki może leżeć poza początkiem układu. Kierunek ścieżki wyznacza pierwszy przekrój. Zakończ szkic.
3. Otwórz **Szkic** pierwszego przekroju i narysuj profil. Płaszczyzna przekroju jest prostopadła do stycznej toru.
4. W razie potrzeby dodaj kolejne przekroje. Pusty przekrój dziedziczy poprzedni profil. Na końcu zamkniętego toru obowiązuje pierwszy profil. Podanie innego profilu tworzy przejście między przekrojami.
5. Wybierz bryłę, element cienkościenny lub powierzchnię. Sprawdź sposób dodawania lub odejmowania materiału. Kliknij **OK**. **Anuluj** odrzuca zmiany.

## Kontrola

Dla cienkiej ścianki wybierz grubość i stronę. Powierzchnia ma otwarte końce i można ją tylko dodać. W przeciągnięciu 3D dopasuj granice profili za pomocą kolejności punktów. Linia śrubowa wymaga okręgu bazowego z punktem początkowym, prowadnicy promieniowej, skoku i przekroju.

Własna dokładność zmienia tolerancję przybliżenia bryły w milimetrach i wpływa na geometrię modelu.

Zobacz [przeciągnięcie 2D](../../SWEEP_2D.md), [przeciągnięcie 3D](../../3D_CURVE_AND_SWEEP.md) oraz [linię śrubową](../../HELICAL_SWEEP.md).

## Wąż lub kabel

W oknie **Właściwości elastyczności** wybierz **Wąż lub kabel**. Wskaż ścianę albo pozycję w drzewie dla przeciągnięcia bryłowego 2D lub 3D po otwartej ścieżce w osobnej bryle. Podaj minimalny promień gięcia. Zero wyłącza kontrolę. Wartość 0,5 rozkłada ugięcie symetrycznie.

Kliknij **Spróbuj** i przeciągnij fioletowy uchwyt. Koniec porusza się wzdłuż cięciwy ostatniego odcinka. Każdy odcinek zachowuje długość. Uchwyty pośrednie pozostają w miejscu i umożliwiają obrót, o ile styczna krzywej 3D nie narzuca kierunku. W przypadku ruchu liniowego można połączyć wejście z przegubem przesuwnym. Napięty wąż ogranicza skok. Przy niedopuszczalnym zgięciu pozostaje ostatnie poprawne położenie.

![Wąż lub kabel](../images/pl/hose.png)

W oknie **Właściwości mechaniczne** wybierz **Dodawanie elastycznego wejścia**. Dla węża wybierz **Ruchome końcówki** i przypisz do każdego końca komponent mechanizmu. Wybierz sam wąż, aby unieruchomić koniec względem jego bryły. Położenie początkowe określa przesunięcie i orientację. Umieść końce na złączkach i pozostaw zapas długości na zginanie. Po przygotowaniu ruchu przeciągnij ruchomą końcówkę lub obróć ją pierścieniami w granicach swobody przegubów. Oś X biegnie wzdłuż stycznej.

![Ruchome końcówki](../images/pl/hose-ends.png)
