/*
 * Alarm Suhu Kulkas - ESP32 + DS18B20 + OLED + buzzer
 *
 * Video YouTube (Short): https://youtube.com/shorts/uASBNj57pkk
 * Video tutorial lengkap: https://www.youtube.com/watch?v=gNvYdiyHAfA
 * Channel: Sagalana - https://www.youtube.com/@sagalana8347
 * Repo: https://github.com/oerban70-cloud/alarm-suhu-kulkas-esp32
 *
 * Cara kerja:
 *   Probe DS18B20 waterproof ditaruh di dalam ruang kulkas, kabelnya
 *   lewat celah karet pintu. Suhu dibaca tiap 5 detik. Bila suhu di
 *   atas 7 derajat Celsius bertahan 10 menit, buzzer berbunyi berpola,
 *   LED merah berkedip, dan OLED menampilkan suhu besar + status.
 *   Tunggu 10 menit itu penting supaya alarm tidak palsu saat pintu
 *   dibuka atau makanan hangat baru dimasukkan. Tombol mendiamkan
 *   bunyi selama 30 menit. Alarm berhenti sendiri bila suhu turun
 *   di bawah 5 derajat Celsius (hysteresis, supaya tidak bunyi-mati
 *   berulang di sekitar ambang).
 *
 * Patokan jujur: ruang kulkas ideal sekitar 1-4 derajat Celsius.
 * Makanan yang mudah rusak dan berjam-jam berada di atas kisaran
 * 4-5 derajat berisiko membusuk, jadi alarm ini memberi peringatan
 * dini. Alat ini hanya MEMANTAU suhu: tidak memperbaiki kulkas,
 * tidak menyentuh listrik PLN, kompresor, atau freon. Urusan itu
 * wilayah teknisi.
 *
 * Wiring:
 *   DS18B20 DATA  -> GPIO4, resistor pull-up 4,7k ohm ke 3V3
 *   DS18B20 VCC   -> 3V3, GND -> GND
 *   OLED SDA      -> GPIO21, SCL -> GPIO22, VCC 3V3, GND GND
 *   Buzzer aktif+ -> 5V (VIN), buzzer- -> kolektor 2N2222,
 *                    emitor 2N2222 -> GND,
 *                    basis 2N2222 -> resistor 1k ohm -> GPIO27
 *   LED merah     -> GPIO26 lewat resistor 220 ohm, katoda GND
 *   Tombol mute   -> GPIO32 ke GND (pull-up internal ESP32)
 *
 * Library: OneWire, DallasTemperature, Adafruit SSD1306,
 * Adafruit GFX, Adafruit BusIO (ZIP ada di folder libraries/).
 * Desain dan kode terverifikasi compile, belum dites fisik
 * sebagai satu alat jadi.
 */

#include <Wire.h>
#include <OneWire.h>
#include <DallasTemperature.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>

// ---------------- Konfigurasi pin ----------------
constexpr uint8_t PIN_SENSOR_SUHU = 4;    // DS18B20 DATA (OneWire)
constexpr uint8_t PIN_OLED_SDA = 21;      // OLED SDA (I2C)
constexpr uint8_t PIN_OLED_SCL = 22;      // OLED SCL (I2C)
constexpr uint8_t PIN_BUZZER = 27;        // basis 2N2222 lewat 1k
constexpr uint8_t PIN_LED_ALARM = 26;     // LED merah lewat 220 ohm
constexpr uint8_t PIN_TOMBOL_MUTE = 32;   // tombol ke GND

// ---------------- Konfigurasi ambang ----------------
// Ruang kulkas ideal 1-4 C. Alarm di atas 7 C yang bertahan,
// berhenti di bawah 5 C (hysteresis 2 derajat).
constexpr float SUHU_ALARM_C = 7.0f;
constexpr float SUHU_AMAN_C = 5.0f;
constexpr unsigned long JEDA_BACA_MS = 5000UL;          // baca tiap 5 detik
constexpr unsigned long TAHAN_ALARM_MS = 10UL * 60UL * 1000UL;  // 10 menit
constexpr unsigned long DIAM_MUTE_MS = 30UL * 60UL * 1000UL;    // 30 menit

