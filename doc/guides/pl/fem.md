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

Otwórz [Warren-12m.prtz](../../../examples/fem/Warren-12m.prtz). W drzewie pod **FEM** kliknij dwukrotnie **Kratownica 1** i wybierz **Oblicz**.

**Nowa analiza MES prętów** dodaje niezależną analizę. W widoku lub drzewie kliknij element, aby go wybrać, albo kliknij dwukrotnie, aby go edytować. Typ połączenia zmienisz na węźle, a podporę, siłę lub moment na symbolu. Domyślne połączenia prostych prętów są przegubowe. Dwukrotne kliknięcie obrysu profilu zmienia tylko wybrany pręt.

![Most Warrena w widoku 3D z podporami, obciążeniami i siłami osiowymi](../images/pl/wire-fem.png)

Kliknij pręt, aby odczytać siłę osiową i średnie naprężenie osiowe σ = N/A. Znak + oznacza rozciąganie, − ściskanie, a 0 pomijalnie małą siłę osiową. Kliknij węzeł, aby odczytać przemieszczenie i reakcję.

Most ma 13 węzłów i 23 pręty. Pięć sił po 10 kN działa w dół. Sprawdź w węzłach 1 i 13, czy każda reakcja pionowa wynosi 25 kN. Naprężenie osiowe nie uwzględnia zginania.

Porównaj oba kształty za pomocą opcji **Pokaż odkształcenie** i **Kształt początkowy**. W oknie **Animacja odkształcenia** ustaw skalę 1, aby zobaczyć rzeczywiste przemieszczenia. Animacja interpoluje wynik statyczny. Siły odpowiadają pełnemu obciążeniu.

Kliknij linię w widoku 3D, aby wybrać cały szkic. Wybierz bryłę, aby uwzględnić wszystkie jej szkice. Zatwierdź przyciskiem **OK**. Wybierz **Podpora węzłowa** lub **Siła** i kliknij węzeł. Aby ustawić **Przekrój pręta**, kliknij pręt. Aby przyłożyć moment, podczas tworzenia analizy włącz tryb **Rama 3D ze sztywnymi węzłami**.

W oknie **Podpora węzłowa** wybierz dla węzła 1 opcję **Podpora przegubowa stała**. Dla węzła 13 wybierz **Podpora przegubowa przesuwna** i ustaw **Kierunek przesuwu** na X. Przemieszczenie wzdłuż X i obroty są swobodne. Przemieszczenia wzdłuż Y i Z są zablokowane. Inne kombinacje ustawisz za pomocą opcji **Własne ograniczenia**.

![Podpora przesuwna w węźle 13 ze swobodnym przesuwem wzdłuż X](../images/pl/warren-truss.png)

Wprowadź więzy, siły w N, E w MPa oraz pole przekroju A w mm². W kratownicy płaskiej XY zablokuj Z we wszystkich węzłach. W przestrzeni zastosuj rzeczywiste więzy. Pręty połączone przegubowo przenoszą tylko siły osiowe. Kliknij **OK** i zapisz dokument, aby zachować dane i widoczność symboli. Po otwarciu ponownie wykonaj obliczenia.

### Przypisywanie przekroju z biblioteki

W części lub złożeniu wybierz **Przypisz przekrój**. Kliknij kilka prętów w widoku 3D. Ponowne kliknięcie usuwa pręt z wyboru. Poleceniem **Wybierz profil…** otwórz część z tablic inżynierskich. ZIMA-CAD odczytuje pierwszy szkic pierwszej bryły. Użyj jednego zamkniętego obszaru z odcinków, łuków lub okręgów. Dopuszczalne są otwory.

Turkusowe obrysy znajdują się w połowie długości prętów, a ich środki ciężkości leżą na osiach. Wpisz kąt lub użyj ±90°. Dla ramy wpisz stałą skręcania J w mm⁴ z tabeli profili. Pole i główne momenty bezwładności wynikają ze szkicu. E i G pozostają bez zmian. **OK** zapisuje obrysy i kąty w badaniu. Kliknij dwukrotnie obrys, aby go obrócić. **Pokaż przekroje** zmienia widoczność obrysów. Ręczna zmiana pola lub momentów bezwładności odłącza profil.

### Pręty zakrzywione

Wybierz łuk okręgu w szkicu. ZIMA-CAD włączy ramę 3D ze sztywnymi węzłami i podzieli łuk na krótkie proste elementy na potrzeby obliczeń. Każdy odcinek między węzłami połączeń można wybrać jako jeden pręt. Przekrój podąża za styczną. Ustaw jego obrót w środku łuku. Po obliczeniach kliknij łuk, aby odczytać N i N/A w jego środku. Wartości te mogą się zmieniać wzdłuż łuku i nie uwzględniają naprężeń od zginania. Stosuj to przybliżenie dla smukłych prętów o dużym promieniu gięcia w stosunku do wysokości przekroju.

<a id="frame"></a>

## Moment w jednym węźle

Na kopii mostu otwórz **Ustawienia badania…** i włącz **Rama 3D ze sztywnymi węzłami**. Zachowaj wybrane szkice. Wyzerowanie badania usuwa obciążenia, podpory i przekroje. W węźle 1 wybierz **Utwierdzenie**. Wybierz **Moment**, kliknij węzeł 3 i wpisz 100000 w polu Mz. Odpowiada to momentowi 100 N·m wokół globalnej osi Z. Znak ujemny odwraca kierunek.

![Moment w węźle 3 i zablokowane obroty w węźle 1](../images/pl/frame-moments.png)

W oknie **Przekrój pręta** sprawdź E, A, G, Iy, Iz, stałą skręcania J i kąt obrotu przekroju. Wartości początkowe zakładają pełny przekrój kwadratowy i ν = 0,3. Zmiana A nie zmienia pozostałych wartości.

Kliknij **Oblicz**. Kliknięcie węzła pokazuje obroty θ w radianach i momenty reakcji RM w osiach globalnych. Kliknięcie pręta pokazuje momenty końcowe M1 i M2 w jego osiach lokalnych. Zapisz część lub złożenie, aby zachować dane.
