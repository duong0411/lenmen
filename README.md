# LenMen

App Flutter giám sát **pH · độ ẩm · nhiệt độ · đèn** ESP32 (chip `888`).

## Chạy

```bash
flutter pub get
flutter run
```

## MQTT

- Broker: `wss://mqtt.duynguyen.io.vn/mqtt`
- Chip mặc định: `888`

## AUTO / MANUAL

| Chế độ | Hành vi |
|--------|---------|
| **AUTO** | T &lt; 26°C → bật đèn; T ≥ 32°C → tắt; 26–32°C giữ nguyên |
| **MANUAL** | Bật/tắt đèn từ app |

## Firmware

`firmware/LenMen_ESP32/` — OLED 1.3" **SH1106**, SDA=21, SCL=22.

## Build CI

Push `main` → GitHub Actions build **APK + IPA** và tạo Release.
