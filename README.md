# Alarm Suhu Kulkas — ESP32 + DS18B20 + OLED

Kulkas tidak dingin diam-diam itu yang berbahaya: makanan bisa
berjam-jam hangat sebelum ketahuan. Alat ini memantau suhu ruang
kulkas terus-menerus dan membunyikan alarm sebelum makanan basi.

Video YouTube (Short): https://youtube.com/shorts/uASBNj57pkk
Video tutorial lengkap: https://www.youtube.com/watch?v=gNvYdiyHAfA
Channel: Sagalana — https://www.youtube.com/@sagalana8347

## Cara kerja

Probe DS18B20 waterproof diselipkan di dalam ruang kulkas, kabelnya
keluar lewat celah karet pintu. ESP32 membaca suhu tiap 5 detik dan
menampilkannya besar-besar di OLED.

Alarm TIDAK langsung bunyi begitu suhu naik. Suhu harus di atas
**7 derajat Celsius bertahan 10 menit** dulu, supaya alarm tidak
palsu saat pintu dibuka atau makanan hangat baru dimasukkan. Kalau
sudah alarm, buzzer berbunyi berpola, LED merah berkedip, dan OLED
menulis statusnya. Tombol mendiamkan bunyi selama **30 menit**
(LED tetap berkedip). Alarm berhenti sendiri bila suhu turun di
bawah **5 derajat Celsius** — hysteresis ini mencegah bunyi-mati
berulang di sekitar ambang.

Patokan jujurnya: ruang kulkas ideal sekitar 1–4 derajat Celsius.
Makanan yang mudah rusak dan berjam-jam berada di atas kisaran
4–5 derajat berisiko membusuk, jadi alarm ini memberi peringatan
dini, bukan vonis makanan pasti basi.

**Batas jujur:** alat ini hanya memantau suhu. Ia tidak memperbaiki
kulkas, tidak menyentuh listrik PLN, kompresor, atau freon — urusan
itu wilayah teknisi. Desain dan kode terverifikasi compile, belum
dites fisik sebagai satu alat jadi.

## Wiring

| Komponen | Sambungan |
|---|---|
| DS18B20 DATA | GPIO4, resistor pull-up 4,7k ohm ke 3V3 |
| DS18B20 VCC / GND | 3V3 / GND |
| OLED SSD1306 SDA / SCL | GPIO21 / GPIO22 (I2C, alamat 0x3C) |
| OLED VCC / GND | 3V3 / GND |
| Buzzer aktif + | 5V (pin VIN) |
| Buzzer aktif − | kolektor transistor NPN 2N2222 |
| Emitor 2N2222 | GND |
| Basis 2N2222 | GPIO27 lewat resistor 1k ohm |
| LED merah | GPIO26 lewat resistor 220 ohm, katoda ke GND |
| Tombol mute | GPIO32 ke GND (pull-up internal ESP32) |

Skema lengkap ada di `schematic.png`. Pin di skema sama persis
dengan pin di sketch.

## Konfigurasi

Semua ambang ada sebagai konstanta bernama di atas sketch
`AlarmSuhuKulkas/AlarmSuhuKulkas.ino`:

- `SUHU_ALARM_C` = 7,0 — ambang alarm
- `SUHU_AMAN_C` = 5,0 — alarm berhenti di bawah ini
- `TAHAN_ALARM_MS` = 10 menit — suhu harus bertahan di atas ambang
- `DIAM_MUTE_MS` = 30 menit — lama tombol mendiamkan buzzer
- `JEDA_BACA_MS` = 5 detik — jeda pembacaan suhu

Kalau probe tidak terbaca (kabel lepas), OLED menampilkan
"PROBE TIDAK TERBACA" dan alarm suhu tidak dibunyikan, supaya
tidak disangka kulkasnya yang bermasalah.

## Library

ZIP library yang dipakai ada di folder `libraries/`:
OneWire, DallasTemperature, Adafruit SSD1306, Adafruit GFX,
Adafruit BusIO. Pasang lewat Arduino IDE: Sketch → Include
Library → Add .ZIP Library.

## Verifikasi compile

arduino-cli 1.6.0, board ESP32 Dev Module, ESP32 core 4.0.0:
sketch **332.729 byte (25%)**, RAM global **24.856 byte (7%)**.
Compile bersih tanpa error.

## Lisensi

MIT — lihat `LICENSE`.
