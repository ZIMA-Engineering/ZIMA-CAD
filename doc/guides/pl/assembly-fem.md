# Analiza MES złożenia

W złożeniu uruchom polecenie tworzenia analizy MES. Zatwierdź źródła i połączenia, po czym przypisz podpory i obciążenia do odpowiednich brył. Utwórz siatkę elementów T4 lub T10 i uruchom liniową analizę statyczną. Po zmianie części źródłowej przebuduj złożenie i powtórz obliczenia.

## Zakres wyboru

Wybierz całe wystąpienie części albo pojedynczą bryłę wynikową. Wskaż odpowiednie wystąpienie w drzewie lub w widoku.

## Źródła i materiał

Ikoną oka sprawdź każdy wiersz. Cała część obejmuje również bryły ukryte, o ile nie zostały wyłączone. Po operacji logicznej uwzględniany jest tylko jej wynik. Materiał pochodzi z części.

## Przenoszenie obciążeń

Dodaj połączenie związane i wskaż dwie bryły o wspólnej powierzchni. Samo ich ustawienie lub zetknięcie krawędzi nie wystarczy do przeniesienia obciążenia.

## Kratownica przestrzenna ze szkiców

W grupie **FEM** wybierz **MES prętowy**. Wybierz wystąpienia części w widoku 3D. Przełącz na wybór bryły lub szkicu i kliknij linię, aby uściślić wybór. Zatwierdź przyciskiem **OK**. Przypisz podpory i obciążenia bezpośrednio do utworzonych węzłów. ZC wykorzystuje ich położenie w złożeniu. Wybierz, czy przecinające się pręty mają wspólny węzeł. Przecięcie tylko na rzucie nie łączy prętów. Zatwierdź i zapisz złożenie. Zobacz [przykład mostu](fem.md#warren).

Aby uwzględnić zginanie i skręcanie, włącz **Rama 3D ze sztywnymi węzłami**. Podaj [momenty w węzłach](fem.md#frame) w globalnych osiach złożenia.

## Zgrzeina liniowa

W szkicu złożenia na płaszczyźnie styku narysuj ciągłą ścieżkę bez rozgałęzień z odcinków i łuków okręgu. Wybierz **Spoina…**, **Spoina przestrzenna** oraz **Zgrzeina liniowa**. Wskaż obie stykające się ściany blach i wybierz szkic w polu **Ścieżka zgrzeiny**.

Wprowadź pełną szerokość. Dla 4 mm zostaw 2 mm z każdej strony i wokół końców. Pas musi leżeć na obu blachach poza otworami. Zatwierdź przyciskiem **OK**. Uwzględnij obie blachy i zgrzeinę w **MES bryłowy**. Tylko pas przenosi obciążenie, bez dodatkowej masy. Po zmianie szkicu zregeneruj złożenie i utwórz siatkę ponownie.

![Zgrzeina liniowa](../images/pl/seam.png)
