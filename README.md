# FPV Analog Receiver for PC

**Открытый portable-приёмник аналогового FPV-видео 5.8 ГГц для Windows 10/11.**
Принимает композитный AV-сигнал от вашего 5.8 ГГц FPV-приёмника через USB-граббер
(UVC/EasyCap) или напрямую через RTL-SDR, показывает живое видео с минимальной
задержкой и записывает его в MP4.

[![build](https://github.com/OWNER/fpv-analog-receiver-pc/actions/workflows/build.yml/badge.svg)](../../actions/workflows/build.yml)
[![license](https://img.shields.io/badge/license-GPL--3.0--or--later-blue.svg)](LICENSE)
[![size](https://img.shields.io/badge/distribution%20limit-128%20MB-orange.svg)](docs/SIZE_BUDGET.md)

> **TL;DR:** скачайте `fpv-analog-receiver-win64.zip` из [Releases](../../releases),
> распакуйте куда угодно, запустите `fpv-analog-receiver.exe`. Ничего устанавливать
> не нужно, админ-права не нужны, дистрибутив весит **< 10 МБ** (жёсткий лимит — 128 МБ).

---

## Что это и чем отличается от FPVDroid

[FPVDroid](https://github.com/fpv-project/FPV_Droid) — Android-приложение того же
класса: оно берёт видео с USB-граббера и превращает телефон/планшет в FPV-монитор.
Оно **не обновляется с 2021 года**, привязано к Android и к набору поддерживаемых
им чипсетов.

Этот проект делает то же самое для ПК, но:

| | FPVDroid | fpv-analog-receiver-pc |
|---|---|---|
| Платформа | Android | Windows 10/11 x64 (x86 — опционально) |
| Установка | APK | **portable zip**, без установки и без админ-прав |
| Обновления | с 2021 г. — нет | открытый репозиторий, CI на каждый push |
| Захват видео | Android UVC API | **Media Foundation + DirectShow** (два независимых пути) |
| SDR (RTL2832U) | нет | да: детект всегда, приём I/Q — в сборке с `FPV_ENABLE_SDR` |
| Запись | есть | MP4 (H.264 + AAC) через Media Foundation |
| Исходники | частично | полностью открытые, GPL-3.0-or-later |

Проект **не форк и не аффилирован** с FPVDroid, Eachine, Skydroid, RTL-SDR Blog
и другими производителями — это независимая реализация «ПК-монитора для пульта».

## Возможности

* **Автодетект устройств** при подключении (включая «горячее» подключение):
  перечисление и UVC/Media Foundation, и DirectShow, и RTL-SDR. Если один backend
  не может открыть граббер — тот же девайс доступен через второй.
* **Живое видео с низкой задержкой**: очередь кадров длиной 1–8 кадров
  (по умолчанию 2, т.е. минимально возможная задержка при стабильной картинке),
  рендер D3D11, `Present` без VSync.
* **PAL / NTSC / SECAM** — переключение программно через
  `IAMAnalogVideoDecoder::put_TVFormat` (DirectShow-путь). Если граббер не умеет
  переключать стандарт — приложение честно об этом скажет и подскажет fallback.
* **Запись MP4 (H.264 + AAC)**: аппаратный кодировщик GPU, если Windows его видит,
  иначе встроенный программный MFT. Папку записи выбираете сами (диалог папки),
  админ-права не требуются.
* **OSD**: разрешение, FPS, видеостандарт, уровень сигнала (SDR — реальный RSSI;
  грабберы — эвристика «доставленные кадры / ожидаемые»), индикатор записи.
* **Side-by-Side (VR/очки)**: две половины экрана, каждая со всем кадром.
* **Зеркало, поворот 0/90/180/270**, буферизация, язык интерфейса RU/EN.
* **Скриншоты PNG** (F12) — собственный PNG-энкодер, без сторонних библиотек.
* **Горячие клавиши** — см. ниже.
* **Лог** `fpv-analog-receiver.log` рядом с exe, `--log-level=debug` для подробного.

### Горячие клавиши

| Клавиша | Действие |
|---|---|
| `F11` | Полный экран / окно |
| `Ctrl+R` | Начать / остановить запись |
| `F12`, `Ctrl+S` | Скриншот PNG |
| `Tab` / `Shift+Tab` | Следующий / предыдущий источник |
| `Ctrl+T` | Поверх всех окон |
| `Ctrl+O` | Включить/выключить OSD |
| `F5` | Обновить список устройств |
| `Esc` | Выход |

---

## Быстрый старт для пользователя (без сборки)

1. Скачайте **`fpv-analog-receiver-win64.zip`** из [Releases](../../releases).
2. Распакуйте в **любую** папку (например `C:\Games\fpv\` или на флешку).
3. Запустите **`fpv-analog-receiver.exe`**.
4. Подключите FPV-приёмник 5.8 ГГц к USB-грабберу (AV-кабель), граббер — в USB-порт.
5. В списке источников выберите своё устройство и смотрите видео.

Если у вас **RTL-SDR** вместо граббера — один раз поставьте драйвер WinUSB через
Zadig: пошаговая инструкция в [`docs/SDR_SETUP.md`](docs/SDR_SETUP.md).

> Антивирус может ругаться на незнакомый exe без подписи — это нормально для
> свежих open-source сборок. Исходники открыты, соберите сами (см. ниже) или
> проверьте хеш артефакта CI.

## Совместимость (кратко)

| Оборудование | Путь захвата | Статус | Примечания |
|---|---|---|---|
| STK1160 («классический» EasyCap) | DirectShow / MF | ✅ | аудио — отдельный AC97-чип, нужен микрофон |
| UTV007 (EasyCap 4CH) | MF / DirectShow | ✅ | |
| HTV600 / HTV800 | MF / DirectShow | ✅ | |
| EM2860 + SAA7113/GM7113 | MF / DirectShow | ✅ | часто требует USB-хаб с хорошим питанием |
| SMI2021 | DirectShow | ⚠️ | некоторые девайсы работают только через DirectShow |
| Eachine ROTG01/ROTG02, Skydroid, EWRF (USB-приёмники) | MF (UVC) | ✅ | работают как обычная USB-камера |
| RTL2832U + R820T/T2/R828D (RTL-SDR Blog V3/V4, Nooelec NESDR) | SDR | ⚠️ | детект ✅ всегда; приём I/Q ✅ в сборке с SDR; демодуляция видео — этап 2 (см. Roadmap) |
| Любые DirectShow/UVC-совместимые | MF / DirectShow | ✅ | |

Полная таблица с чипсетами, питанием и известными проблемными связками:
[`docs/HARDWARE.md`](docs/HARDWARE.md).

**ОС:** Windows 10 21H2+ / Windows 11, x64 (x86 — best-effort). Windows-компоненты
(Media Foundation, WIC, WASAPI, D3D11) входят в ОС — никаких пакетов кодеков
устанавливать не нужно.

## Быстрая сборка для разработчика

```powershell
git clone https://github.com/OWNER/fpv-analog-receiver-pc.git
cd fpv-analog-receiver-pc

# один скрипт: vcpkg -> cmake -> тесты -> dist/ + zip + проверка размера
./scripts/build_portable.ps1

# опционально: только UVC, без SDR-зависимостей
./scripts/build_portable.ps1 -NoSdr
```

Проверка лимита размера отдельно:

```powershell
./scripts/measure_size.ps1 -Path dist/fpv-analog-receiver-win64 -ZipPath dist/fpv-analog-receiver-win64.zip
```

Требования: **Visual Studio 2022 Build Tools** (C++ workload, Windows 10/11 SDK),
**CMake ≥ 3.25**, **vcpkg** (переменная `VCPKG_ROOT`). Подробности, пресеты и
отладка: [`docs/BUILD.md`](docs/BUILD.md).

Ядро (форматы кадров, конвертеры, выбор источника, настройки, DSP) собирается и
тестируется **и на Linux** — это используется в CI:

```bash
./scripts/run_tests.sh          # cmake + unit-тесты + headless-демо
```

## Размер дистрибутива

| Компонент | Бюджет | Фактически (статическая сборка) |
|---|---|---|
| основной `.exe` | ≤ 25 МБ | ~2–4 МБ (весь код + Dear ImGui, /O2 + /GL) |
| рантайм/зависимости | ≤ 40 МБ | **0** (static CRT `/MT`, ни одной DLL) |
| FFmpeg-модуль | ≤ 30 МБ | **не используется вообще** |
| ресурсы/локализация/док | ≤ 3 МБ | < 1 МБ |
| **итого** | **≤ 128 МБ** | **< 10 МБ** |

Лимит 128 МБ — **сознательный компромисс**: минимум зависимостей, portable,
никаких «тяжёлых» рантаймов. Он проверяется скриптом `scripts/measure_size.ps1`,
и CI **падает**, если zip вышел за лимит. FFmpeg не используется: запись MP4
делает Media Foundation SinkWriter (H.264 + AAC) средствами ОС. Подробный разбор:
[`docs/SIZE_BUDGET.md`](docs/SIZE_BUDGET.md).

## Диагностика (кратко)

* **Устройство не видно** → Диспетчер устройств → проверить USB-контроллер и
  питание; попробовать другой порт/кабель; нажать `F5`; смотреть раздел
  «Troubleshooting».
* **Запись не стартует** → проверить, что папка записи доступна на запись и на
  диске есть место; `H.264: software encoder` в About — норма.
* **RTL-SDR не определяется / нет I/Q** → переустановить WinUSB через Zadig,
  закрыть SDR#/rtl_tcp (устройство занято).
* **Чёрный экран** → попробовать другой backend (тот же девайс в списке
  «Media Foundation»/«DirectShow»), другой стандарт PAL/NTSC, снять буферизацию
  до 1.
* **Лог** → `fpv-analog-receiver.log` рядом с exe; подробный —
  `fpv-analog-receiver.exe --log-level=debug`.

Полная инструкция: [`docs/TROUBLESHOOTING.md`](docs/TROUBLESHOOTING.md).

---

## Ограничения и честность

* **Приложение не заменяет аппаратный приёмник.** Нужен либо UVC-граббер с
  AV-входом, подключённый к выходу вашего 5.8 ГГц приёмника, либо RTL-SDR.
* **SDR-путь (этап 1/2):** приложение находит RTL-SDR-донгл, умеет писать сырые
  I/Q в файл (`--dump-iq=file.iq`) и показывает спектр/водопад + уровень сигнала.
  **Демодуляция аналогового видео PAL/NTSC/SECAM из I/Q ещё не реализована** —
  это отдельный большой DSP-модуль (демодуляция несущей, синхроимпульсы, декодер
  поднесущей цветности, деинтерлейсинг). Архитектурный «шов» (`IVideoSource`)
  готов, план — в [`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md).
* **Производительность SDR на CPU** ограничена: одновременная запись может
  приводить к пропускам кадров на слабых машинах.
* **Некоторые EasyCap-грабберы капризны** к USB-контроллеру и питанию: старые
  хабы часто не тянут изохронный поток, дешёвые кабели дают разрывы. Известные
  проблемные связки перечислены в [`docs/HARDWARE.md`](docs/HARDWARE.md).
* **Стандарт PAL/NTSC/SECAM** переключается программно только через DirectShow;
  часть грабберов переключает стандарт только на самом приёмнике — приложение
  об этом предупреждает.
* **Дистрибутив намеренно ограничен 128 МБ.** Если когда-нибудь понадобится
  больше функций (например, полноценный FFmpeg с постобработкой) — это будет
  отдельный явно помеченный «large»-вариант.
* Проект не аффилирован с FPVDroid и производителями оборудования.

## Дорожная карта

Что реализовать следующими итерациями (по приоритету):

1. **SDR: полная демодуляция аналогового видео** — AM/FM-демодуляция несущей
   видео, восстановление строчной/кадровой развёртки, декодирование поднесущей
   цветности (PAL 4.43 МГц / NTSC 3.58 МГц / SECAM), деинтерлейсинг. Шов
   `IVideoSource` + DSP-конвейер (FFT/RSSI/водопад) уже готовы.
2. **Расширенная запись**: выбор кодека/профиля, тайм-код, пауза, сегментация.
3. **Аудио из грабберов** (AC97-путь EasyCap) в записи.
4. **Спектроанализатор SDR** в UI (полоса, маркеры каналов).
5. **Large-вариант** с FFmpeg (постобработка, альтернативные контейнеры).

---

## English summary

**fpv-analog-receiver-pc** is an open-source, **portable** Windows 10/11 app that
receives analogue 5.8 GHz FPV video through a USB capture stick (UVC/EasyCap
chipsets: STK1160, UTV007, HTV600/800, EM2860+SAA7113, SMI2021 and any UVC
receiver such as Eachine ROTG01/02) or through an RTL-SDR dongle.

**Quick start (no build):** download `fpv-analog-receiver-win64.zip` from
[Releases](../../releases), unzip anywhere, run `fpv-analog-receiver.exe`.
No installer, no admin rights, no codec packs. RTL-SDR users need a one-time
WinUSB driver install via Zadig — see [`docs/SDR_SETUP.md`](docs/SDR_SETUP.md).

**Key points:**

* Two independent capture paths — Media Foundation (primary) and DirectShow
  (EasyCap fallback, the only one that switches PAL/NTSC/SECAM in software).
* Low-latency D3D11 preview, fullscreen (F11), always-on-top (for using the
  laptop as a field monitor), Side-by-Side VR mode, mirror/rotate, PNG snapshots.
* MP4 recording (H.264 + AAC) through the Media Foundation SinkWriter — hardware
  encoder when available, inbox software MFT otherwise. **No FFmpeg dependency.**
* Single `.exe`, static CRT, **zero DLLs** in the zip; the hard limit of
  **128 MB** for the whole distribution is enforced by
  `scripts/measure_size.ps1` and fails the CI build if exceeded.
* Core logic is unit-tested (57 tests) and also builds on Linux; Windows CI
  builds the real portable zip on every push.

**Honest limits:** the app does not replace a hardware receiver — you still need
a 5.8 GHz receiver feeding a USB grabber, or an RTL-SDR. The SDR path currently
detects dongles, streams raw I/Q (with `--dump-iq`) and shows a live spectrum,
but full analogue TV demodulation (PAL/NTSC/SECAM) is a planned DSP stage, not
implemented yet.

**License:** GPL-3.0-or-later (RTL-SDR support links GPL-2.0-or-later librtlsdr).
Not affiliated with FPVDroid, Eachine, Skydroid, RTL-SDR Blog or any vendor.
