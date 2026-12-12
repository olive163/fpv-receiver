# Сборка / Build

Проект собирается **CMake ≥ 3.25 + MSVC (VS 2022)** с пакетами из **vcpkg**
(manifest mode, версии зафиксированы в `vcpkg.json` + `builtin-baseline`).

## Требования

| Инструмент | Версия | Зачем |
|---|---|---|
| Visual Studio 2022 (или Build Tools) | 17.x, workload **Desktop C++** | компилятор, Windows SDK |
| Windows 10/11 SDK | 10.0.19041+ | Media Foundation, D3D11, WIC, WASAPI |
| CMake | ≥ 3.25 | сборка |
| vcpkg | последний (root в `VCPKG_ROOT`) | зависимости |
| Git | любой | клонирование |

Всё остальное (Dear ImGui, GoogleTest, librtlsdr + libusb для SDR) vcpkg
поставит сам по зафиксированным версиям.

## Быстрая сборка (релизный portable-zip)

```powershell
git clone https://github.com/OWNER/fpv-analog-receiver-pc.git
cd fpv-analog-receiver-pc
./scripts/build_portable.ps1                # x64, с SDR-стримингом
./scripts/build_portable.ps1 -Arch x86      # 32-бит (best-effort)
./scripts/build_portable.ps1 -NoSdr         # только UVC, минимальные зависимости
```

Скрипт:
1. конфигурирует CMake с vcpkg-toolchain и триплетом `x64-windows-static`
   (**статический CRT `/MT`** — в zip нет vcredist и вообще нет DLL);
2. пробует собрать с фичей `sdr` (librtlsdr); при ошибке падает обратно на
   сборку без SDR с предупреждением;
3. прогоняет unit-тесты (`ctest`);
4. собирает `dist/fpv-analog-receiver-win64/` + `dist/fpv-analog-receiver-win64.zip`;
5. проверяет лимит 128 МБ (`scripts/measure_size.ps1`) и падает при превышении.

## Ручная сборка

```powershell
cmake -S . -B build/x64 -G "Visual Studio 17 2022" -A x64 `
  -DCMAKE_TOOLCHAIN_FILE="$env:VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake" `
  -DVCPKG_TARGET_TRIPLET=x64-windows-static `
  -DVCPKG_MANIFEST_FEATURES=sdr `
  -DFPV_ENABLE_SDR=ON -DFPV_ENABLE_TESTS=ON

cmake --build build/x64 --config Release --parallel
ctest --test-dir build/x64 -C Release --output-on-failure
```

Результат: `build/x64/bin/Release/fpv-analog-receiver.exe` (один файл).

### CMake-опции

| Опция | По умолчанию | Смысл |
|---|---|---|
| `FPV_ENABLE_SDR` | `OFF` | включить приём I/Q через librtlsdr (нужна vcpkg-фича `sdr`) |
| `FPV_ENABLE_TESTS` | `ON` | unit-тесты |
| `FPV_USE_GTEST` | `ON` | GoogleTest если доступен, иначе встроенный мини-harness |
| `FPV_HEADLESS` | `OFF` | консольная сборка без D3D11/ImGui (для CI/отладки) |

### Пресеты (`CMakePresets.json`)

* `windows-x64-release` — релизный portable x64 (статический CRT, SDR ON)
* `windows-x86-release` — то же для x86
* `windows-headless` — консольная сборка без vcpkg-зависимостей
* `linux-core` — сборка и тесты ядра на Linux

## Почему выбран этот стек

* **C++20 + MSVC, Dear ImGui + D3D11**: единственный .exe ~2–4 МБ, без рантайма.
* **Статический CRT** (`/MT`): zip работает на чистой Windows без vcredist.
* **Никакого FFmpeg**: запись MP4 — Media Foundation SinkWriter (H.264 + AAC),
  декодирование MJPEG — WIC, скриншоты — собственный PNG-энкодер. Это экономит
  80–150 МБ, которые съел бы FFmpeg, и укладывается в лимит 128 МБ с запасом
  на порядок.
* Альтернативы рассматривались: .NET 8 (self-contained + NativeAOT всё равно
  ~25–40 МБ и сложнее с COM/кастомными фильтрами DirectShow), Qt (раздувает
  лимит), Electron/PyInstaller (категорически мимо лимита).

## Зависимости и их версии

Фиксированы в [`vcpkg.json`](../vcpkg.json) (baseline `93ad765c…`):

| Пакет | Версия | Назначение | Лицензия |
|---|---|---|---|
| `imgui` (+ win32/dx11 bindings) | 1.93.0 | UI, OSD, рендер видео | MIT |
| `gtest` | 1.18.0 | unit-тесты (в exe не попадает) | BSD-3-Clause |
| `rtlsdr` (фича `sdr`) | 2.0.2 | приём I/Q с RTL-SDR | GPL-2.0-or-later |
| `libusb` (зависимость rtlsdr) | 1.0.30 | USB-доступ | LGPL-2.1-or-later |

Остальное — Windows SDK (Media Foundation, DirectShow, WIC, WASAPI, D3D11,
SetupAPI). Список того, что реально линкуется: `third_party/README.md`.

## Тесты

```powershell
ctest --test-dir build/x64 -C Release --output-on-failure
```

57 unit-тестов покрывают: разбор форматов кадров (fourcc, stride, размеры
буферов), конвертеры YUV↔RGB (точные эталонные значения BT.601), выбор лучшего
формата, выбор источника (дедупликация, приоритет backend), INI-настройки с
клампами, горячие клавиши, CLI, i18n (полнота таблиц RU/EN), FFT/SDR-DSP,
запись PNG. Ядро собирается и на Linux — `./scripts/run_tests.sh`.

## Отладка

* `--log-level=debug` — подробный лог в `fpv-analog-receiver.log` и консоль.
* `--list-devices` — что видит перечислитель (включая SDR).
* `--demo --headless --frames=100` — прогнать пайплайн без железа.
* `--format=YUY2:720x576@25` — принудительный формат (для отладки конвертеров).
* Для отладки DirectShow-графа удобно смотреть GraphStudioNext (внешний инструмент).

## Релиз

1. Тег `v0.x.y` → CI собирает portable zip для x64 (и x86) и публикует артефакты.
2. Приложите zip к GitHub Release. Portable-вариант обязателен; Inno
   Setup-инсталлятор — опциональная обёртка над тем же содержимым.
