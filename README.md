# IoT Tabanlı rPET Filament Üretim Makinesi – Sıcaklık Kontrol Ünitesi

Atık PET şişelerden kesilen şeritleri eriterek 3D yazıcı filamenti üretmeye yönelik makinenin **kapalı döngü hotend sıcaklık kontrol ve IoT izleme ünitesi**. Arduino Uno R3, NTC 100K termistör ile sıcaklığı ölçer, IRLZ44N MOSFET üzerinden 12V ısıtıcı fişeği PWM ile sürer ve hedef sıcaklığı korur. ESP-01S Wi-Fi modülü aracılığıyla sıcaklık verileri **ThingSpeak** bulut servisine gönderilir, hedef sıcaklık ise yerel ağdaki web arayüzü üzerinden ayarlanır.

> ⚠️ **Dikkat:** Bu devre 220V AC şebeke gerilimi ve 260 °C'ye ulaşabilen ısıtıcı bileşenleri içerir. Kurulumu yalnızca ilgili elektriksel bilgiye sahip kişiler yapmalı ve ısıtıcıyı **gözetim altında olmadan çalıştırmamalıdır**. Ayrıntılar için [Güvenlik](#güvenlik) bölümüne bakın.

## Özellikler

- NTC 100K termistör ile sıcaklık ölçümü (Beta denklemi, 20 örnek ortalaması)
- PI kontrol ile PWM ısıtıcı sürme (hedef aralık 30–260 °C, 0 = kapalı)
- 16×2 I2C LCD ekranda anlık sıcaklık, hedef sıcaklık, IP adresi ve hata durumlarının gösterimi
- ESP-01S ile eş zamanlı AP (`LCD_Kontrol`) ve STA (Wi-Fi / hotspot) modu
- Yerel HTTP web arayüzü (Port 80) üzerinden hedef sıcaklık ayarı ve ısıtıcı kapatma
- Her 20 saniyede bir sıcaklık (Field 1) ve hedef sıcaklık (Field 2) verilerinin **ThingSpeak**'e aktarılması
- Açılışta alınan IP adresinin 30 saniye boyunca LCD'de gösterilmesi
- Çok katmanlı yazılım güvenliği ve 2 saniyelik Watchdog koruması

## Donanım

| Malzeme | Görevi |
|---|---|
| Arduino Uno R3 (ATmega328P) | Ana kontrolcü (PI kontrol, NTC okuma, LCD ve ESP yönetimi) |
| IRLZ44N Logic-Level N-Kanal MOSFET (soğutuculu) | 12V ısıtıcıyı düşük taraftan (low-side) PWM ile anahtarlar |
| NTC 100K termistör (Beta ≈ 3950) | Hotend sıcaklık geri bildirimi |
| 16×2 karakter LCD + PCF8574T I2C adaptör (0x27) | Yerel durum ve hata ekranı |
| ESP-01S (ESP8266) + adaptör modülü | Kablosuz haberleşme (HTTP sunucu ve ThingSpeak istemcisi) |
| 4 kanallı 5V ↔ 3.3V seviye dönüştürücü | Arduino (5V) ile ESP-01S (3.3V) UART hatlarında seviye dönüşümü |
| CATA 12V DC güç kaynağı (PSU) + 220V topraklı AC kablo | 12V besleme ve topraklı şebeke girişi |
| KCD1-T125 rocker anahtar | 220V faz (L) hattı açma/kapama anahtarı |
| 12V DC jaklı güç kablosu | PSU 12V çıkışından Arduino DC güç soketine besleme |
| 470 µF 35V elektrolitik kondansatör | 12V besleme hattı filtreleme |
| 220 Ω (1 adet), 10 kΩ (2 adet) direnç | Gate koruma, Gate pull-down ve NTC gerilim bölücü |
| Anycubic hotend (4 pinli: ısıtıcı + NTC sensör) | Filament eritme ünitesi |
| 40×40 mm 12V fan, PWM DC motor hız kontrolü, JGY-370 12V 5 RPM motor | Soğutma ve filament çekme/sarım tahriki |

## Bağlantılar

Tam şema: [`docs/baglanti-semasi.png`](docs/baglanti-semasi.png)

**Güç ve ısıtıcı sürme**

