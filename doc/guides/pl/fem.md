# Metoda elementów skończonych (MES)

## Przygotowanie

W części przygotuj obliczoną bryłę i przypisz jej właściwości materiałowe. Wybierz analizę odpowiednią do modelu fizycznego.

## Obliczenia

1. Dezaktywuj bryłę i wybierz **MES bryłowy** na poziomie części. We właściwościach wskaż bryłę źródłową i rodzaj analizy. Kliknij **OK**.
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

Otwórz [Warren-12m.prtz](../../../examples/fem/Warren-12m.prtz). Kliknij prawym przyciskiem grupę **FEM** w drzewie i wybierz **MES prętowy**. Szkice pasów i krzyżulców są już zaznaczone. Kliknij **Oblicz**.

![Most Warrena w widoku 3D z podporami, obciążeniami i siłami osiowymi](../images/pl/wire-fem.png)

Polecenie **Edytuj w tabelach…** pokazuje wszystkie węzły i pręty. Uruchom obliczenia także w tym oknie, aby uzyskać wyniki w tabelach.

![Obliczony most Warrena z dwiema podporami i pięcioma obciążeniami](../images/pl/warren-truss.png)

Widok XY przedstawia 13 węzłów i 23 pręty. Pięć sił po 10 kN działa w dół. Przewiń tabelę węzłów w prawo do kolumny Ry. Reakcja każdej podpory wynosi 25 000 N. Niebieskie pręty są rozciągane, a pomarańczowe ściskane.

Kliknij linię w widoku 3D, aby wybrać cały szkic. Wybierz bryłę, aby uwzględnić wszystkie jej szkice. Zatwierdź przyciskiem **OK**. Wybierz **Podpora węzłowa** lub **Siła** i kliknij węzeł. Aby ustawić **Przekrój pręta**, kliknij pręt. Aby przyłożyć moment, podczas tworzenia analizy włącz tryb **Rama 3D ze sztywnymi węzłami**.

Wprowadź więzy, siły w N, E w MPa oraz pole przekroju A w mm². W kratownicy płaskiej XY zablokuj Z we wszystkich węzłach. W przestrzeni zastosuj rzeczywiste więzy. Pręty połączone przegubowo przenoszą tylko siły osiowe. Kliknij **OK** i zapisz dokument, aby zachować dane i widoczność symboli. Po otwarciu ponownie wykonaj obliczenia.

<a id="frame"></a>

## Moment w jednym węźle

**Edytuj w tabelach…** — W kopii mostu włącz tryb **Rama 3D ze sztywnymi węzłami**. Wszystkie węzły staną się sztywne. Na karcie **Momenty w węzłach** zablokuj obroty θx, θy i θz w węźle 1. W węźle 3 wpisz `100000` w polu Mz, aby przyłożyć moment 100 N·m wokół globalnej osi Z. Znak minus odwraca kierunek. Mx, My i Mz podaje się w N·mm.

![Moment w węźle 3 i zablokowane obroty w węźle 1](../images/pl/frame-moments.png)

Sprawdź E i A na karcie **Pręty i siły**. Na karcie **Przekroje i momenty końcowe** wpisz G, Iy, Iz, stałą skręcania J i kąt obrotu przekroju. Wartości początkowe dotyczą pełnego kwadratu i ν = 0,3. Późniejsza zmiana A nie zmienia tych wartości.

Kliknij **Oblicz ramę**. Po prawej stronie tabeli znajdziesz obroty θ w radianach i momenty reakcji RM w osiach globalnych. M1 i M2 odnoszą się do lokalnych osi pręta. Zatwierdź przyciskiem **OK** i zapisz część lub złożenie. Po otwarciu ponownie wykonaj obliczenia.
