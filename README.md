# Tugas 12 - Praktikum IoT

Dashboard Smart Home ESP32 dengan MQTT dan simulasi Wokwi.

## Deploy ke Vercel

1. Import repository ini di Vercel.
2. Pilih framework preset **Other**.
3. Kosongkan build command dan output directory.
4. Deploy.

Halaman utama tersedia di `index.html`.

## MQTT

Dashboard memakai broker publik HiveMQ melalui WebSocket:

- WebSocket: `wss://broker.hivemq.com:8884/mqtt`
- Topic firmware: sesuai konfigurasi di `sketch.ino`

Jalankan `sketch.ino` di Wokwi/ESP32 dan pastikan jaringan serta broker MQTT dapat diakses oleh firmware maupun browser.
