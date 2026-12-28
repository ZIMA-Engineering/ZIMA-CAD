# Złożenie

## Przygotowanie

Zapisz części i podzespoły. Utwórz złożenie, wstaw część bazową i unieruchom ją. Każde wystąpienie części ma własne położenie oraz wiązania.

Aktywuj nazwę pliku, aby wyświetlić narzędzia dokumentu, lub **Złożenie**, aby modelować. Kliknij gałąź dwukrotnie lub wybierz **Aktywuj** z menu kontekstowego. Gałąź **Symulacje** zawiera **Mechanizmy**, FEM, CFD i **Analiza**.

Aby sterować kolanem, w relacjach użyj opcji **Wejścia komponentów** i udostępnij kąty TURN w części oraz BEND w podzłożeniu. Połącz BEND z TURN, a w złożeniu nadrzędnym ANGLE z BEND. Zmień ANGLE z 90° na 45° i wybierz **Przebuduj**. Sprawdź współdzielone źródła i zapisz każde osobno. Warianty rodzin są wykluczone.

## Ustalanie położenia

1. Wstaw kolejną część. W jej właściwościach wybierz odniesienie na części, a następnie odpowiadający mu element docelowy.
2. Sprawdź rodzaj wiązania, zwrot oraz odsunięcie. Ikona oka pozwala obejrzeć każde odniesienie osobno. Sprawdź liczbę pozostałych stopni swobody.
3. W płaskim mechanizmie czteroczłonowym połącz korbę i wahacz z nieruchomą ramą. Ustaw pierwszy otwór łącznika współosiowo z czopem korby. Wskaż drugi otwór i czop wahacza. Jeśli osie są równoległe, a wahacz może się obrócić, program obliczy położenie obu elementów. Gdy możliwe są dwa rozwiązania, przyciskiem **Drugie położenie mechanizmu** przełączysz podgląd.
4. Zatwierdź przyciskiem **OK**. **Anuluj** odrzuca zmiany położenia obu części. Jeżeli elementy nie sięgają do siebie, sprawdź ustawienie korby oraz rozstaw osi.
5. Kliknij komponent prawym przyciskiem i wybierz **Aktywuj**, aby edytować go w złożeniu. Zielony znacznik przy pozycji **Aktywne** wskazuje kontekst edycji. Polecenie **Otwórz** pokazuje dokument źródłowy w osobnej karcie. Aby wrócić, kliknij ponownie **Aktywne** lub **Wróć do złożenia**.

Przy wyborze odniesienia widoczne krawędzie i punkty blisko kursora mają pierwszeństwo przed ścianą. Oś można wskazać przez materiał. Prawy przycisk zmienia propozycję, a lewy zatwierdza wybór.

## Przycinanie i ponowne używanie profili ramy

1. Zapisz złożenie, wybierz polecenie **Konstrukcja ramowa** i wskaż szkic. Wybierz profil i kliknij **Przypisz wszystkim**. Aby obrócić pojedynczy pręt, wpisz kąt w stopniach w polu **Obrót**.
2. Dla połączenia teowego słupka z łukiem wybierz węzeł. W wierszu słupka wybierz **Przytnij według profilu** i ustaw wartość w polu **Szczelina spawalnicza**. Jeśli łuk jest wygiętą rurą, wycięcie odwzoruje jej powierzchnię zewnętrzną. Gdy prosty pręt łączy się z końcem łuku pod kątem, możesz wybrać **Połączenie ukośne**. Położenie płaszczyzny cięcia zależy od szerokości obu profili.

Aby uzyskać połączenie w kształcie litery V, narysuj pręt ciągły jako jeden odcinek. Doprowadź oba zastrzały z tej samej strony do wspólnego punktu wewnątrz odcinka. ZC przytnie oba zastrzały do pręta ciągłego i wyznaczy skos między nimi na podstawie ich szerokości.

W widoku ogólnym kliknij **Znajdź dopasowania**. Sprawdź proponowane pary i kliknij **Zastosuj dopasowania**. Oznaczenie `02 ← 01` wskazuje kolejne wystąpienie części 01 na pozycji 02.

![Rama prostokątna z czterema pozycjami i dwiema różnymi częściami](../images/pl/frame-copies.png)

W poleceniu **Lustro** lub **Szyk** uaktywnij pole źródła i kliknij wiersz konstrukcji w drzewie. Cała konstrukcja zajmuje jeden wiersz. Po zmianie szkicu sprawdź nowe profile we właściwościach konstrukcji i potwierdź przyciskiem **OK**. Obie operacje automatycznie uwzględnią te profile. Aby skopiować tylko jeden profil, wybierz go osobno. Po rozłożeniu konstrukcji bieżące profile pozostaną oddzielnymi źródłami. Polecenie **Cofnij** przywraca powiązanie z konstrukcją.

