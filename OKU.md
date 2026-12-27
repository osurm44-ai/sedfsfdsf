# Sert Vokal (VST3 autotune vokal zinciri)

## Plugin dosyasını alma (ücretsiz, bilgisayara program kurmadan)
1. github.com'da hesap aç, "New repository" ile boş bir depo oluştur.
2. "uploading an existing file" bağlantısına tıkla, zip'ten çıkan SertVokal klasörünün İÇİNDEKİLERİ sürükle, "Commit changes" de.
3. Depoda `.github` klasörü görünmüyorsa (Mac gizler): "Add file > Create new file", ad olarak `.github/workflows/build.yml` yaz, dosyanın içeriğini yapıştır.
4. "Actions" sekmesinde "VST3 derle" işinin yeşil olmasını bekle.
5. İşe tıkla, en alttaki "Artifacts" kısmından Windows ya da Mac paketini indir.

## Kurulum
- Windows: `SertVokal.vst3` klasörünü `C:\Program Files\Common Files\VST3\` içine koy.
- Mac: `SertVokal.vst3` dosyasını `/Library/Audio/Plug-Ins/VST3/` içine koy. Uygulama imzalı olmadığı için Terminal'de:
  `sudo xattr -cr /Library/Audio/Plug-Ins/VST3/SertVokal.vst3`
- DAW'da plugin taramasını yenile ve vokal kanalına ekle.

## Kullanım
- Önce beat'in tonunu ve gamını seç. Yanlış ton seçilirse ses yanlış notalara çekilir.
- Tune Hızı 0 = robotik sert autotune. 40-80 ms = daha doğal.
- Sertlik = distortion. De-Ess = Türkçedeki s, ş, ç, z seslerinin tıslamasını kısar.
- Vokal kaydı temiz olsun; arkadan beat sızarsa autotune şaşırır.
- Kayıtta DAW buffer'ını 64 ya da 128 yap.
- Hicaz gamı 12 sesli yaklaşık halidir, koma içermez.

## Lisans
JUCE ile yapıldı. Plugin'i başkalarına dağıtacaksan JUCE lisans şartlarına bak (AGPLv3 ya da JUCE lisansı): https://juce.com
