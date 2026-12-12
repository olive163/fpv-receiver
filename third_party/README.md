# third_party/ — зависимости

Ничего не вендорится в репозиторий: все сторонние компоненты приходят из
**vcpkg** по зафиксированным версиям (`vcpkg.json`, `builtin-baseline`
`93ad765c7b66ab9ce97469ec23a90b15c3a14ee5`). Этот файл — объяснение каждой
зависимости и того, почему других нет.

| Зависимость | Версия | Лицензия | Зачем | Попадает в exe? |
|---|---|---|---|---|
| Dear ImGui (+ win32/dx11 bindings) | 1.93.0 | MIT | UI, OSD, отрисовка видеоквада | да (static) |
| GoogleTest | 1.18.0 | BSD-3-Clause | unit-тесты | **нет** (только тестовый таргет) |
| librtlsdr | 2.0.2 | GPL-2.0-or-later | приём I/Q с RTL-SDR (опция `FPV_ENABLE_SDR`) | да (static) |
| libusb | 1.0.30 | LGPL-2.1-or-later | транспорт USB для librtlsdr | да (static, через rtlsdr) |
| pthreads-win32 | 3.0.0 | BSD-3-Clause | требование librtlsdr на Windows | да (static) |

## Что используется вместо привычных библиотек

| Задача | Обычно тянут | Здесь |
|---|---|---|
| контейнер MP4 + H.264 + AAC | FFmpeg (80–150 МБ) | **Media Foundation SinkWriter** (ОЗ) |
| декодирование MJPEG | libjpeg-turbo | **WIC** (ОЗ) |
| скриншоты PNG | stb_image_write / libpng + zlib | **собственный энкодер** (`src/video/screenshot.cpp`, без сжатия/без zlib) |
| YUV→RGB | libyuv / swscale | **собственный конвертер** (BT.601, unit-тесты) |
| JSON-конфиг | nlohmann/json | **INI-парсер** (`src/core/settings.cpp`) |
| FFT | FFTW / KissFFT | **собственный radix-2** (`src/sdr/demod/fft.cpp`, unit-тесты) |
| оконная библиотека | SDL2/GLFW/Qt | **Win32 + D3D11** (ОЗ) |

## Почему это важно

Каждая добавленная библиотека — это не только мегабайты, но и CVE-поверхность,
и необходимость проверять поставщика бинарников. Политика проекта:

1. Если функцию даёт Windows 10/11 «из коробки» — используем ОС.
2. Если можно написать 100–200 строк и покрыть тестами — пишем сами.
3. Стороннюю берём только когда она незаменима (Dear ImGui, librtlsdr) и
   фиксируем версию.
