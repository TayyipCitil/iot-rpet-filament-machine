#include <Arduino.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <SoftwareSerial.h>
#include <avr/wdt.h>
#include <math.h>

LiquidCrystal_I2C lcd(0x27, 16, 2);
SoftwareSerial esp(2, 3);   // RX=2 (ESP TX), TX=3 (ESP RX)

// ---------- Isitici ayarlari ----------
const byte ISITICI_PIN = 9;
const byte NTC_PIN = A0;
const int  MAKS_PWM = 200;
const int  MIN_HEDEF = 30;
const int  MAKS_HEDEF = 260;
const float MUTLAK_SINIR = 275.0;
const float SERI_DIRENC = 10000.0;
const float NTC_R25 = 100000.0;
const float BETA = 3950.0;

// ---------- Wi-Fi / ThingSpeak ----------
const char WIFI_ADI[]   = "-----------";      // <-- kendi Wi-Fi adin (2.4 GHz)
const char WIFI_SIFRE[] = "-----------";    // <-- kendi Wi-Fi sifren
const char TS_ANAHTAR[] = "-----------";    // ThingSpeak Write API Key
const unsigned long GONDERIM_ARALIGI = 20000UL;  // en az 15 sn olmali
bool wifiBagli = false;
unsigned long sonGonderim = 0;
unsigned long sonWifiDeneme = 0;
unsigned long ipBitis = 0;     // bu ana kadar LCD'de IP gosterilir

int hedef = 0;                  // 0 = isitici kapali
float sicaklik = 0;
float integral = 0;
float enDusuk = 999;            // hedef degisince gorulen en dusuk deger
bool ulasildi = false;          // hedefe bir kez inildi/cikildi mi
float kontrolSicaklik = 0;
unsigned long kontrolZamani = 0;
unsigned long sonOlcum = 0;
const char *hataMesaj = NULL;   // NULL degilse sistem kilitli
float hataSicaklik = 0;
byte asiriSayac = 0, sensorSayac = 0;
bool veriAliniyor = false;      // alim sirasinda LCD yazma

// ---------- Web sayfasi ----------
const char SAYFA[] PROGMEM =
  "HTTP/1.1 200 OK\r\n"
  "Content-Type: text/html; charset=UTF-8\r\n"
  "Connection: close\r\n\r\n"
  "<!DOCTYPE html><meta name='viewport' content='width=device-width'>"
  "<h2>rPET Isitici</h2>"
  "<form action='/'><input type='number' name='t' min='0' max='260' required>"
  "<button>Ayarla</button></form>"
  "<p><a href='/?t=0'>KAPAT</a> | <a href='/'>Yenile</a></p>";

char satir[64];                 // HTTP isteginin ilk satiri

float sicaklikOku() {
  long toplam = 0;
  for (byte i = 0; i < 20; i++) toplam += analogRead(NTC_PIN);
  float adc = toplam / 20.0;
  if (adc < 15 || adc > 1010) return -999;
  float r = SERI_DIRENC * adc / (1023.0 - adc);
  return 1.0 / (1.0 / 298.15 + log(r / NTC_R25) / BETA) - 273.15;
}

void satirYaz(byte no, const char *metin) {
  char tam[17];
  snprintf(tam, sizeof(tam), "%-16s", metin);
  lcd.setCursor(0, no);
  lcd.print(tam);
}

void hataVer(const char *mesaj) {
  analogWrite(ISITICI_PIN, 0);
  hataMesaj = mesaj;
  hataSicaklik = sicaklik;
  hedef = 0;
  Serial.println(mesaj);
}

void ekranGuncelle() {
  char a[17], b[17], s[8];
  if (hataMesaj) {
    bool yukseliyor = sicaklik != -999 && hataSicaklik != -999 &&
                      sicaklik > hataSicaklik + 5;
    snprintf(a, sizeof(a), "%s", yukseliyor ? "TEHLIKE 12V CEK" : hataMesaj);
  } else if (hedef == 0) {
    snprintf(a, sizeof(a), "Hedef: KAPALI");
  } else {
    snprintf(a, sizeof(a), "Hedef: %d%cC", hedef, 223);
  }
  if (sicaklik == -999) {
    snprintf(b, sizeof(b), "Sensor yok");
  } else {
    dtostrf(sicaklik, 1, 1, s);
    snprintf(b, sizeof(b), "Olcum: %s%cC", s, 223);
  }
  satirYaz(0, a);
  satirYaz(1, b);
}

