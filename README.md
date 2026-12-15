# Laporan Tugas Final Sistem Tertanam: Node Sensor Level Air Tandon Hemat Energi

## Identitas Kelompok

| Nama                        | NRP          |
| --------------------------- | ------------ |
| Muhammad Syaiful Kalam      | `5024241093` |
| Samuel Hideaki Tangke Arung | `5024241062` |

- **Mata Kuliah**: Sistem Tertanam
- **Topik**: Node Sensor Level Air Tandon
- **Platform**: ESP32-S3 N16R8, Arduino-ESP32 Core 3.1.3 (PlatformIO)

---

## Ringkasan Pengerjaan

Kami membangun node sensor pengukur ketinggian air tandon berbasis mikrokontroler ESP32-S3 N16R8 dan sensor ultrasonik US-100. Kami menguji perangkat pada gelas ukur setinggi 15 cm dengan jarak permukaan air penuh sebesar 2 cm di bawah sensor.

Firmware berjalan pada Arduino-ESP32 Core 3.1.3 (`pioarduino` 53.03.13) dengan frekuensi CPU kami turunkan ke 80 MHz untuk menekan konsumsi daya fase aktif. Pada tiap siklus, ESP32-S3 mengirim pulsa pemicu 10 µs ke pin `TRIG` dan mengukur lebar pulsa pantul `ECHO` menggunakan hardware timer `esp_timer_get_time()`. Sistem mengambil 5 ping per siklus, membuang bacaan di luar rentang 2 hingga 400 cm, lalu mengambil nilai median agar hasil tahan terhadap riak pantulan air.

Kami menggabungkan dua mode tidur pada node ini: Light-Sleep 60 ms di antara tiap ping dan Deep-Sleep 2 menit (120 detik) antar-siklus pengukuran. Sebelum chip masuk ke mode Deep-Sleep, kami mengunci pin `TRIG` pada kondisi `LOW` melalui `gpio_hold_en()` agar sensor tidak menerima pemicu palsu.

Untuk memantau hasil pembacaan sensor saat perangkat memakai baterai tanpa kabel USB, kami membuat fitur Wireless Serial Monitor melalui Wi-Fi SoftAP (`SSID: NodeLevelAir`, IP `192.168.4.1`). Pengguna dapat memantau log pengukuran lewat browser laptop dan berpindah di antara 3 mode operasi (`Realtime`, `Light-Sleep`, dan `Deep-Sleep`) melalui tombol fisik (`BOOT` / `RST`) maupun tombol di halaman web.

---

## Alasan Penerapan Light-Sleep dan Deep-Sleep

### Light-Sleep (60 ms Antar-Ping)

Sensor ultrasonik membutuhkan jeda minimal sekitar 60 ms di antara dua pengukuran berturut-turut agar sisa gema gelombang suara dari ping sebelumnya mereda. Memakai `esp_light_sleep_start()` menidurkan CPU selama 4 × 60 ms = 240 ms per siklus sembari menjaga isi RAM serta variabel loop tetap utuh. Program dapat meneruskan ping berikutnya dalam hitungan mikrodetik tanpa proses boot ulang.

### Deep-Sleep (2 Menit Antar-Siklus)

Ketinggian air tandon berubah lambat, sehingga pemantauan tiap 120 detik memadai untuk kebutuhan sistem. Selama jeda 120 detik tersebut, node tidak menjalankan komputasi maupun transmisi data. Fungsi `esp_deep_sleep_start()` mematikan CPU, SRAM utama, Wi-Fi, dan periferal selama lebih dari 99% durasi siklus, menyisakan RTC timer dan memori RTC (`g_mode` dan `g_siklus`) untuk membangunkan sistem kembali.

---

## Alat dan Bahan

