# Бюджет размера / Size budget

**Жёсткое требование: exe + все DLL + ресурсы ≤ 128 МБ.**
Проверяется `scripts/measure_size.ps1`; CI-шаг «Size budget check» падает, если
лимит превышен. Проверяются обе величины: распакованная папка и zip-архив.

## Разбор бюджета

| Компонент | Бюджет | Факт (x64-static) | Как достигается |
|---|---|---|---|
| `fpv-analog-receiver.exe` | ≤ 25 МБ | ~2–4 МБ | C++20, `/O2 /GL /LTCG /OPT:REF /OPT:ICF`; Dear ImGui компилируется внутрь |
| рантайм/зависимости (DLL) | ≤ 40 МБ | **0** | static CRT (`/MT`), vcpkg-триплет `*-windows-static` — ни одной поставляемой DLL |
| FFmpeg-модуль | ≤ 30 МБ | **не используется** | запись/контейнер — Media Foundation; MJPEG — WIC |
| ресурсы, локализация, доки | ≤ 3 МБ | < 1 МБ | i18n — текстовые таблицы в коде; иконки/шрифты не поставляются (шрифт — Segoe UI из ОС) |
| **Итого** | **≤ 128 МБ** | **< 10 МБ** | запас ~13× |

Дистрибутив состоит из:

```
fpv-analog-receiver-win64/
├── fpv-analog-receiver.exe      ← весь код, UI, DSP, кодировщик PNG
├── README.md
├── LICENSE                      (GPL-3.0)
└── docs/                        (HARDWARE, BUILD, SDR_SETUP, TROUBLESHOOTING,
                                  ARCHITECTURE, SIZE_BUDGET)
```

## Что входит в .exe (и почему ничего больше не нужно)

| Функция | Реализация | Вес в дистрибутиве |
|---|---|---|
| UI | Dear ImGui 1.93.0 (static) | в exe |
| Захват UVC | Media Foundation (mfplat/mfreadwrite) | ОС |
| Захват EasyCap | DirectShow (strmiids/quartz) | ОС |
| Декодирование MJPEG | WIC (windowscodecs) | ОС |
| Рендер | D3D11 + DXGI | ОС |
| Кодирование H.264/AAC + MP4 | MF SinkWriter | ОС |
| Звук | WASAPI (mmdevapi) | ОС |
| PNG-скриншоты | собственный энкодер в exe | в exe |
| SDR I/Q | librtlsdr 2.0.2 + libusb (static, опция `FPV_ENABLE_SDR`) | в exe (~200–400 КБ) |
| Шрифт UI | Segoe UI из `C:\Windows\Fonts` (не редистрибуция) | 0 |
| CRT | статический `/MT` | в exe |

Все Windows-компоненты перечислены в `CMakeLists.txt` (блок
`target_link_libraries`) — это **импортные** библиотеки SDK, а не поставляемые
DLL.

## Как проверить локально

```powershell
./scripts/build_portable.ps1
# ... или отдельно:
./scripts/measure_size.ps1 -Path dist/fpv-analog-receiver-win64 -ZipPath dist/fpv-analog-receiver-win64.zip
```

Пример вывода:

```
--- budget (limit 128 MB) ---
main exe:          3.12 MB
dlls:              0.00 MB
docs/resources:    0.41 MB
unpacked total:    3.53 MB
zip archive:       1.28 MB

SIZE CHECK PASSED: 3.53 MB of 128 MB used
```

## Если однажды станет мало

Лимит — осознанный компромисс (портативность, скорость запуска, аудит
зависимостей). Правило на будущее: любое расширение, которое требует больше
128 МБ (например, FFmpeg с постобработкой), выпускается **отдельным явно
помеченным «large»-дистрибутивом**, не подменяя базовый.
