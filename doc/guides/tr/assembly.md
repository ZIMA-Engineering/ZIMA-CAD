# Montaj

## Başlamadan önce başlamadan önce

Yerli parçaları veya alt toplulukları hazırlayın, sonra bir Assembly oluşturun (`.asmz`). Her bir eklenme kendi kimliğini ve yerleştirmesine sahiptir.

Dosya adı belge araçları veya **Montaj** modellemek için. Çift tıkla bir şube veya sağ tıklama ve seçin **Etkinleştirin**. **Simülasyonlar** Grup grupları gruplar grup grupları **Mekanizmalar**FEM, CFD ve **Analiz Analizi**.

Bir direği sürmek için, Bölümde ve BEND'yi altassembly'de ortaya çıkarmak **Bitirme girdileri** İlişkilerde. BEND'yi TURN'ye ve ebeveyn ANGLE'ye BEND'ye Connect BEND'yi 90°'den 45°'e kadar değiştirin ve seçim yapın **Yeniden oluştur**. Her birini kurtarmadan önce paylaşılan kaynakları kontrol edin. Aile varyantları dışlanır.

## Adım adım adım adım adım adım adım adım adım adım adım adım adım adım adım adım at adımları

1. Use Use Use Use Use **Ekle bileşen** Bir Bölüm veya nested Assembly eklemek. Ağaçtaki olayını gözden geçirin.
2. Olayın Açıklanması **Özellikler**. Bir bileşen referans alanı, geometrisini seçin, sonra karşılık gelen kendi referansını seçin.
3. Teklif edilen eşi ve değerini seçin. Amaçlı çeviri ve rotasyonel özgürlüklerin kalmasına kadar bağımsız referanslar ekleyin.
4. Yerleştirmeyi deneyin ve onaylayın **OK**. **İptal** Önceki yerleştirmeleri bekleyen değişiklikler ve geri yüklemeler, bağımlı bileşenler de dahil.
5. Doğru bir bileşeni açın ve seçin **Etkinleştirin** Onu yerinde düzenlemek. Bir yeşil çekin yanında **Aktif Aktif Aktif Aktif Aktif Aktif** Düzenleme bağlamına işaret eder. **Aç** Kaynağı ayrı bir sekmede gösterir. Select seçin **Aktif Aktif Aktif Aktif Aktif Aktif** Tekrar veya tekrar **Assembly'ye dön** Geri dönmek için.

Referans alanlarında, yüzünün önünde seçmek için görünür bir kenar veya noktanın yakınında hedefleme. Ayrıca malzeme ile bir eksen seçebilirsiniz. Doğru tıklama döngüleri adaylar, sol tıkla onaylar.

## Trim ve yeniden çerçeve üyeleri

1. Montajı kurtarın, seçin **Çerçeve konstrüksiyonu** Ve bir çizer seçin. Bir bölüm seçin ve tıklayın **Her şeye tayin et**. Bir üyenin bakış açısını altında derecelere girmesini seçin **Profil rotasyonu**.
2. Bir T ortakta bir arşiv için, düğümü seçin. Posta sırasında seçim yapın **Bölüm Adı** Ve ayarlayın **Weld boşluk**. Eğer arşiv iyi bir tüpse, kesme dış yüzeyini takip eder. Doğru üyenin bir açıdan arşivin sonunu topladığı bir köşede, seçebilirsiniz **Mitre**. Her iki bölüm genişlikleri kesim uçağı belirler.

Bir V ortak için, sürekli rayı tek bir segment olarak çizin. Her iki dişçiyi segmentin içinde aynı noktada bitirin, aynı taraftan yaklaşın. ZC hem demiryoluna hem de genişliğine dayanan bir mitre kesti.

Genel Bakışta **Find maçlarını bul**. Önerilen çiftleri gözden geçirin ve tıklayın **Use maçlarını kullanın**. Etiket `02 ← 01` 2. Bölüm 01'in pozisyonunda ikinci bir olay 02.


Çünkü bir **Aynala** veya **Çoğaltma**, kaynak alanını etkinleştirin ve ağaç sırasına tıklayın. Bütün çerçeve bir sıraya kapılır. Bir çizer değiştirmeden sonra, Frame Properties'deki yeni üyeleri gözden geçirin ve doğrulayın **OK**. Her iki kopya da yeni üyeliği otomatik olarak takip eder. Sadece onu kopyalamak yerine bir üye seçin. Çerçeveyi çözme, mevcut üyeleri ayrı kaynaklar olarak tutar. **Geri al** Bağlantıyı çerçeveye geri yükleyin.

Aksine bir delik koymak için, kopyayı seçin ve değiştirin **Kopyalama yönlendirme**. Inspect her ikisi de biter. Kopya, bir boşluk veya çakışmayı bırakabilen paylaşılan bölümün kesintilerini tutar. Bu pozisyon için tasarlanmış kesimleri geri yüklemek için, set **Bölünmüş kısım** toklanmak için **Bağımsız bağımsız bağımsız**.

Çerçeveyi çözdikten sonra, seçilen olaydaki sıradan boyutları düzenler. Değişiklikler aynı Bölümdeki tüm olayları etkiler. Açılış açılışı **Özellikler** Dış bir montaj referansı olan bir özellik için, bu referansın oluşturulduğu olaylara sizi götürüyor.

## Bir s global dört bar sürüyor

