# Auto Fire Pult
Katapel pemadam api otomatis: ESP32-CAM mendeteksi api -> ESP32 utama menembak -> status tampil di dashboard web.

## Struktur
- `firmware/firepult_main` — ESP32 utama (stepper + web + lapor ke dashboard)
- `firmware/firepult_cam` — ESP32-CAM (deteksi api + snapshot)
- `public/index.html` — dashboard
- `api/status.js` — backend Vercel (terima data ESP32)
- `local/server.py` — alternatif dashboard lokal tanpa cloud (`python local/server.py`)

## Firmware
Di tiap folder firmware: salin `secrets.example.h` jadi `secrets.h`, isi WiFi (dan `DASH_URL` untuk ESP32 utama).

## Deploy Vercel
1. Import repo ini di Vercel (tanpa framework, root = repo).
2. Storage -> tambahkan **Upstash Redis** dan hubungkan ke proyek (env diisi otomatis).
3. (Opsional) env `DASH_KEY` = kata sandi; samakan dengan `DASH_KEY` di `secrets.h`.
4. Isi `DASH_URL` = `https://<proyek>.vercel.app/api/status`, upload ulang ESP32 utama.

Catatan: kamera & tombol kontrol manual memakai HTTP ke IP lokal, jadi hanya berfungsi bila dashboard dibuka lewat HTTP lokal (`local/server.py`), bukan dari Vercel (HTTPS).
