# Changelog

## 0.1.0 — первый публичный MVP

### Работает
* Портативный Windows-бинарник (x64, static CRT, без DLL и установки).
* Автодетект устройств: Media Foundation (UVC) + DirectShow (EasyCap) + RTL-SDR
  (SetupAPI), горячее подключение, переключение источника на лету (Tab).
* Живое видео: D3D11, очередь 1–8 кадров с выбрасыванием старых кадров,
  fullscreen (F11), always-on-top, Side-by-Side (VR), зеркало, поворот.
* Форматы: YUY2, UYVY, NV12, I420, YV12, RGB24, RGB32, MJPEG (WIC).
* Переключение PAL/NTSC/SECAM через `IAMAnalogVideoDecoder` (DirectShow-путь)
  с честной подсказкой, если граббер этого не умеет.
* Запись MP4 (H.264 + AAC) через Media Foundation SinkWriter, аппаратный
  кодировщик при наличии; выбор папки без админ-прав; WASAPI-звук.
* OSD: разрешение, FPS, стандарт, уровень сигнала, индикатор записи.
* Скриншоты PNG (F12), горячие клавиши, лог `fpv-analog-receiver.log`,
  CLI (`--list-devices`, `--demo`, `--headless`, `--format`, `--dump-iq`, ...).
* Интерфейс RU/EN.
* SDR (этап 1): детект донглов без драйверов, приём I/Q (сборка с
  `FPV_ENABLE_SDR`), дамп `--dump-iq`, спектр/водопад, RSSI в OSD.

### Тесты и сборка
* 57 unit-тестов (форматы кадров, конвертеры, выбор источника, настройки,
  хоткеи, CLI, i18n, FFT/SDR-DSP, PNG). Ядро собирается и на Linux.
* CI: portable zip на каждый push, отчёт о размере, **падение при > 128 МБ**.

### Известные ограничения
* Демодуляция аналогового видео из SDR I/Q не реализована (этап 2, план в
  `docs/ARCHITECTURE.md`).
* Запись аудио требует эндпоинт 44.1/48 кГц.
* x86-сборка — best-effort.
