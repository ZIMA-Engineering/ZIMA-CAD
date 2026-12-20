# Złożenie

## Przygotowanie

Zapisz części i podzespoły. Utwórz złożenie, wstaw część bazową i unieruchom ją. Każde wystąpienie części ma własne położenie oraz wiązania.

W prawym górnym rogu przełączaj tryby **Złożenie**, **Mechanizmy**, **FEM** i **Renderowanie**. Sama zmiana trybu nie tworzy obiektów. Aby rozpocząć pierwszą analizę lub scenę, wybierz **Utwórz analizę MES** lub **Utwórz scenę renderowania**.

## Ustalanie położenia

1. Wstaw kolejną część. W jej właściwościach wybierz odniesienie na części, a następnie odpowiadający mu element docelowy.
2. Sprawdź rodzaj wiązania, zwrot oraz odsunięcie. Ikona oka pozwala obejrzeć każde odniesienie osobno. Sprawdź liczbę pozostałych stopni swobody.
3. W płaskim mechanizmie czteroczłonowym połącz korbę i wahacz z nieruchomą ramą. Ustaw pierwszy otwór łącznika współosiowo z czopem korby. Wskaż drugi otwór i czop wahacza. Jeśli osie są równoległe, a wahacz może się obrócić, program obliczy położenie obu elementów. Gdy możliwe są dwa rozwiązania, przyciskiem **Drugie położenie mechanizmu** przełączysz podgląd.
4. Zatwierdź przyciskiem **OK**. **Anuluj** odrzuca zmiany położenia obu części. Jeżeli elementy nie sięgają do siebie, sprawdź ustawienie korby oraz rozstaw osi.
5. Kliknij komponent prawym przyciskiem i wybierz **Aktywuj**, aby edytować go w złożeniu. Zielony znacznik przy pozycji **Aktywne** wskazuje kontekst edycji. Polecenie **Otwórz** pokazuje dokument źródłowy w osobnej karcie. Aby wrócić, kliknij ponownie **Aktywne** lub **Wróć do złożenia**.

Przy wyborze odniesienia widoczne krawędzie i punkty blisko kursora mają pierwszeństwo przed ścianą. Oś można wskazać przez materiał. Prawy przycisk zmienia propozycję, a lewy zatwierdza wybór.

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
