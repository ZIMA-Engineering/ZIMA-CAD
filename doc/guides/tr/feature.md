# İndüksiyon, Devrim ve İnce

## Başlamadan önce başlamadan önce

Bir Bölümde Activate an editable Body in a Part. Yeni malzeme özellikleri bir Assembly içinde etkinleştirilen bir bölüm dahil olmak üzere parçalara aittir.

## Adım adım adım adım adım adım adım adım adım adım adım adım adım adım adım adım at adımları

1. Select seçin **Ekstrüzyon** veya **Döndür**. Yerleştirme referansları, temel uçak ve herhangi bir uçaktaki boşlukları ayarlayın.
2. Aç **Eskiz** Ve profili çizin. Devrim için, eksen olarak yeşil bir inşaat merkezi tanımlamak. Seçilen eksen muhafaza edilir; aksi takdirde ilk uygun merkezin kullanılması gerekir.
3. Sketch the Sketch. Frekans uzunluğu veya devrim açısını ayarlayın ve önbellek tarafından gösterilen yönü inceler.
4. Select seçin **Ekle** veya **Kaldırın**. Duvarlar için, seçin **İnce özellik**, kalınlığı girin ve tarafını veya simetrik dağıtımını seçin.
5. Onay Onay Onaylandı **OK** Hesaplamak ve taahhüt etmek. Use Use Use Use Use **İptal** Beklenmeyen tanımı atlatmak için.

## Ne kontrol etmek için

Kapalı bir profil sağlam yaratabilir; açık bir profil desteklenen ince duvar veya yüzey sonucu kullanır. **Up to…** Operasyon tarafından sağlanan geçerli bir hedef gerektirir.
**Her şey boyunca** Kaldırım için kullanılabilir. Seçilmiş malzeme tarafını kontrol edin.

Yeniden **Özellikler** Düzenleme yapmak için. View, özellikten önce girişi geçici olarak gösteriyor. Tek bir tıklama seçeneği; çift tıkla ekran parametre boyutları.

See See See See See See [İndüksiyon, Devrim ve İnce](../../USER_MANUAL.md#extrusion-revolution-and-thin).

## Stok uzunluğu ve Bölüm boyutları

Bölümde **İlişkiler**, tip `L = ` ve seçin **Bölüm ölçümleri** O zaman sonra **Kiriş uzunluğu da dahil**. Bir milimetre modelinde 5 mm ödenek için, kullanın `L = model.stock_length + 5`. Mevcut atamayı düzeltin eğer `L` Zaten tanımlanmış durumda. Click Click Click Click Click **OK** Ve regenerate.

Düz stok, bitmiş katın boyutunu da Cut yönde kullanır. Bir dairesel viraj, aşırı kesme açıları arasındaki bölüm merkezini kullanır. 1000 mm yarı ve kare ile çeyrek bir daire 1.570.796 mm'ye kadar gelişir. Ayrı ayrı bükme için herhangi bir işlem ücreti ekleyin.

`model.box_x`, `model.box_y` Ve ve `model.box_z` Bölüm axes boyunca sınırları vermek, tespiti kontrol etmek için kullanışlı. Ortak bir stok uzunluğu birden çok Bodies için mevcut değildir.

![Stok uzunluğu ve Bölüm boyutları](../images/tr/length.png)
