# Zaokrąglenie i fazowanie

## Przygotowanie

Aktywuj edytowalną bryłę części z obliczoną geometrią. Do wyboru są krawędzie bryły w miejscu danej operacji w historii.

## Obróbka krawędzi

1. Wybierz **Zaokrąglenie** lub **Fazowanie**. To samo okno właściwości służy do późniejszej edycji.
2. Klikaj krawędzie, aby dodawać je do listy lub usuwać. Sprawdź wybór.
3. Dla zaokrąglenia wybierz promień stały R albo zmienny R1 → R2 i sprawdź kierunek. Dla fazowania wybierz A × A, A × B albo A i kąt. Przy fazie niesymetrycznej sprawdź stronę odniesienia.
4. Wybierz **ZIMA** lub **OCCT** i przejrzyj automatycznie dołączone odcinki styczne. Usunięcie wiersza usuwa z wyboru tylko ten odcinek. Po nieudanej próbie ZIMA nie przełącza się automatycznie na OCCT.
5. **OK** uruchamia obliczenia. **Anuluj** odrzuca zmiany.

## Kontrola

Sprawdź krawędzie i stronę obróbki. Po ponownym otwarciu właściwości widać stan przed operacją, dzięki czemu można poprawić wybór krawędzi. Dwukrotne kliknięcie zaokrąglenia pokazuje wymiary.

Jeśli pierwsze **OK** zgłosi błąd, możesz poprawić dane. Ponowne **OK** bez zmian pozwala zachować poprawną strukturalnie definicję jako nierozwiązaną. Geometrię trzeba naprawić we właściwościach.

Zobacz [obróbkę krawędzi](../../USER_MANUAL.md#fillet-and-chamfer) i [zasady doboru parametrów](../../EDGE_TREATMENT_COMMANDS.md).
