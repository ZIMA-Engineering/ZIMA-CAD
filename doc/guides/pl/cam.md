# CAM

## Przygotowanie

W części przygotuj obliczone bryły półfabrykatu, gotowego detalu i ewentualnych uchwytów. Dezaktywuj bieżącą bryłę. Do frezowania kieszeni lub konturu przygotuj wcześniej szkic profilu.

## Obróbka

1. Wybierz **Utwórz CAM**. Wskaż półfabrykat, detal docelowy i uchwyty. Ustal roboczy układ współrzędnych.
2. Sprawdź zakres ruchu maszyny, przesunięcie punktu zerowego, geometrię narzędzi i parametry skrawania. W razie potrzeby określ szkice styków i górnej krawędzi szczęk oraz ich zwroty.
3. Dodaj planowanie, kieszeń, kontur lub operację ręczną. Dla kieszeni i konturu wskaż w drzewie lub w widoku wcześniejszy szkic profilu. Wybierz narzędzie, poziomy, głębokość przejścia, naddatki, bezpieczną wysokość i kierunek obróbki. Dla kieszeni podaj odstęp między przejściami, a dla konturu wybierz stronę wewnętrzną lub zewnętrzną. Sprawdź kolejność operacji. **OK** w edytorze zatwierdza operację w projekcie ustawienia. Drugie **OK** zapisuje ustawienie.
4. Uruchom obliczenia CAM. Sprawdź ogólny program NC, ruch narzędzia i pozostały materiał.
5. Przejrzyj raporty kolizji i mocowania. Eksportowany tekst NC wymaga dostosowania do sterownika maszyny.

## Kontrola

Po obliczeniu wybierz **Uruchom**, aby śledzić podświetlony blok NC i narzędzie.
**Pauza** zachowuje położenie, a **Zatrzymaj** wraca do początku. Górny suwak przewija
program, dolny wybrany ruch. Prędkość można zmieniać od 0,25× do 50×. Szacowany czas
wynika z długości torów i posuwów, w tym przejazdów szybkich. Pomija wymianę narzędzi i
rozruch wrzeciona. Pozostały materiał przedstawia końcowy wynik obliczeń.

Aby sprawdzić tokarkę, zaimportuj `Machines/Turning/Two_axis_lathe.prtz` w edytorze
maszyny. Otwórz osobno `Fixtures/Chucks/Spindle_three_jaw.prtz`, aby obejrzeć wrzeciono
z uchwytem trójszczękowym. Oba przykłady można edytować. Położenie ustawia się ręcznie.
Obliczanie torów toczenia jest niedostępne.

Żółte linie oznaczają posuw roboczy, czerwone przerywane linie oznaczają szybkie przejazdy. Obliczenie sprawdza zakres ruchu i symuluje usuwanie materiału. Przeglądanie kroków korzysta z gotowego wyniku.

Obróbka kieszeni i konturu działa w trzech osiach w trybie 2,5D. Zamknięte obszary szkicu muszą być równoległe do płaszczyzny roboczej XY. Dozwolone są wyspy i osobne pętle. Potrzebny jest frez walcowy o płaskim czole. Narzędzie zagłębia się z posuwem roboczym i przed przejazdem wycofuje się na bezpieczną wysokość. Tolerancja toru ogranicza przybliżenie krzywych. Odcinki i łuki kołowe zachowują postać analityczną.

Szkice mocowania wyznaczają strefy wyłączone, obszary styku i wysokość szczęk. Bryły uchwytów są dodatkowymi przeszkodami. Kolizja frezu lub chwytu z przeszkodą wyklucza użycie wyniku jako półfabrykatu w kolejnym ustawieniu. Ubytek poniżej szczęk i utrata styku powodują osobne ostrzeżenia. Sam styk nie przesądza o sile mocowania.

**Anuluj** odrzuca zmiany. Otwarcie aktualnego wyniku nie powtarza symulacji. Operacje ręczne obsługują ruch liniowy i łuki w XY. Nie są dostępne postprocesory sterowników, toczenie, ruch w czterech i pięciu osiach, wejście adaptacyjne lub po rampie, automatyczny dobór uchwytów ani przekształcenie dowolnej bryły w narzędzie.

Zobacz [przebieg pracy CAM](../../USER_MANUAL.md#first-stage-cam-workflow) i [frezowanie profilu](../../CAM_BODY_DESIGN.md#profile-milling-stage-2026-11-26).