| No  | Alat / Bahan            | Spesifikasi / Keterangan                                            | Jumlah           |
| --- | ----------------------- | ------------------------------------------------------------------- | ---------------- |
| 1   | Mikrokontroler          | ESP32-S3 N16R8                                                      | 1 unit           |
| 2   | Sensor Jarak Ultrasonik | US-100 (mode `TRIG`/`ECHO`, jumper belakang dicabut)                | 1 unit           |
| 3   | Baterai & Holder        | Li-ion 18650 3.7 V dalam holder 2S seri                             | 2 sel + 1 holder |
| 4   | Modul Step-Down         | LM2596 Buck Converter DC-DC disetel pada keluaran ~5.0 V            | 1 unit           |
| 5   | Breadboard & Kabel      | Breadboard 400 titik dan kabel jumper male-to-male / male-to-female | 1 set            |
| 6   | Wadah Uji               | Gelas tinggi 15 cm berisi air                                       | 1 unit           |
| 7   | Alat Ukur Arus          | Multimeter digital DT-9205A                                         | 1 unit           |
| 8   | Perangkat Pemantau      | Laptop dengan PlatformIO dan browser                                | 1 unit           |

---

## Konfigurasi Pin

| Komponen & Pin          | Pin ESP32-S3 N16R8 | Keterangan                                               |
| ----------------------- | ------------------ | -------------------------------------------------------- |
| US-100 `VCC`            | `3V3`              | Catu daya sensor 3.3 V                                   |
| US-100 `GND`            | `GND`              | Ground                                                   |
| US-100 `Trig / TX`      | `GPIO 4`           | Output pulsa pemicu 10 µs                                |
| US-100 `Echo / RX`      | `GPIO 5`           | Input pulsa gema 3.3 V (jumper UART dilepas)             |
| Step-Down `OUT+` (~5 V) | `5VIN`             | Input daya baterai 2S                                    |
| Step-Down `OUT-`        | `GND`              | Ground bersama                                           |
| Tombol `BOOT` (onboard) | `GPIO 0`           | Pindah mode: `Realtime` -> `Light-Sleep` -> `Deep-Sleep` |
| Tombol `RST` (onboard)  | `EN / RST`         | Reset perangkat kembali ke mode `Realtime`               |

---

## Hasil Pengujian Pembacaan Sensor