Keep Keep Keep Keep [S global-4R .asmz](../../../examples/mechanisms/spherical-four-bar/Spherical-4R.asmz) ve sekiz bölümü bir klasörde. Assembly açın, seçin **Mekanizmalar** Ve aktive etmek ve etkinleştirin **S global 4R** Ağaçta. Select seçin **Evaluate kısıtlamaları** Ve ve **Başlangıç Motoru Başlayın**. Crank bir kez altı saniyede dönerken, rocker geri döner ve ileri gider.

Dört reolute axes bir noktada buluşmalıdır. Zeminin zemini yerleştirin ve tek bir sürücü kullanın. Tekil veya ulaşılamaz bir komut son geçerli pozu tutar. Örnek kinematikleri gösterir ve sağlamlar arasında temas kontrol etmez.

## Bir planar dört bar bağlantısını kapat

Çerçeve Bölümünün. Krank ve rocker'ı çerçevede ayırmak için bağlayın. Çiftenin Özelliklerinde, ilk sık sıkını crank pin ile hizalayın. İkinci delik ve son kobiyal eş için rocker pin seçin. Axes paralel olmalı ve rocker serbest. İki pozisyon mümkün olduğunda, önbellek arasında geçiş yapın. OK her iki yerleştirmeyi de birlikte kurtarıyor. Cancel restoreleri her ikisini de geri yüklemeler. Eğer pins ulaşmıyorsa, crank açısını ayarlamak veya önemli spacing kontrol edin.

## Bir uçağa karşı Sphere veya silindir

Bir bileşen üzerinde küresel veya silindirik bir yüz ve diğer bir planlı yüz veya datum uçağı diğer tarafta seçin. The row offers the row offers **Tangent** Otomatik otomatik olarak otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik otomatik. Ya eğri destek ya da uçak hareket eden bileşene ait olabilir. Uçağın hangi tarafını eğri desteğe dokunduğunu seçmek için taraf kullanın; iki göz kontrolleri bağımsız referansları denetim eder. Onayla **OK**.

Bir alan beş derece özgürlüğü korur. Bir silindir dört tutar: onun ekseni yarı yarıya eşit bir şekilde uçağa paralel kalır. Tangency, kayma olmadan yuvarlanmak için birkaç rotasyon yapmaz. Mesafe dengesi veya sınırları yok. İletişim destek uçağına karşı tanımlanır; diğer geometri ile kesilmiş yüz sınırı veya çarpışmaları kontrol etmez.

![Bir uçağa silindirik: dört kalan özgürlük derece.](../images/dialogs/tr/tangent-cylinder.png)

Bir uçağa silindirik: dört kalan özgürlük derece.

![Bir uçağa Sphere tangent: Kalan beş özgürlük derecesi.](../images/dialogs/tr/tangent-sphere.png)

Bir uçağa Sphere tangent: Kalan beş özgürlük derecesi.

## Ne kontrol etmek için

Sadece acil bağlı Assembly pozisyonları bir bileşen. İç yerleştirmelerini düzenlemeden önce bir subassembly etkinleştirin. Üst düzey sahne bağlam olarak görünür ve dış geometri sadece referans materyalidir.

Mevcut hesaplanmış bölüm geometrisi onun olaylarda görünür. **Yeniden oluştur** Açıkça eşleri ve Assembly ait işlemleri çözer; anahtarlama sekmeleri değişmez. Yeni malzeme özellikleri, Assembly seviyesinde değil, bölümlerde yazılır.

See See See See See See [Assembly iş akışı](../../USER_MANUAL.md#basic-assembly-workflow) Ve ve [Assembly referansları](../../ASSEMBLY_REFERENCES.md).

[FEM](assembly-fem.md)

## Rota ve boru akışı

Montajı Kurtarın. In in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in **Yol Tarifi**, bir çizer ve 3D eğri seçin. Bağlantılı bir run için tek bir uçakta hatları ve dairesel virajlar kullanın. CHS 42.4 gibi yuvarlak bir tüp seçin × 2.5. Doğru parçalar için minimum ve maksimum uzunluklar ayarla veya onları profilden miras alın. Limanları tarafından mevcut kontamineleri ekleyin. Her bir teede fiziksel açılmayı kontrol edin.

In in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in **Simülasyonlar → CFD → Pipe network (1D)**Ancak rotayı ve sıvıyı seçin. Üç 200 mm bacakları olan bir yatay tee için, toplam baskıyı 250 Pa'ya ve her iki çıkışa 250 Pa'ye ayarlayın **Atmosfere açık**. Click Click Click Click Click **Hesaplama**. 4.392 m3/h'nin inlet akışı eşit şekilde bölünür. Olumlu değerler akışta işaret eder. Görüntüdeki ayrı boru hiçbir akışa sahip değildir.

![Beş uçta akış ve baskı](../images/tr/pipe-network.png)

Sadece düşük hızlı hava için de dahil olmak üzere sürekli yoğunluk kullanın. Bir özellik tedarik edebilir `FLOW_ZETA` Ya da sıvılar için, `FLOW_KV`. Düz tüpler için, FEM seçeneği daha önce **OK** kopyalama, her içsel duvarın statik basıncı anlamına gelir. FEM'de destek ve bağlantıları ekleyin, akış değişiklikleri sonrasında transferi tekrarlayın.

## Bir vida ile birlikte

Orijinal dahil sekiz çeyrek uçuş için, Z'yi mille hizalayın. Bir daireselde **Çoğaltma**, açık, **Full Circle** 90° ve set **Axial adım** 300 mm bir atış için 75 mm. Z boyunca lineer bir modelde 75 mm spacing ve set **Adım adım adım atılır** 90°.