Aby umieścić otwór po przeciwnej stronie, wybierz kopię i zmień ustawienie **Orientacja kopii**. Sprawdź oba końce. Kopia zachowuje cięcia wspólnej części, co może spowodować powstanie szczeliny lub nakładanie się profili. Aby przywrócić cięcia zaprojektowane dla tej pozycji, wybierz **Niezależna** w polu **Przypisana część**.

Po rozłożeniu ramy zwykłe wymiary edytujesz w wybranym wystąpieniu. Zmiany dotyczą wszystkich wystąpień tej samej części. Po otwarciu okna **Właściwości** elementu z odniesieniem zewnętrznym do złożenia ZC przechodzi do wystąpienia, w którym utworzono odniesienie.

## Napęd czworoboku sferycznego

Zapisz [Spherical-4R.asmz](../../../examples/mechanisms/spherical-four-bar/Spherical-4R.asmz) i osiem części w jednym folderze. Otwórz złożenie, wybierz **Mechanizmy** i aktywuj **Spherical 4R** w drzewie. Wybierz **Sprawdź więzy**, a następnie **Uruchom napęd**. Korba wykonuje jeden obrót w sześć sekund, a wahacz porusza się w obie strony.

Osie czterech przegubów obrotowych muszą przecinać się w jednym punkcie. Unieruchom podstawę i użyj jednego napędu. W razie osobliwości lub nieosiągalnego położenia zachowane zostaje ostatnie poprawne położenie. Przykład przedstawia kinematykę bez sprawdzania kontaktu brył.

## Styczność kuli lub walca z płaszczyzną

Wskaż powierzchnię walcową lub kulistą oraz płaszczyznę. Sprawdź stronę styku i w razie potrzeby odwróć zwrot.

![Walec styczny do płaszczyzny ma cztery stopnie swobody.](../images/dialogs/pl/tangent-cylinder.png)

![Kula styczna do płaszczyzny ma pięć stopni swobody.](../images/dialogs/pl/tangent-sphere.png)

## Kontrola

W aktywnym podzespole edytujesz tylko jego bezpośrednie składniki. Aby zmienić geometrię, aktywuj część. Pozostałe elementy złożenia pozostają widoczne jako kontekst. Po edycji źródeł przebuduj złożenie, aby przeliczyć wiązania. Samo przełączanie kart nie uruchamia przebudowy.

Zobacz [podręcznik złożeń](../../USER_MANUAL.md#basic-assembly-workflow), [odniesienia w złożeniu](../../ASSEMBLY_REFERENCES.md) i [analizę MES złożenia](assembly-fem.md).

## Trasa i przepływ w rurach

Zapisz złożenie. W poleceniu **Trasa** wybierz szkic i krzywą 3D. Dla połączonych odcinków użyj linii i łuków kołowych w jednej płaszczyźnie. Wybierz rurę okrągłą, np. CHS 42,4 × 2,5. Ustaw minimalną i maksymalną długość prostych odcinków lub pobierz je z profilu. Uwzględnij istniejącą armaturę za pomocą przyłączy. Sprawdź otwory przelotowe w trójnikach.

Wybierz **Symulacje → CFD → Sieć rurociągów (1D)**, trasę i ciecz. Dla poziomego trójnika o trzech ramionach po 200 mm ustaw ciśnienie całkowite na wlocie na 250 Pa, a oba wyloty na **Do atmosfery**. Kliknij **Oblicz**. Dopływ 4,392 m³/h dzieli się po równo. Wartości dodatnie oznaczają dopływ. W oddzielnej rurze na ilustracji przepływ jest zerowy.

![Przepływ i ciśnienie na pięciu końcach rur](../images/pl/pipe-network.png)

Model zakłada stałą gęstość, również dla powietrza o małej prędkości. Armatura może przekazać `FLOW_ZETA` lub dla cieczy `FLOW_KV`. W przypadku rur prostych przed **OK** zaznacz opcję FEM, aby przenieść średnie ciśnienie statyczne na każdą ściankę wewnętrzną. Dodaj podpory i połączenia w FEM. Po zmianie przepływu powtórz przeniesienie.

## Szyk śrubowy

Dla ośmiu ćwiartek zwoju wraz z oryginałem ustaw oś Z wzdłuż wału. W szyku kołowym wyłącz **Pełny krąg**. Aby uzyskać skok 300 mm, ustaw kąt 90° i **Przesunięcie osiowe na krok** 75 mm. W szyku liniowym wzdłuż Z ustaw odstęp 75 mm i **Obrót na krok** 90°.
