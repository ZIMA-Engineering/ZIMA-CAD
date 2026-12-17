# Renderowanie

## Przygotowanie

Oblicz bryły części lub otwórz złożenie z obliczonymi składnikami. Dobierz kolory i wygląd, a następnie ustaw widok.

## Tworzenie obrazu

1. Aktywuj część na poziomie głównym lub odpowiednie złożenie i wybierz **Utwórz scenę renderowania**.
2. Uwzględnij wszystkie widoczne bryły lub wskaż poszczególne bryły. W złożeniu wybierasz składniki. Ustaw rozmiar obrazu i liczbę próbek. Kliknij **OK**.
3. Dodaj lub zmień kamery i źródła światła. We właściwościach sceny wybierz aktywną kamerę.
4. Wybierz **Renderuj obraz**. Na osobnej karcie śledź postęp i obejrzyj wynik. Galeria pozwala ponownie otworzyć kartę.
5. Wyeksportuj gotowy obraz jako PNG lub JPEG. Aby dołączyć go do części lub złożenia, użyj polecenia zapisu w modelu. Następnie zapisz dokument, aby zachować galerię w pliku `.prtz` lub `.asmz`.

Źródła można wskazywać w drzewie i w widoku, zastępować, oglądać za pomocą ikony oka i usuwać z listy. Powtarzające się i zagnieżdżone składniki zachowują własne położenia, kolory oraz tekstury.

![Właściwości sceny złożenia](../images/dialogs/pl/assembly-render.png)

W częściach i złożeniach symbole kamer i świateł zachowują stały rozmiar na ekranie podczas powiększania. Po wskazaniu lub wybraniu symbolu jego obrys zmienia kolor na błękitny.

## Kontrola

Renderowanie korzysta z obliczonej geometrii w chwili uruchomienia. Późniejsze zmiany źródła nie zmieniają zapisanych obrazów. Zamknięcie karty pozostawia obliczenia w toku. Aby je przerwać, zatrzymaj renderowanie lub zamknij dokument źródłowy.

Więcej próbek może zmniejszyć szum. Obrazy w galerii zwiększają rozmiar dokumentu. Animacja i załamanie światła w szkle pozostają poza zakresem tej funkcji.

Zobacz [renderowanie](../../RENDER.md).
