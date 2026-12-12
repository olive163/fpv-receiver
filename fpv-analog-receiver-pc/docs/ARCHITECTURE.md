# Архитектура / Architecture

## Слои

```
                src/main.cpp  (Win32 entry / console entry)
                      │
                src/app/application.cpp      — оркестрация, ГОТОВО, кроссплатформенно
                      │
     ┌────────────────┼──────────────────┬─────────────────────┐
     │                │                  │                     │
 capture/          video/             render/               ui/
 MF+DirectShow     recorder (MF)      D3D11 + ImGui         ImGui-панели
 +Mock source      decoder (WIC)      (video quad + OSD)    RU/EN
     │             screenshot (PNG)
     │
 sdr/
 SetupAPI-детект + librtlsdr-стрим + DSP (FFT/RSSI/водопад)
```

Ключевой приём: **`Application` и всё в `src/core/`, `src/sdr/demod/` собираются
на любой ОС**, а платформенные реализации подставляются через одну таблицу
сервисов (`include/fpv/platform/services.hpp` → `src/platform/services_win.cpp`
или `services_mock.cpp`). Поэтому ядро гоняется в CI на Linux с unit-тестами и
headless-демо, а Windows-сборка собирается отдельно на `windows-latest`.

## Сшивающий интерфейс: `IVideoSource`

```cpp
class IVideoSource {
    virtual bool Start(const SourceDescriptor&, const CaptureConfig&, FrameQueue&) = 0;
    virtual void Stop() = 0;
    virtual bool ApplyStandard(VideoStandard) = 0;
    virtual FrameFormat ActiveFormat() const = 0;
    virtual std::string Status() const = 0;
    virtual float SignalLevel() const = 0;
};
```

Реализации: `MfVideoSource`, `DshowVideoSource`, `RtlSdrSource`,
`MockVideoSource` (тест-генератор цветных полос, работает везде). Добавление
нового источника (например, полной SDR-демодуляции) не требует правок UI,
рекордера или конвертеров.

## Потоки данных

1. **Capture-поток** (внутри источника) кладёт `Frame` (сырой YUV/RGB/MJPEG или
   BGRA-водопад SDR) в `FrameQueue`.
2. **Главный поток** вынимает кадр, конвертирует в BGRA
   (`frame_converter.cpp`, BT.601 limited range, без внешних библиотек),
   отдаёт в D3D11-текстуру и в рекордер.
3. **Рекордер** (`recorder_mf.cpp`) пишет BGRA в Media Foundation SinkWriter
   (H.264, аппаратный при наличии) + аудио из отдельного **WASAPI-потока**
   (`audio_wasapi.cpp`) в AAC.
4. **UI-поток** = главный: ImGui рисует OSD и панели поверх видеоквада.

Очередь кадров (`frame_queue.cpp`) ограничена 1–8 кадрами и при переполнении
выбрасывает **самый старый** кадр — минимальная задержка важнее полноты
(требование FPV-монитора).

## Форматы кадров

`frame_format.hpp` — единственный источник правды о fourcc/строке/размерах
буфера. Поддержаны: YUY2, UYVY, NV12, I420, YV12, RGB24, RGB32, BGRA, MJPEG.
MJPEG декодируется WIC (Windows Imaging Component, входит в ОС) — без
libjpeg/stb в дистрибутиве. NV21 сознательно **не** поддерживается (перепутанные
компоненты цвета молча дают неверные цвета).

## Переключение PAL/NTSC/SECAM

* **DirectShow**: `IAMAnalogVideoDecoder::put_TVFormat` (+ `get_AvailableTVFormats`
  для проверки поддержки). Это единственный программный путь.
* **Media Foundation**: не имеет такого API. Приложение не имитирует
  переключение: UI показывает подсказку, а тот же девайс можно тут же открыть
  через DirectShow-запись в списке источников.
* **Геометрия** кадра (высота + FPS) используется как эвристика для OSD
  (`GuessStandardFromGeometry`); PAL и SECAM геометрически неразличимы, поэтому
  приложение никогда не «угадывает» SECAM.

## SDR-путь (этапы)

**Этап 1 (реализован):**
* детект RTL2832U-донглов через SetupAPI (VID/PID 0BDA:2832/2838/2839) —
  работает без libusb/librtlsdr и показывает статус драйвера WinUSB;
* приём I/Q через librtlsdr (`rtlsdr_read_async`), запись сырых сэмплов
  (`--dump-iq`);
* DSP-конвейер `src/sdr/demod/`: оконный FFT (собственный, radix-2), спектр в
  dB, водопад, оценка уровня сигнала (RSSI) для OSD.

**Этап 2 (план, см. Roadmap в README):** полная демодуляция аналогового видео:
1. ФМ/АМ-демодуляция видеонесущей (5–6 МГц от центра канала, предварительная
   фильтрация + децимация).
2. Восстановление строчной/кадровой развёртки (sync-детектор, AFC/PLL на
   строчных синхроимпульсах, определение стандарта по 625/525 строкам).
3. Декодер цветности: PAL (4.433619 МГц, чередование фазы V), NTSC
   (3.579545 МГц, автоматическая коррекция фазы), SECAM (FM-поднесущие
   Db/Dr, чередование строк).
4. Деинтерлейсинг + конвертация в кадр `Frame` → дальше штатный пайплайн.

Всё это укладывается в существующий «шов»: новая реализация `IVideoSource`
(например, `AnalogTvDemodSource`) ничего не меняет в остальном коде.
`DemodPipeline::NotImplementedReason()` печатает ровно этот список TODO,
чтобы отсутствие функции было явным, а не скрытым.

## Почему нет FFmpeg

Минимальная рабочая сборка FFmpeg (демуксеры + libx264 + AAC) занимает
80–150 МБ — это съедало бы весь лимит 128 МБ. Вместо неё:

* контейнер MP4 + H.264 + AAC → **Media Foundation SinkWriter** (аппаратный
  кодировщик при наличии, иначе встроенный MFT);
* декодирование MJPEG → **WIC**;
* скриншоты PNG → собственный энкодер (~100 строк, без zlib);
* конвертация YUV → **собственная** (BT.601, тестируется эталонными значениями).

Если в будущем понадобится постобработка/альтернативные кодеки — будет отдельный
явно помеченный «large»-вариант с кастомной минимальной сборкой FFmpeg
(только `avformat(mp4/mov)`, `libx264`, `aac`, без демуксеров и фильтров).

## Потокобезопасность

* `FrameQueue` — единственная точка обмена кадрами (mutex + condvar,
  drop-oldest).
* `IMFSinkWriter::WriteSample` сериализован мьютексом (видео из главного потока,
  аудио из WASAPI-потока).
* Источник останавливается через флаг + join (`MF ReadSample` возвращает управление
  каждый кадр; `rtlsdr_cancel_async` прерывает асинхронное чтение).
