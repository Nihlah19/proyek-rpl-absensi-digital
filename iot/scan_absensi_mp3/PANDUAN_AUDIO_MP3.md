# Panduan Penggunaan Modul Suara MP3 (DFPlayer Mini) pada Alat Absensi RFID

Berkas ini menjelaskan alur logika suara, skema perkabelan (*wiring*), serta tata letak berkas suara MP3 pada kartu MicroSD untuk alat absensi IoT berbasis ESP8266 NodeMCU di SMK NU Wargabinangun.

---

## 1. Alur Logika Respon Suara MP3

Alat absensi diprogram untuk mengenali 3 skenario nyata:

```
[KARTU DITEMPELKAN]
       │
       ▼
 ┌───────────────┐        TIDAK TERDAFTAR (HTTP 404)
 │  Cek di Basis ├─────────────────────────────────────────► 🎵 Putar: 0003.mp3
 │     Data      │                                            Layar: "Tdk Terdaftar"
 └───────┬───────┘
         │
         │ TERDAFTAR SEBAGAI "SI A"
         ▼
 ┌───────────────┐        BELUM ABSEN HARI INI (HTTP 200, check_in)
 │ Riwayat Absen ├─────────────────────────────────────────► 🎵 Putar: 0001.mp3
 │   Hari Ini?   │                                            Layar: "Nama Si A" & "Tercatat Masuk"
 └───────┬───────┘
         │
         │ SUDAH ABSEN MASUK SEBELUMNYA (code: early_leave / HTTP 409)
         ▼
 🎵 Putar: 0002.mp3
 Layar: "Nama Si A" & "Sudah Absen!"
 ("Pemberitahuan bahwa Anda sudah absen masuk hari ini, tidak perlu scan ulang")
```

---

## 2. Struktur Folder & Berkas Suara pada MicroSD Card

Pastikan kartu MicroSD diformat dengan sistem berkas **FAT32** (bukan exFAT/NTFS). 

Buat folder bernama **`mp3absensi`** di dalam MicroSD dan masukkan berkas audio berikut:

```text
MicroSD (Root)
│
└── 📁 mp3absensi/
    ├── 🎵 0001.mp3   --> "Hadir Berhasil" / "Presensi Masuk Anda Berhasil Dicatat"
    ├── 🎵 0002.mp3   --> "Anda Sudah Absen Hari Ini, Tidak Perlu Scan Ulang"
    └── 🎵 0003.mp3   --> "Kartu Belum Terdaftar, Silakan Hubungi Administrator"
```

> **Tips Kompatibilitas DFPlayer Mini:**  
> Beberapa varian chip kloningan DFPlayer Mini (seperti JL / GD32 / MH2024) lebih menyukai folder bernama angka (`01`) atau folder `MP3`.  
> Untuk menjamin kompatibilitas 100% pada semua varian modul, buat salinan folder tersebut sehingga di dalam MicroSD terdapat:
> 1. Folder `mp3absensi/` berisi `0001.mp3`, `0002.mp3`, `0003.mp3`
> 2. Folder `01/` berisi `001.mp3`, `002.mp3`, `003.mp3` (atau `0001.mp3` s/d `0003.mp3`)
> 3. Folder `MP3/` berisi `0001.mp3`, `0002.mp3`, `0003.mp3`

---

## 3. Skema Perkabelan Hardware (Wiring Pin ESP8266 NodeMCU)

### A. DFPlayer Mini ke ESP8266 NodeMCU
| Pin DFPlayer Mini | Pin ESP8266 NodeMCU | Keterangan |
| :--- | :--- | :--- |
| **VCC** | **VU (5V)** | Disarankan catu daya 5V yang stabil / adaptor eksternal |
| **GND** | **GND** | Ground bersama (*common ground*) |
| **RX** | **D8 (GPIO15)** | **Wajib pasang Resistor 1K Ohm** antara D8 dan pin RX DFPlayer untuk meredam noise |
| **TX** | **D0 (GPIO16)** | Terhubung langsung ke pin D0 (SoftwareSerial RX) |
| **SPK_1** | Pin Positif Speaker | Ke Speaker 3 Watt (4Ω - 8Ω) |
| **SPK_2** | Pin Negatif Speaker | Ke Speaker 3 Watt (4Ω - 8Ω) |

---

### B. RFID Reader RC522 ke ESP8266 (SPI Bus)
| Pin MFRC522 | Pin ESP8266 | Keterangan |
| :--- | :--- | :--- |
| **3.3V** | **3V3** | **PERHATIAN: Jangan hubungkan ke 5V!** |
| **RST** | **D3 (GPIO0)** | Reset Pin |
| **GND** | **GND** | Ground |
| **MISO** | **D6 (GPIO12)** | SPI MISO |
| **MOSI** | **D7 (GPIO13)** | SPI MOSI |
| **SCK** | **D5 (GPIO14)** | SPI Clock |
| **SDA (SS)** | **D4 (GPIO2)** | Slave Select |

---

### C. Layar LCD 16x2 I2C ke ESP8266
| Pin LCD I2C | Pin ESP8266 | Keterangan |
| :--- | :--- | :--- |
| **VCC** | **VU / 5V** | Catu daya modul I2C |
| **GND** | **GND** | Ground |
| **SDA** | **D2 (GPIO4)** | I2C Data |
| **SCL** | **D1 (GPIO5)** | I2C Clock |

---

## 4. Library Arduino yang Dibutuhkan

Buka **Arduino IDE** -> Menu **Sketch** -> **Include Library** -> **Manage Libraries...**, lalu cari dan instal:
1. **`DFRobotDFPlayerMini`** oleh *DFRobot*
2. **`MFRC522`** oleh *GithubCommunity*
3. **`LiquidCrystal_I2C`** oleh *Frank de Brabander* / *Marco Schwartz*
4. **`ESP8266 Board Package`** (sudah terinstal jika menggunakan board ESP8266)

---

## 5. Pengujian & Diagnostik Suara melalui Serial Monitor

Anda dapat menguji ketiga suara tanpa harus menempelkan kartu fisik RFID:
1. Buka **Serial Monitor** di Arduino IDE pada baud rate **`115200`**.
2. Masukkan perintah berikut:
   * Ketik **`TEST_AUDIO_1`** lalu tekan Enter $\rightarrow$ Menjalankan suara **`0001.mp3`** (Hadir Berhasil).
   * Ketik **`TEST_AUDIO_2`** lalu tekan Enter $\rightarrow$ Menjalankan suara **`0002.mp3`** (Sudah Absen, tidak perlu scan lagi).
   * Ketik **`TEST_AUDIO_3`** lalu tekan Enter $\rightarrow$ Menjalankan suara **`0003.mp3`** (Kartu Belum Didaftarkan).
   * Ketik **`HOST https://www.absensmknu.web.id`** lalu tekan Enter $\rightarrow$ Mengatur alamat host server hosting/HTTPS secara instan.
   * Ketik **`GET_INFO`** lalu tekan Enter $\rightarrow$ Menampilkan status modul suara (`"audio_mp3":"ready"`), host, dan URL heartbeat aktif.