// Isi kontrolu. Tum bekleme donguleri bunu cagirir.
void gorev() {
  wdt_reset();
  if (millis() - sonOlcum < 500) return;
  sonOlcum = millis();
  sicaklik = sicaklikOku();

  int pwm = 0;
  if (!hataMesaj) {
    if (sicaklik == -999) {
      if (++sensorSayac >= 4) hataVer("HATA: SENSOR");
    } else {
      sensorSayac = 0;
      float fark = hedef - sicaklik;
      if (sicaklik < enDusuk) enDusuk = sicaklik;
      if (hedef > 0 && sicaklik <= hedef + 3) ulasildi = true;

      // Hedefi 10 derece gecti (hedef dusurulunce soguma hata sayilmaz)
      bool asiri = sicaklik > MUTLAK_SINIR ||
                   (sicaklik > hedef + 10 &&
                    (ulasildi || sicaklik > enDusuk + 15));
      if (asiri) {
        if (++asiriSayac >= 4) hataVer("HATA: COK SICAK");
      } else {
        asiriSayac = 0;
        if (hedef > 0) {
          if (fabs(fark) < 15) integral = constrain(integral + fark * 0.2, 0, 180);
          else integral = 0;
          pwm = constrain((int)(fark * 15 + integral), 0, MAKS_PWM);
          if (sicaklik > hedef + 3) pwm = 0;
        }
        if (hedef > 0 && fark > 10) {
          if (millis() - kontrolZamani > 40000UL) {
            if (sicaklik - kontrolSicaklik < 2) {
              hataVer("HATA: ISINMIYOR");
              pwm = 0;
            }
            kontrolSicaklik = sicaklik;
            kontrolZamani = millis();
          }
        } else {
          kontrolSicaklik = sicaklik;
          kontrolZamani = millis();
        }
      }
    }
  }
  analogWrite(ISITICI_PIN, pwm);
  if (!veriAliniyor && millis() >= ipBitis) ekranGuncelle();
}

void hedefAyarla(int yeni) {
  if (hataMesaj) return;
  if (yeni != 0 && (yeni < MIN_HEDEF || yeni > MAKS_HEDEF)) return;
  if (yeni == hedef) return;
  hedef = yeni;
  integral = 0;
  ulasildi = false;
  asiriSayac = 0;
  enDusuk = sicaklik;
  kontrolSicaklik = sicaklik;
  kontrolZamani = millis();
  analogWrite(ISITICI_PIN, 0);
}

// ---------- ESP-01S ----------
int okuByte() {             // 1 sn icinde veri gelmezse -1
  unsigned long t = millis();
  while (millis() - t < 1000) {
    if (esp.available()) return esp.read();
    gorev();
  }
  return -1;
}

bool bekle(const char *aranan, unsigned long sure) {
  unsigned long t = millis();
  byte i = 0;
  while (millis() - t < sure) {
    if (!esp.available()) { gorev(); continue; }
    char c = esp.read();
    if (c == aranan[i]) i++;
    else i = (c == aranan[0]) ? 1 : 0;
    if (aranan[i] == '\0') return true;
  }
  return false;
}

bool komut(const __FlashStringHelper *cmd) {
  esp.println(cmd);
  bool ok = bekle("OK", 3000);
  Serial.print(cmd);
  Serial.println(ok ? F(" -> OK") : F(" -> HATA"));
  return ok;
}

bool atDene() {
  for (byte i = 0; i < 3; i++) {
    while (esp.available()) esp.read();
    esp.println(F("AT"));
    if (bekle("OK", 500)) return true;
  }
  return false;
}

bool espBaslat() {
  esp.begin(9600);
  if (atDene()) return true;
  esp.begin(115200);        // modulu gecici olarak 9600'e al
  esp.println(F("AT+UART_CUR=9600,8,1,0,0"));
  delay(500);
  esp.begin(9600);
  return atDene();
}

void kapat(int kanal) {
  esp.print(F("AT+CIPCLOSE="));
  esp.println(kanal);
  bekle("OK", 1000);
}

bool wifiBaglan() {
  esp.print(F("AT+CWJAP=\""));
  esp.print(WIFI_ADI);
  esp.print(F("\",\""));
  esp.print(WIFI_SIFRE);
  esp.println(F("\""));
  bool ok = bekle("OK", 20000);
  Serial.println(ok ? F("Wi-Fi OK") : F("Wi-Fi HATA"));
  return ok;
}

// ESP'nin Wi-Fi agindaki IP adresini okur
void ipOku(char *ip) {
  char tmp[16];
  byte n = 0;
  strcpy(ip, "IP alinamadi");
  esp.println(F("AT+CIFSR"));
  if (bekle("STAIP,\"", 3000)) {
    int c;
    while (n < 15 && (c = okuByte()) >= 0 && c != '"') tmp[n++] = c;
    tmp[n] = '\0';
    if (n >= 7) strcpy(ip, tmp);
  }
  bekle("OK", 1000);
}

void thingspeakGonder() {
  if (sicaklik == -999) return;           // sensor arizasinda gonderme
  char t[10];
  dtostrf(sicaklik, 1, 1, t);
  char istek[170];
  snprintf(istek, sizeof(istek),
           "GET /update?api_key=%s&field1=%s&field2=%d HTTP/1.1\r\n"
           "Host: api.thingspeak.com\r\nConnection: close\r\n\r\n",
           TS_ANAHTAR, t, hedef);

  esp.println(F("AT+CIPSTART=4,\"TCP\",\"api.thingspeak.com\",80"));
  if (!bekle("OK", 5000)) {
    Serial.println(F("TS baglanti yok"));
    kapat(4);
    return;
  }
  esp.print(F("AT+CIPSEND=4,"));
  esp.println(strlen(istek));
  if (bekle(">", 3000)) {
    esp.print(istek);
    bool ok = bekle("SEND OK", 5000);
    Serial.println(ok ? F("TS gonderildi") : F("TS hata"));
    if (!bekle("CLOSED", 3000)) kapat(4);   // sunucu cevabini oku ve kapat
  } else {
    kapat(4);
  }
}

