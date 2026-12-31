# FEM

Run Run Run **Sağlam FEM** Bir Meclis'te. Kaynakları ve bağlarını doğrulayın, sonra yasaklanan Bodies'e kısıtlamalar ve yükler tayin edin. T4 veya T10 ile uyumlu bir statik analiz. Bir kaynağı düzenlemeden sonra, açıkça Meclis'i yeniden üretip hesaplamayı tekrarlayın.

## Seçim kapsamı

Bir sonraki seçim için tüm bir bölüm olayı veya tek bir sonuçlanmış vücut seçin. Ağaçtaki veya View'daki amaçlanan olayları seçin.

## Kaynaklar ve malzeme

Her satır göz ile göz ardı edilir. Bütün bir bölüm gizli, rahatsız edici olmayan Bodies içerir. Consumed Boolean girişleri sadece sonuç üzerinden sayılıyor. Bölüm materyali tedarik eder.

## Yük transferi

Bir bağlantı ekleyin ve iki Bodies bir yüzey paylaşıyor. Yerleşim veya kenar temas tek başına yük devretemez.

## Çizimlerden gelen uzaysal bir truss

Select seçin **Üye FEM** Üzerinde, **FEM** Grup grubu grup grubu. 3D görünümünde, her bir rol olayı seçin. Vücut veya Sketch'e geçiş yapın ve seçimi geliştirmek için bir çizgiye tıklayın. Onayla **OK**. Assign destek ve doğrudan sonuçlanan düğümlere yükler. ZC, Meclis'teki pozisyonlarını kullanır. Danışma üyelerin bir node paylaşmadığını seçin. Sadece projeksiyonda geçen üyeler ayrı ayrı kalır. Onaylayın ve Meclis'i kurtarın. Görün bakalım, [köprü örneği](fem.md#warren).

Bükme ve torsion, etkinleştirin **3D katı eklemlerle çerçeve**. Enter [Nodal anları](fem.md#frame) Meclis'in küresel eksenlerinde.

## Direniş denizleri bizdik

Sürekli, doğrusal olmayan bir çizgi yolu çizin ve kontak uçaktaki bir Assembly Sketch'de dairesel yaylar. Select seçin **Weld…** Ve ve **3D Weldld**Sonra seçin **Direniş denizleri bizdik**. Her iki dokunaklı sayfa yüzlerini alın ve Sketch'i seçin **Seam yolu**.

Enter tam genişlik. 4 mm için, 2 mm'ye ya da sonların etrafında izin verin. Deliklerin ve levha kenarlarının şerit açık tutun. Onayla **OK**. Hem çarşaflar hem de Weld in **Sağlam FEM**. Sadece şerit transferleri yükleniyor. Weld hiçbir kitleye ekmiyor. Bir Sketch düzenlemeden sonra regenerate ve remesh.

![Direniş denizleri bizdik](../images/tr/seam.png)

## Sürekli bir Weldldın sonları

Her iki ortak yüzü seçin. Bir Assembly modelinde belirli bir bölüm kopyasını seçebilirsiniz. Keep Keep Keep Keep **Full uzunluğu** Seçilmiş ve etkinleştirin **Weld limitleri** düz bir koşu için. Başlangıç veya son alana tıklayın ve bir yüz seçin, düz bir kenar ya da bir vertex. Orijinal sonunu tutmak için bir alan boş bırakın.

Bir uçak depozitoyu kendi açılarında kırıyor. Bu son için kesme perpendicular'ı yerine çıkarmanız için trim checkbox'ı açın, bunun yerine perpendicular'ı kesin. Weld eksene bir metin projesi. Doğru bir kenar, eksene en yakın noktasını kullanır. Kenar paralel ise bir vertex seçin.

Use Use Use Use Use **Ekle segment ekle** Bir kaburganın karşı tarafını içerecek şekilde. Çift bir bevel için, aynı düz araziyi tut ve tam tersi vel seçin. Bir destekledikten sonra yenidenjenere. Sadece ortak yüz transfer yükü.

![Sürekli bir Weldldın sonları](../images/tr/weld-limits.png)
