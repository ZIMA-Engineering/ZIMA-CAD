# Swee

## Başlamadan önce başlamadan önce

Değiştirilebilir bir parça vücudu etkinleştirin. Select seçin **2B süpürme**, **3B süpürme** veya
**Helis boyunca süpür** İhtiyacınız olan yola göre; ayrı araçlardır.

## Adımlar: 2D Sweep

1. Konteyneri yerleştirin ve onu seçin **XY / XZ / YZ** Yol uçağı.
2. Aç **Yol çizer…**. Bir bağlantılı açık yolu veya desteklenen kapalı bir zincir çizin. Açık bir yol Origin'den uzaklaşabilir; yazarlı yön ilk istasyonu belirler. Sketch'i bitirin.
3. İlk istasyonun Açıklanması **Eskiz** ve boş bir profil tanımlayın. Uçağı patikatına perpendiculardır.
4. Daha sonra ihtiyaç duyulan profilleri ekleyin. Boş bir sonraki istasyon önceki profili miras alır; kapalı bir yolun kapanış istasyonu ilk profili kullanır. Farklı bir tedarik profili bir geçiş yaratır.
5. Seç **Gövde**, **İnce özellik** veya **Yüz**, malzeme çalışmasını gözden geçirin ve doğrulayın **OK**. **İptal** Düzenlemeleri bekleyen kartlar.

## Ne kontrol etmek için

İnce duvar sonucu bir kalınlık ve tarafa ihtiyaç duyar; bir yüzey sonucu sadece uncapped ve katkıdır. 3D'de süpürücü, kullanım **Point order order** Maç profili sınırları. Helix Sweep temel çemberi / başlangıç noktası, radial rehber, saha ve kesit gerektirir.

**Basitlik** Vücut milimeters'te yaklaşık toleransı değiştirir, sadece kaliteli görünme. Modeliniz tarafından gerekli olan doğruluğu koruyun.

See See See See See See [2B süpürme](../../SWEEP_2D.md), [3B süpürme](../../3D_CURVE_AND_SWEEP.md) Ve ve [Shelical süpürücü](../../HELICAL_SWEEP.md).

## Hoş veya kablo kablosu

In in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in **Esneklik özellikleri**, seçin **Hoş veya kablo kablosu**. Bir yüz veya açık 2D veya 3D sağlam bir süpürün ağacı. Bu süpürücü için ayrı bir vücut kullanın. En az viraj yarımı ayarlayın veya çeki devre dışı bırakmak 0 girin. 0,5'in bir yüzü, yay simetrik olarak dağıtılır.

Select seçin **Try try Try Try Try Try Try Try Try Try Try Try Try Try Try Try Try Try Try Try Try Try Try Try Try Try Try Try Try Try Try** Ve mor kontrolü sürükleyin. Son son uç onun koordinasyonu boyunca hareket eder. Her aralığı onun uzunluğu tutar. Intermediate çatlakları koymak ve 3D Tangent yönde düzeltmelere izin vermek için kalır. Lineer seyahat için, girdiyi bir kayaç eklemine bağlayabilirsiniz. Bir taut hortumu seyahat limitleri. Imkansız bir viraj son geçerli pozu korur.

![Hoş veya kablo kablosu](../images/tr/hose.png)

In in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in **Mechanism özellikleri**, seçin **Esnek giriş ekle**. Seç **Move fits** hortum için ve her uç için bir mekanizma üyesi seçin. Hortumun kendisini vücuduna son sabit bir şekilde tutmak için seçin. İlk poz, montaj dengelemesini ve yönelimini ayarlar. Konforlar üzerindeki sonları yerleştirin ve başlamadan önce bükme için hafifçe bırakın. Hareket hazırlamaktan sonra, hareketli bir uyum sürükleyin veya mevcut ortak özgürlüklerin içindeki halkalarını döndürür. X Tangent'ı takip eder.

![Move fits](../images/tr/hose-ends.png)