void sayfaGonder(int kanal) {
  char durum[80];
  if (hataMesaj) {
    snprintf(durum, sizeof(durum), "<p>%s - Arduino'yu resetle</p>", hataMesaj);
  } else {
    snprintf(durum, sizeof(durum), "<p>Sicaklik: %d C<br>Hedef: %d C</p>",
             (int)sicaklik, hedef);
  }
  int sabit = strlen_P(SAYFA);
  esp.print(F("AT+CIPSEND="));
  esp.print(kanal);
  esp.print(',');
  esp.println(sabit + (int)strlen(durum));
  if (bekle(">", 2000)) {
    for (int i = 0; i < sabit; i++) {
      esp.write(pgm_read_byte(SAYFA + i));
      gorev();
    }
    esp.print(durum);
    bekle("SEND OK", 3000);
  }
  kapat(kanal);
}

void istekIsle() {
  int kanal = okuByte() - '0';
  if (kanal < 0 || kanal > 4 || okuByte() != ',') return;

  int uzunluk = 0, c;
  while ((c = okuByte()) >= '0' && c <= '9') uzunluk = uzunluk * 10 + c - '0';
  if (c != ':') return;

  // Istegin tamamini oku, sadece ilk satiri sakla
  unsigned int n = 0;
  bool ilkSatir = true;
  while (uzunluk-- > 0) {
    c = okuByte();
    if (c < 0) break;
    if (c == '\r') ilkSatir = false;
    if (ilkSatir && n < sizeof(satir) - 1) satir[n++] = c;
  }
  satir[n] = '\0';
  veriAliniyor = false;
  Serial.println(satir);

  if (strncmp(satir, "GET /?t=", 8) == 0) {
    if (isdigit(satir[8])) hedefAyarla(atoi(satir + 8));
    sayfaGonder(kanal);
  } else if (strncmp(satir, "GET / ", 6) == 0) {
    sayfaGonder(kanal);
  } else {
    kapat(kanal);           // favicon vb.
  }
}

void setup() {
  pinMode(ISITICI_PIN, OUTPUT);
  digitalWrite(ISITICI_PIN, LOW);
  Serial.begin(9600);
  lcd.init();
  lcd.backlight();
  Wire.setWireTimeout(3000, true);
  satirYaz(0, "Wi-Fi Aciliyor");
  satirYaz(1, "Bekleyin...");
  delay(2000);

  veriAliniyor = true;      // kurulum sirasinda ekrani degistirme
  if (!espBaslat()) {
    satirYaz(0, "ESP cevap yok");
    satirYaz(1, "Baglanti/guc?");
    while (true) {}
  }

  bool ok = komut(F("ATE0"));
  ok &= komut(F("AT+CWMODE=3"));
  ok &= komut(F("AT+CWSAP=\"LCD_Kontrol\",\"12345678\",5,3"));
  wifiBagli = wifiBaglan();
  sonWifiDeneme = millis();
  ok &= komut(F("AT+CIPMUX=1"));
  ok &= komut(F("AT+CIPSERVER=1,80"));
  komut(F("AT+CIPSTO=10"));

  if (!ok) {
    satirYaz(0, "Kurulum hatasi");
    satirYaz(1, "Seri ekrana bak");
  } else if (!wifiBagli) {
    satirYaz(0, "Internet: YOK");
    satirYaz(1, "AP:192.168.4.1");
  } else {
    char ip[16];
    ipOku(ip);
    Serial.print(F("IP: "));
    Serial.println(ip);
    satirYaz(0, "IP adresi:");
    satirYaz(1, ip);
  }
  ipBitis = millis() + 30000UL;   // IP 30 sn ekranda kalir, sayfa bu sirada da calisir
  veriAliniyor = false;
  wdt_enable(WDTO_2S);
}

void loop() {
  gorev();
  if (!esp.available()) {
    if (wifiBagli && millis() - sonGonderim >= GONDERIM_ARALIGI) {
      sonGonderim = millis();
      veriAliniyor = true;
      thingspeakGonder();
      veriAliniyor = false;
    } else if (!wifiBagli && millis() - sonWifiDeneme >= 60000UL) {
      sonWifiDeneme = millis();
      veriAliniyor = true;
      wifiBagli = wifiBaglan();
      veriAliniyor = false;
    }
  }
  if (!esp.available()) return;
  veriAliniyor = true;
  if (bekle("+IPD,", 200)) istekIsle();
  veriAliniyor = false;
}