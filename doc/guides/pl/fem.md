# Metoda elementów skończonych (MES)

## Przygotowanie

W części przygotuj obliczoną bryłę i przypisz jej właściwości materiałowe. Wybierz analizę odpowiednią do modelu fizycznego.

## Obliczenia

1. Dezaktywuj bryłę i wybierz **Utwórz analizę MES** na poziomie części. We właściwościach wskaż bryłę źródłową i rodzaj analizy. Kliknij **OK**.
2. Dla analizy mechanicznej określ podpory, siły lub ciśnienie. Dla przewodzenia ciepła wprowadź warunki cieplne.
3. Wygeneruj siatkę objętościową i sprawdź jej jakość.
4. W panelu MES uruchom statykę liniową, ustaloną analizę cieplną lub analizę termomechaniczną.
5. Wyświetl przemieszczenia, naprężenia lub temperaturę. Sprawdź wartości skrajne i punkty pomiarowe. Zagęść siatkę i porównaj wyniki.

## Kontrola

Statyka liniowa zakłada małe przemieszczenia i izotropowy materiał liniowo sprężysty. Analiza cieplna dotyczy stanu ustalonego. Rozszerzalność cieplną można uwzględnić przez sprzężenie jednokierunkowe przy małych odkształceniach. Analiza łączona uwzględnia też siły i ciśnienia.

Powiększenie odkształceń zmienia tylko obraz. Animacja ilustruje wynik statyczny. Zakres obliczeń nie obejmuje kontaktu, plastyczności, nieustalonego nagrzewania ani zależności parametrów materiału od temperatury.

Po zmianie danych we właściwościach ponów obliczenia. Plik części przechowuje definicje MES i odniesienia pomiarowe. Samo zakończenie obliczeń nie gwarantuje dokładności wyniku.

Zobacz [możliwości i ograniczenia MES](../../FEM_STATUS.md) i [MES złożenia](assembly-fem.md).

<a id="warren"></a>

## Most kratownicowy z dwóch szkiców

Otwórz [Warren-12m.prtz](../../../examples/fem/Warren-12m.prtz). Kliknij prawym przyciskiem grupę **FEM** w drzewie i wybierz **Kratownica ze szkiców…**. Szkice pasów i krzyżulców są już zaznaczone. Kliknij **Oblicz kratownicę**.

![Obliczony most Warrena z dwiema podporami i pięcioma obciążeniami](../images/pl/warren-truss.png)

Widok XY przedstawia 13 węzłów i 23 pręty. Pięć sił po 10 kN działa w dół. Przewiń tabelę węzłów w prawo do kolumny Ry. Reakcja każdej podpory wynosi 25 000 N. Niebieskie pręty są rozciągane, a pomarańczowe ściskane.

We własnym modelu wybierz szkice i kliknij **Utwórz węzły i pręty**. Wprowadź więzy, siły w N, E w MPa oraz pole przekroju A w mm². W kratownicy płaskiej XY zablokuj Z we wszystkich węzłach. W przestrzeni zastosuj rzeczywiste więzy. Pręty połączone przegubowo przenoszą tylko siły osiowe. Kliknij **OK** i zapisz dokument, aby zachować dane i widoczność symboli. Po otwarciu ponownie wykonaj obliczenia.