| Bağlantı | Not |
|---|---|
| 220V AC Faz (L) → Anahtar Pin 1 → Pin 2 → PSU L | N ve PE doğrudan PSU N ve PE uçlarına bağlanır |
| PSU +12V (V+) → 470 µF (+), DC Jak (+), Hotend Pin 1, PWM Motor Power (+), Fan (+) | 12V ana güç dağıtımı |
| Arduino D9 → 220 Ω → MOSFET Gate (sol) | PWM gate sürüşü |
| MOSFET Gate → 10 kΩ #1 → GND | Açılış/reset pull-down direnci |
| Hotend Pin 2 → MOSFET Drain (orta) | Anahtarlanan ısıtıcı dönüşü |
| MOSFET Source (sağ) → PSU GND (V−) | **Kalın kablo**, doğrudan PSU'ya |

**Sensör ve ekran**

| Bağlantı | Not |
|---|---|
| 5V → 10 kΩ #2 → A0 → Hotend Pin 3 (NTC) → Hotend Pin 4 (GND) | Gerilim bölücü sıcaklık sensörü |
| LCD SDA → A4, SCL → A5, VCC → 5V, GND → GND | I2C haberleşme (0x27) |

**ESP-01S**

| Bağlantı | Not |
|---|---|
| Arduino D3 (TX) → HV1 → LV1 → ESP RX | SoftwareSerial TX (seviye dönüştürücülü) |
| Arduino D2 (RX) ← HV2 ← LV2 ← ESP TX | SoftwareSerial RX (seviye dönüştürücülü) |
| HV → 5V, LV → Arduino 3.3V | Seviye dönüştürücü referans gerilimleri |
| ESP adaptör VCC (5V) → 5V, GND → GND | Modül üzerindeki regülatör 5V'u 3.3V'a düşürür |

12V yüksek akım hatlarını (özellikle ısıtıcı akımı ≈ 3,5–4 A) breadboard veya ince plaket yollarından **geçirme**; kalın kablo, lehim ve makaron kullan. Tüm sinyal ve modül GND hatlarını **PSU GND (V−) ucunda** birleştir; MOSFET Source'un kalın kablosu ayrı olarak aynı uca gitsin (aksi halde ısıtıcı akımı termistör okumasını bozabilir).

## Yazılım

- **Geliştirme ortamı:** Visual Studio Code + PlatformIO
- **Platform:** `atmelavr`, kart `uno`, çerçeve `arduino`

`platformio.ini`:

```ini
[env:uno]
platform = atmelavr
board = uno
framework = arduino
monitor_speed = 9600
lib_deps =
    marcoschwartz/LiquidCrystal_I2C@^1.1.4
    arduino-libraries/LiquidCrystal@^1.0.7
```

Kullanılan kütüphaneler: `LiquidCrystal_I2C`, `Wire`, `SoftwareSerial`, `avr/wdt.h`, `math.h`.

### Kurulum

1. Depoyu klonla ve VS Code'da PlatformIO ile aç.
2. `src/main.cpp` içindeki ayarları gir (aşağıda).
3. Arduino'yu USB ile bağla, **Build** ve **Upload** yap.
4. Seri monitörü 9600 baud'da aç.
5. İlk testi **12V takılı değilken**, yalnızca USB ile yap. LCD'de oda sıcaklığı görünmeli.

### Yapılandırma

`src/main.cpp` dosyasının başındaki değerler:

```cpp
const char WIFI_ADI[]   = "WIFI_ADINI_YAZ";      // 2.4 GHz Wi-Fi veya telefon hotspot'u
const char WIFI_SIFRE[] = "WIFI_SIFRENI_YAZ";
const char TS_ANAHTAR[] = "THINGSPEAK_WRITE_API_KEY";
```

> 🔒 **Wi-Fi şifreni ve API anahtarını depoya yükleme.** GitHub'a göndermeden önce bu üç değeri yukarıdaki gibi yer tutucularla değiştir. Anahtar yanlışlıkla yayınlandıysa ThingSpeak'te **API Keys → Generate New Write API Key** ile yenile. Koddaki `LCD_Kontrol` ağının varsayılan şifresini de değiştir.

LCD'de yazı çıkmazsa `LiquidCrystal_I2C lcd(0x27, 16, 2);` satırında adresi `0x3F` yap ve modülün arkasındaki kontrast vidasını ayarla.

### ThingSpeak kurulumu