// Pola bunyi buzzer: bunyi 250 ms, diam 250 ms, bunyi 250 ms,
// lalu jeda panjang 2 detik, berulang selama alarm aktif.
constexpr unsigned long BUZZER_BUNYI_MS = 250UL;
constexpr unsigned long BUZZER_JEDA_MS = 2000UL;
constexpr unsigned long LED_KEDIP_MS = 500UL;
constexpr unsigned long DEBOUNCE_TOMBOL_MS = 50UL;

// DS18B20 mengembalikan -127 bila probe tidak terbaca.
constexpr float SUHU_TIDAK_TERBACA_C = -100.0f;

// ---------------- Objek perangkat ----------------
OneWire jalurOneWire(PIN_SENSOR_SUHU);
DallasTemperature sensorSuhu(&jalurOneWire);
Adafruit_SSD1306 oled(128, 64, &Wire, -1);

// ---------------- Keadaan alat ----------------
float suhuTerakhirC = 0.0f;
bool sensorTerbaca = false;
bool alarmAktif = false;
bool sedangMute = false;
unsigned long mulaiDiAtasAmbangMs = 0;  // 0 = tidak sedang di atas ambang
unsigned long muteSampaiMs = 0;
unsigned long bacaTerakhirMs = 0;
unsigned long polaMulaiMs = 0;
bool tombolTerakhir = HIGH;
unsigned long tombolBerubahMs = 0;

// Membaca suhu probe; mengembalikan false bila probe tidak terbaca.
bool bacaSuhu(float &suhuC) {
  sensorSuhu.requestTemperatures();
  float hasil = sensorSuhu.getTempCByIndex(0);
  if (hasil <= SUHU_TIDAK_TERBACA_C) {
    return false;
  }
  suhuC = hasil;
  return true;
}

// Memperbarui keputusan alarm dari suhu terbaru.
// Alarm hanya menyala bila suhu di atas ambang bertahan penuh
// TAHAN_ALARM_MS; sekali turun ke ambang aman, alarm berhenti
// dan hitungan tahan direset.
void perbaruiAlarm(unsigned long sekarangMs) {
  if (!sensorTerbaca) {
    // Probe lepas: jangan bunyikan alarm suhu, tampilkan peringatan
    // di OLED saja supaya tidak disangka kulkas yang bermasalah.
    alarmAktif = false;
    mulaiDiAtasAmbangMs = 0;
    return;
  }
  if (suhuTerakhirC > SUHU_ALARM_C) {
    if (mulaiDiAtasAmbangMs == 0) {
      mulaiDiAtasAmbangMs = sekarangMs;
    } else if (sekarangMs - mulaiDiAtasAmbangMs >= TAHAN_ALARM_MS) {
      alarmAktif = true;
    }
  } else if (suhuTerakhirC < SUHU_AMAN_C) {
    alarmAktif = false;
    mulaiDiAtasAmbangMs = 0;
  }
  // Di antara 5 dan 7 C: keadaan dipertahankan (hysteresis).
}

// Tombol mute: satu tekan mendiamkan buzzer 30 menit.
// LED dan tulisan ALARM di OLED tetap jalan selama mute.
void periksaTombol(unsigned long sekarangMs) {
  bool keadaan = digitalRead(PIN_TOMBOL_MUTE);
  if (keadaan != tombolTerakhir) {
    tombolBerubahMs = sekarangMs;
    tombolTerakhir = keadaan;
  }
  if (keadaan == LOW && sekarangMs - tombolBerubahMs >= DEBOUNCE_TOMBOL_MS
      && !sedangMute) {
    sedangMute = true;
    muteSampaiMs = sekarangMs + DIAM_MUTE_MS;
    Serial.println("Tombol ditekan: buzzer diam 30 menit.");
  }
  if (sedangMute && (long)(sekarangMs - muteSampaiMs) >= 0) {
    sedangMute = false;
    Serial.println("Mute selesai, buzzer aktif lagi.");
  }
}