Kami menguji pembacaan sensor pada kondisi air statis di dalam gelas tinggi 15 cm menggunakan mode `REALTIME` (CPU 80 MHz) dan memantaunya lewat Wireless Serial Monitor (`http://192.168.4.1`). Berikut rekap pembacaan 4 siklus berurutan (Siklus #29 hingga #32):

| Siklus | Sampel Valid | Detail 5 Ping (cm)                                 | Median Jarak (cm) | Tinggi Air (cm) | Persentase (%) | Durasi Aktif (ms) | Jeda AP (ms) |
| ------ | ------------ | -------------------------------------------------- | ----------------- | --------------- | -------------- | ----------------- | ------------ |
| #29    | `5/5`        | `... , 3.02, 3.00` _(2 ping akhir terbaca di log)_ | `3.02`            | `11.98`         | `92.2%`        | `12.15`           | `266.31`     |
| #30    | `5/5`        | `3.02, 2.98, 3.05, 3.07, 3.07`                     | `3.05`            | `11.95`         | `91.9%`        | `12.15`           | `266.29`     |
| #31    | `5/5`        | `3.10, 3.02, 3.02, 3.02, 3.07`                     | `3.02`            | `11.98`         | `92.2%`        | `12.11`           | `265.32`     |
| #32    | `5/5`        | `3.07, 3.07, 3.02, 3.02, 3.07`                     | `3.07`            | `11.93`         | `91.8%`        | `12.11`           | `267.31`     |

Ringkasan pengolahan data pengukuran:

- **Tingkat keberhasilan pembacaan**: `20/20` ping (100% valid).
- **Rata-rata median jarak ke permukaan**: `3.04 cm` (rentang `3.02` sampai `3.07 cm`, variasi ±0.03 cm).
- **Rata-rata estimasi tinggi air**: `11.96 cm` (`92.0%` dari kapasitas ukur efektif `13.0 cm`).
- **Rata-rata durasi fase aktif pengukuran**: `12.13 ms` (`0.01213 s`).

---

## Hasil Pengukuran Arus Tiap Fase dan Estimasi Umur Baterai (2000 mAh)

Kami mengukur arus seri pada jalur `5VIN` memakai multimeter digital **DT-9205A** (skala `20 A DC`) saat node ditenagai baterai 2× 18650 melalui step-down ~5.0 V.

| Fase                           | Durasi per Siklus ($t$) | Arus Terukur ($I$)   | Muatan per Siklus ($I \times t$) |
| ------------------------------ | ----------------------- | -------------------- | -------------------------------- |
| Active (pengukuran & Wi-Fi AP) | `0.01213 s`             | `314 mA` (`0.314 A`) | `3.81 mA·s`                      |
| Light-Sleep (4 × 60 ms)        | `0.24000 s`             | `28 mA` (`0.028 A`)  | `6.72 mA·s`                      |
| Deep-Sleep                     | `120.00000 s`           | `17 mA` (`0.017 A`)  | `2040.00 mA·s`                   |
| **Total 1 Siklus**             | **`120.25213 s`**       |                      | **`2050.53 mA·s`**               |

Perhitungan arus rata-rata ($I_{\text{avg}}$) dan estimasi umur baterai acuan **2000 mAh**:

$$I_{\text{avg}} = \frac{(314 \times 0.01213) + (28 \times 0.24000) + (17 \times 120.00000)}{0.01213 + 0.24000 + 120.00000} = \frac{2050.53\text{ mA}\cdot\text{s}}{120.25213\text{ s}} \approx 17.05\text{ mA}$$

$$\text{Umur Baterai} = \frac{2000\text{ mAh}}{17.05\text{ mA}} \approx 117.3\text{ jam} \approx 4.89\text{ hari (4 hari 21 jam)}$$

### Analisis Efisiensi Daya

Mode Light-Sleep menurunkan arus dari `314 mA` ke `28 mA` (penghematan 91.1%), lalu mode Deep-Sleep menurunkannya ke `17 mA` (penghematan 94.6% dibanding fase aktif). Meskipun arusnya paling kecil, fase Deep-Sleep menyumbang 99.5% dari total muatan per siklus karena berlangsung selama 120 detik. Sisa arus `17 mA` tersebut berasal dari komponen pendukung pada papan DevKit (regulator LDO, chip USB-UART, dan LED power) serta modul US-100 yang tetap tersuplai 3.3 V. Pemutusan suplai sensor memakai MOSFET dan penggunaan modul ESP32-S3 tanpa rangkaian DevKit akan menekan arus tidur ke orde mikroampere.

---

## Cara Build, Upload, dan Monitoring Wireless

```bash
# Build firmware
pio run

# Upload ke ESP32-S3 (lepas kabel baterai sebelum mencolok USB)
pio run -t upload
```

Langkah memantau output lewat Wi-Fi setelah perangkat menyala dengan baterai:

1. Hubungkan laptop ke Wi-Fi **`NodeLevelAir`** (password: **`sakahebat93`**).
2. Buka **`http://192.168.4.1`** di browser untuk melihat log sensor dan menguji tombol mode **`Realtime`**, **`Light-Sleep`**, serta **`Deep-Sleep`**.

---

## Lampiran Dokumentasi

Berikut kami lampirkan video demo: [Drive Video Demo](https://drive.google.com/file/d/1csQVXkHqoI8CkI8OafDyi7Pi9LYRrJJF/view?usp=drivesdk)

![Dokumentasi Rangkaian Node Sensor Level Air Tandon](docs/rangkaian.jpg)

Rangkaian fisik node sensor saat pengujian: baterai 2× 18650 seri masuk ke modul step-down 5 V, lalu menyuplai papan ESP32-S3 N16R8 di breadboard serta sensor ultrasonik US-100 yang diletakkan di bibir gelas ukur berisi air.
