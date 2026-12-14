# Vending Machine Makanan 2x2

Simulasi mesin vending makanan berbasis **Arduino Uno** dan **Wokwi custom chip**. Mesin menyediakan empat slot (`11`, `12`, `21`, dan `22`) yang masing-masing memiliki harga, stok, dan jenis makanan sendiri.

Proyek ini membagi tanggung jawab sebagai berikut:

- **Custom chip** mengelola kredit, harga, stok, pilihan slot, motor spiral, sensor produk, dan tampilan mesin.
- **Arduino Uno** memantau sinyal sensor `DROP` dan `TAKE`, menghitung jumlah penjualan, serta menampilkan status melalui Serial Monitor.

## Daftar Isi

- [Fitur](#fitur)
- [Tampilan dan Komponen](#tampilan-dan-komponen)
- [Rangkaian dan Pin](#rangkaian-dan-pin)
- [Cara Menggunakan](#cara-menggunakan)
- [Alur Transaksi](#alur-transaksi)
- [Pengaturan Atribut](#pengaturan-atribut)
- [Serial Monitor](#serial-monitor)
- [Struktur Proyek](#struktur-proyek)
- [Menjalankan dan Build](#menjalankan-dan-build)
- [Kustomisasi](#kustomisasi)
- [Perilaku Simulasi](#perilaku-simulasi)
- [Troubleshooting](#troubleshooting)

## Fitur

- Empat slot dalam susunan 2 baris x 2 kolom.
- Harga dan stok berbeda untuk setiap slot.
- Penerimaan koin melalui tombol atau slider.
- Pengembalian uang dengan mengatur slider uang ke `0`.
- Validasi stok dan kecukupan kredit.
- Animasi motor spiral saat pembelian.
- Sensor jatuh produk dan sensor laci pengambilan.
- Tampilan LCD pada custom chip untuk status transaksi.
- Pemantauan penjualan dari Arduino Uno melalui Serial Monitor.
- Mendukung pengisian ulang stok dan pengambilan produk.

## Tampilan dan Komponen

| Komponen | Fungsi |
|---|---|
| Slot `11` | Produk baris atas, kolom kiri |
| Slot `12` | Produk baris atas, kolom kanan |
| Slot `21` | Produk baris bawah, kolom kiri |
| Slot `22` | Produk baris bawah, kolom kanan |
| Tombol `KOIN` | Menambahkan nilai koin ke kredit |
| Tombol `11`, `12`, `21`, `22` | Memilih slot produk |
| LCD/status | Menampilkan kredit, status motor, produk di laci, atau pesan kesalahan |
| Laci | Menampung satu jenis produk hasil pembelian terakhir |

Slot mendukung empat jenis produk:

| Nilai | Produk |
|---:|---|
| `0` | Keripik |
| `1` | Biskuit |
| `2` | Cokelat |
| `3` | Mi cup |

## Rangkaian dan Pin

Tampilan rangkaian tersedia di `diagram.json`. Konfigurasi PlatformIO menggunakan Arduino Uno dan baud rate `9600`.

### Pin Arduino

| Pin Uno | Nama sinyal | Arah | Fungsi |
|---|---|---|---|
| `12` | `DROP` | Custom chip -> Arduino | HIGH sekitar 300 ms saat produk jatuh ke laci |
| `13` | `TAKE` | Custom chip -> Arduino | HIGH selama produk masih ada di laci |
| `GND` | Ground | Bersama | Ground bersama untuk tombol |

### Pin custom chip

| Pin | Tipe | Arah | Fungsi |
|---|---|---|---|
| `SEL11` | Aktif-rendah | Tombol -> chip | Memilih slot `11` |
| `SEL12` | Aktif-rendah | Tombol -> chip | Memilih slot `12` |
| `SEL21` | Aktif-rendah | Tombol -> chip | Memilih slot `21` |
| `SEL22` | Aktif-rendah | Tombol -> chip | Memilih slot `22` |
| `COIN` | Aktif-rendah | Tombol -> chip | Menambahkan satu nilai koin |
| `MOT11` | HIGH aktif | Arduino -> chip | Memutar motor spiral slot `11` secara manual |
| `MOT12` | HIGH aktif | Arduino -> chip | Memutar motor spiral slot `12` secara manual |
| `MOT21` | HIGH aktif | Arduino -> chip | Memutar motor spiral slot `21` secara manual |
| `MOT22` | HIGH aktif | Arduino -> chip | Memutar motor spiral slot `22` secara manual |
| `DROP` | HIGH aktif | Chip -> Arduino | Memberi pulsa saat produk keluar |
| `TAKE` | HIGH aktif | Chip -> Arduino | Menandakan produk masih berada di laci |

Tombol input custom chip menggunakan pull-up internal dan dianggap ditekan saat menerima tepi turun (HIGH -> LOW).

## Cara Menggunakan

Ada dua cara untuk melakukan transaksi:

### Menggunakan tombol fisik

1. Tekan tombol `KOIN` untuk menambah kredit sesuai nilai `coinValue`.
2. Tekan tombol `11`, `12`, `21`, atau `22` untuk memilih slot.
3. Jika kredit mencukupi dan stok tersedia, motor akan berputar satu putaran.
4. Produk jatuh ke laci dan sinyal `DROP` aktif sebentar.
5. Geser slider `Ambil produk dari laci` atau lakukan pengambilan untuk mengosongkan laci.

### Menggunakan control chip

1. Geser slider **Masukkan uang** ke kanan untuk menambahkan kredit.
2. Geser slider **Pilih slot**:
   - `1` = slot `11`
   - `2` = slot `12`
   - `3` = slot `21`
   - `4` = slot `22`
3. Kembalikan slider **Pilih slot** ke `0` sebelum memilih slot berikutnya.
4. Geser slider **Ambil produk dari laci** untuk mengosongkan laci.
5. Geser slider **Isi ulang stok** untuk mengembalikan stok ke stok awal.

Untuk mengembalikan seluruh kredit yang belum terpakai, geser slider **Masukkan uang** kembali ke `0`.

## Alur Transaksi

1. Sistem memeriksa apakah transaksi sebelumnya masih diproses.
2. Sistem memeriksa stok slot.
3. Sistem memeriksa apakah kredit lebih besar atau sama dengan harga slot.
4. Jika gagal:
   - Kredit kurang: mesin menampilkan kekurangan uang.
   - Stok habis: mesin menampilkan status habis.
5. Jika berhasil:
   - Kredit dikurangi dengan harga slot.
   - Motor slot berputar selama `spinMs`.
   - Stok dikurangi satu.
   - Produk dimasukkan ke laci.
   - Sinyal `DROP` diberi HIGH selama 300 ms.
6. Sinyal `TAKE` tetap HIGH sampai produk diambil.

## Pengaturan Atribut

Atribut dapat dikonfigurasi pada bagian `attrs` dari custom chip di `diagram.json`.

| Atribut | Default | Rentang | Keterangan |
|---|---:|---:|---|
| `stock11` | `4` | `0-8` | Stok awal slot `11` |
| `stock12` | `4` | `0-8` | Stok awal slot `12` |
| `stock21` | `4` | `0-8` | Stok awal slot `21` |
| `stock22` | `4` | `0-8` | Stok awal slot `22` |
| `price11` | `3000` | `0-99999` | Harga slot `11` dalam rupiah |
| `price12` | `4000` | `0-99999` | Harga slot `12` dalam rupiah |
| `price21` | `5000` | `0-99999` | Harga slot `21` dalam rupiah |
| `price22` | `6000` | `0-99999` | Harga slot `22` dalam rupiah |
| `item11` | `0` | `0-3` | Jenis produk slot `11` |
| `item12` | `1` | `0-3` | Jenis produk slot `12` |
| `item21` | `2` | `0-3` | Jenis produk slot `21` |
| `item22` | `3` | `0-3` | Jenis produk slot `22` |
| `coinValue` | `1000` | `-` | Nilai setiap pulsa tombol `COIN` |
| `spinMs` | `1200` | minimal `200` | Lama satu putaran motor |

Contoh penambahan atribut pada custom chip:

```json
{
  "type": "chip-vending",
  "id": "chip1",
  "attrs": {
    "price11": "2500",
    "price12": "3500",
    "stock11": "6",
    "coinValue": "1000",
    "spinMs": "1200"
  }
}
```

## Serial Monitor

Konfigurasi serial Arduino adalah `9600 baud`.

Pesan yang ditampilkan:

```text
Monitor vending siap. Masukkan uang lalu pilih slot.
Produk keluar. Total terjual: 1
Ada produk di laci.
Produk sudah diambil.
```

Arduino menghitung jumlah transaksi saat sinyal `DROP` berubah dari LOW ke HIGH. Kounter `terjual` bersifat sementara dan akan kembali ke `0` saat firmware atau simulasi di-reset.

## Struktur Proyek

```text
.
├── diagram.json             # Rangkaian Wokwi dan bagian-bagian proyek
├── platformio.ini           # Konfigurasi PlatformIO Arduino Uno
├── wokwi.toml               # Mapping firmware dan custom chip untuk Wokwi
├── wokwi-project.txt        # URL proyek Wokwi
├── vending.chip.json        # Metadata pin dan control custom chip
├── vending.chip.wasm        # Binary custom chip yang dijalankan Wokwi
├── src/
│   ├── main.cpp             # Firmware Arduino untuk pemantauan sensor
│   ├── vending.chip.c       # Sumber custom chip
│   └── wokwi-api.h          # API custom chip Wokwi
├── include/                 # Direktori header project
├── lib/                     # Direktori library project
└── test/                    # Direktori unit test
```

## Menjalankan dan Build

### Prasyarat

- PlatformIO Core atau PlatformIO IDE/VS Code.
- Wokwi for VS Code atau akses ke simulator Wokwi.
- Firmware Arduino Uno.

### Build firmware Arduino

```bash
pio run
```

Hasil build berada di:

```text
.pio/build/uno/firmware.hex
.pio/build/uno/firmware.elf
```

PlatformIO juga dapat menyalin ulang firmware ke simulator melalui konfigurasi `wokwi.toml`.

### Jalankan simulasi

1. Buka proyek ini di VS Code.
2. Pastikan ekstensi Wokwi terpasang.
3. Jalankan simulasi dari `diagram.json`.
4. Buka Serial Monitor untuk melihat pesan Arduino.

Proyek Wokwi online yang terkait dapat dibuka melalui URL pada `wokwi-project.txt`.

### Build clean

```bash
pio run --target clean
pio run
```

## Kustomisasi

### Mengubah harga dan stok

Edit atribut `price*` dan `stock*` pada custom chip di `diagram.json`, lalu restart atau reset simulasi.

### Mengubah jenis produk

Edit atribut `item11` sampai `item22`. Nilai yang diterima adalah `0`, `1`, `2`, atau `3`.

### Mengubah kecepatan motor

Edit atribut `spinMs`. Nilai di bawah `200 ms` akan dibatasi menjadi `200 ms` oleh logika chip.

### Mengubah nilai koin

Edit atribut `coinValue`. Tekanan pada tombol `KOIN` menambahkan nilai tersebut ke kredit.

### Mengubah firmware Arduino

Edit `src/main.cpp` untuk menambah perilaku monitor, misalnya:

- menyimpan jumlah transaksi;
- mengirim status ke sensor atau layar lain;
- menambahkan protokol serial;
- menambah debounce atau penyaringan sinyal.

## Perilaku Simulasi

- Kredit maksimum dibatasi `99999` rupiah.
- Stok maksimum tiap slot adalah `8`.
- Kredit hanya bisa digunakan untuk satu pembelian pada satu waktu.
- Pembelian dibatalkan secara logis jika slot kosong atau kredit kurang.
- Jika motor mulai berputar tetapi stok berubah menjadi kosong, kredit pembelian dikembalikan.
- Setelah motor berputar satu kali, kredit yang sudah dipotong hanya menghasilkan satu produk.
- Slider restock mengembalikan semua slot ke stok awal.
- Ambil produk mengosongkan laci.
- Sensor `DROP` berkedip HIGH selama 300 ms.
- Sensor `TAKE` tetap HIGH sampai laci dikosongkan.

## Troubleshooting

### Tombol tidak memulai pembelian

- Pastikan kredit sudah cukup.
- Pastikan stok slot tidak bernilai `0`.
- Tunggu pembelian sebelumnya selesai diproses.
- Jika menggunakan slider, kembalikan slider ke `0` sebelum memilih slot lain.

### Serial Monitor kosong

- Pastikan baud rate Serial Monitor adalah `9600`.
- Pastikan simulasi sudah dijalankan atau di-reset.
- Pastikan firmware Uno berhasil terbuild dan dipilih oleh `wokwi.toml`.

### Produk tidak muncul

- Periksa atribut `stock*` pada slot yang dipilih.
- Pastikan motor tidak sedang memproses pembelian lain.
- Pastikan slider atau tombol memilih slot yang benar.

### Kredit tidak bertambah

- Tombol `COIN` menambah nilai `coinValue`.
- Jika menggunakan slider, geser slider ke nilai yang lebih besar untuk menambah selisihnya.
- Geser ke `0` untuk melakukan pengembalian dan mengosongkan kredit.

### Stok tidak kembali

- Geser slider **Isi ulang stok** lalu pastikan slider berubah nilainya.
- Slider mengembalikan stok ke nilai awal dari atribut `stock11` sampai `stock22`.

## Lisensi

Tambahkan lisensi proyek jika repository akan dipublikasikan atau digunakan secara luas.