// Bunyi buzzer berpola dan kedip LED selama alarm aktif.
// Selama mute buzzer diam, LED tetap berkedip.
void jalankanAlarm(unsigned long sekarangMs) {
  if (!alarmAktif) {
    digitalWrite(PIN_BUZZER, LOW);
    digitalWrite(PIN_LED_ALARM, LOW);
    polaMulaiMs = sekarangMs;
    return;
  }
  unsigned long t = (sekarangMs - polaMulaiMs)
      % (BUZZER_BUNYI_MS * 3 + BUZZER_JEDA_MS);
  bool bunyi = (t < BUZZER_BUNYI_MS)
      || (t >= BUZZER_BUNYI_MS * 2 && t < BUZZER_BUNYI_MS * 3);
  digitalWrite(PIN_BUZZER, (bunyi && !sedangMute) ? HIGH : LOW);
  bool ledNyala = ((sekarangMs / LED_KEDIP_MS) % 2) == 0;
  digitalWrite(PIN_LED_ALARM, ledNyala ? HIGH : LOW);
}

// Menampilkan suhu besar dan status di OLED.
void tampilkanOled() {
  oled.clearDisplay();
  oled.setTextColor(SSD1306_WHITE);
  oled.setTextSize(1);
  oled.setCursor(0, 0);
  oled.println("SUHU KULKAS");
  oled.setTextSize(3);
  oled.setCursor(0, 16);
  if (sensorTerbaca) {
    oled.print(suhuTerakhirC, 1);
    oled.print(" C");
  } else {
    oled.print("--.- C");
  }
  oled.setTextSize(1);
  oled.setCursor(0, 48);
  if (!sensorTerbaca) {
    oled.println("PROBE TIDAK TERBACA");
  } else if (alarmAktif && sedangMute) {
    oled.println("ALARM - BUZZER DIAM");
  } else if (alarmAktif) {
    oled.println("ALARM! KULKAS HANGAT");
  } else if (mulaiDiAtasAmbangMs != 0) {
    oled.println("Hangat, menunggu...");
  } else {
    oled.println("Aman, dingin normal");
  }
  oled.display();
}

void setup() {
  Serial.begin(115200);
  pinMode(PIN_BUZZER, OUTPUT);
  pinMode(PIN_LED_ALARM, OUTPUT);
  pinMode(PIN_TOMBOL_MUTE, INPUT_PULLUP);
  digitalWrite(PIN_BUZZER, LOW);
  digitalWrite(PIN_LED_ALARM, LOW);

  Wire.begin(PIN_OLED_SDA, PIN_OLED_SCL);
  if (!oled.begin(SSD1306_SWITCHCAPVCC, 0x3C)) {
    Serial.println("OLED tidak ditemukan di alamat 0x3C.");
  }
  sensorSuhu.begin();
  Serial.println("Alarm suhu kulkas siap.");
  Serial.println("Alarm bila di atas 7 C bertahan 10 menit.");
}

void loop() {
  unsigned long sekarangMs = millis();
  periksaTombol(sekarangMs);

  if (sekarangMs - bacaTerakhirMs >= JEDA_BACA_MS || bacaTerakhirMs == 0) {
    bacaTerakhirMs = sekarangMs;
    sensorTerbaca = bacaSuhu(suhuTerakhirC);
    perbaruiAlarm(sekarangMs);
    tampilkanOled();
    if (sensorTerbaca) {
      Serial.print("Suhu kulkas: ");
      Serial.print(suhuTerakhirC, 1);
      Serial.print(" C");
      Serial.println(alarmAktif ? "  [ALARM]" : "");
    } else {
      Serial.println("Probe DS18B20 tidak terbaca, periksa kabel.");
    }
  }

  jalankanAlarm(sekarangMs);
  delay(10);
}