1. [thingspeak.mathworks.com](https://thingspeak.mathworks.com) adresinde hesap aç (ücretsiz plan, ticari olmayan kullanım için).
2. Yeni kanal oluştur: **Field 1 = Sicaklik**, **Field 2 = Hedef**.
3. **API Keys** sekmesinden **Write API Key**'i kopyalayıp koda gir.
4. Ücretsiz planda iki gönderim arası en az 15 saniye olmalıdır, kod 20 saniyede bir gönderir.

## Kullanım

1. Açılışta LCD'de **IP adresi** 30 saniye görünür (Wi-Fi'a bağlanamazsa `Internet: YOK` ve `AP:192.168.4.1` yazar).
2. Aynı ağdaki bir cihazdan tarayıcıda `http://<IP adresi>` aç (başına `http://` yaz, `https` değil).
3. Hedef sıcaklığı gir ve **Ayarla**'ya bas. **KAPAT** bağlantısı ısıtıcıyı durdurur.
4. Veriler ThingSpeak kanalının **Private View** sekmesinde grafik olarak izlenir.

Telefon hotspot'u kullanıyorsan ve IP'yi göremezsen: Windows'ta ağı `ping` ile tarayıp `arp -a` çıktısında ESP'nin MAC adresine bak.

ESP'nin kendi ağından da erişilebilir: `LCD_Kontrol` ağına bağlan ve `http://192.168.4.1` aç. Bu modda internet kesilir ve telefon hotspot'u açıkken telefon bu ağa bağlanamaz.

## Güvenlik

**Yazılım korumaları** (hata olursa ısıtıcı kapanır ve sistem kilitlenir, reset gerekir):

- Termistör koparsa veya kısa devre olursa (`HATA: SENSOR`)
- Sıcaklık hedefi 10 °C aşarsa (`HATA: COK SICAK`)
- Isıtılırken 40 saniyede sıcaklık yükselmiyorsa (`HATA: ISINMIYOR`)
- Mutlak üst sınır 275 °C, hedef aralığı 30–260 °C, güç en fazla %78 (PWM 200/255)
- Watchdog (2 saniye) kod kilitlenirse Arduino'yu yeniden başlatır
- Açılışta ısıtıcı **kapalıdır**, kullanıcı hedef girene kadar ısınmaz

**Önemli uyarılar:**

- Yazılım korumaları MOSFET'in kısa devre arızasında işe yaramaz. Isıtıcıyı **başında olmadan çalıştırma** ve gerekirse 12V hattına sigorta (≈5 A) koy.
- Hotend'in içinde PTFE boru nozula kadar iniyorsa 240–250 °C üzerinde **kullanma** (zararlı duman). Daha yüksek sıcaklık için all-metal heat break gerekir.
- Termistör ve ısıtıcı bloğa sıkıca oturmalı; termistör gevşekse kod sıcaklığı düşük okuyup ısıtmaya devam eder.
- 220V bağlantıları yalıtımlı, kapalı bir kutuda yapılmalı; PSU'nun PE (toprak) ucu bağlanmalıdır.
- Web arayüzünde **kimlik doğrulama yoktur**. Aynı ağdaki herkes hedefi değiştirebilir. Modemde bu cihaz için **port yönlendirme yapma**.
- Arduino 12V jak girişinden beslenirken ESP ve LCD de onun 5V hattında çalışıyorsa kart üzerindeki regülatör ısınabilir. Aşırı ısınırsa ESP'yi ayrı bir 5V kaynaktan besle.

## Bilinen sınırlamalar

- ESP ile SoftwareSerial haberleşmesi 9600 baud'dır, web isteği sırasında LCD birkaç saniye güncellenmeyebilir (ısı kontrolü etkilenmez).
- ThingSpeak ücretsiz planı: yılda 3 milyon mesaj, en az 15 saniye aralık.
- NTC Beta değeri (3950) varsayımdır; yüksek sıcaklıkta birkaç derece sapma olabilir. Mümkünse bir referans termometreyle doğrula.

## Proje yapısı

```
.
├── platformio.ini
├── src/
│   └── main.cpp
├── docs/
│   └── baglanti-semasi.png
└── README.md
```

## Lisans

Lisans henüz belirtilmedi. Paylaşmadan önce bir lisans seç (örneğin MIT) ve `LICENSE` dosyasını ekle.
