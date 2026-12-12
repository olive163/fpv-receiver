// SPDX-License-Identifier: GPL-3.0-or-later
#include "fpv/core/i18n.hpp"

#include <cstring>
#include <iterator>

namespace fpv {

// X-macro guarantees the RU and EN tables always have exactly StrCount() rows.
#define FPV_STR_TABLE(X)                                                                       \
    X(AppTitle, "FPV Analog Receiver", "FPV Analog Receiver")                               \
    X(TabDevices, "Устройства", "Devices")                                                  \
    X(TabVideo, "Видео", "Video")                                                           \
    X(TabRecord, "Запись", "Recording")                                                     \
    X(TabAbout, "О программе", "About")                                                     \
    X(Sources, "Источники", "Sources")                                                      \
    X(Refresh, "Обновить (F5)", "Refresh (F5)")                                            \
    X(NoDevices, "Устройства не найдены", "No devices found")                              \
    X(NoDevicesHint, "Подключите USB-граббер и нажмите «Обновить»",                     \
      "Connect a USB capture device and press Refresh")                                    \
    X(Backend, "Backend", "Backend")                                                        \
    X(Auto, "Авто", "Auto")                                                                 \
    X(MediaFoundation, "Media Foundation", "Media Foundation")                             \
    X(DirectShow, "DirectShow", "DirectShow")                                               \
    X(Resolution, "Разрешение", "Resolution")                                               \
    X(DeviceDefault, "По умолчанию", "Device default")                                     \
    X(VideoStandard, "Видеостандарт", "Video standard")                                    \
    X(Start, "Старт", "Start")                                                               \
    X(Stop, "Стоп", "Stop")                                                                 \
    X(Recording, "Запись", "Recording")                                                     \
    X(RecordStart, "Начать запись (Ctrl+R)", "Start recording (Ctrl+R)")                   \
    X(RecordStop, "Остановить запись", "Stop recording")                                    \
    X(RecordFolder, "Папка записи", "Record folder")                                       \
    X(Browse, "Выбрать…", "Browse…")                                                       \
    X(BufferFrames, "Буфер кадров", "Frame buffer")                                        \
    X(Mirror, "Зеркало", "Mirror")                                                          \
    X(Rotation, "Поворот", "Rotation")                                                      \
    X(SideBySide, "Side-by-Side (VR)", "Side-by-Side (VR)")                               \
    X(Fullscreen, "Полный экран (F11)", "Full screen (F11)")                              \
    X(AlwaysOnTop, "Поверх всех окон", "Always on top")                                    \
    X(ShowOsd, "Показывать OSD", "Show OSD")                                               \
    X(LanguageLabel, "Язык / Language", "Language / Язык")                                \
    X(Hotkeys, "Горячие клавиши", "Hotkeys")                                               \
    X(HotkeyFullscreen, "F11 — полный экран", "F11 — full screen")                       \
    X(HotkeyRecord, "Ctrl+R — запись", "Ctrl+R — recording")                              \
    X(HotkeyScreenshot, "F12 — скриншот", "F12 — screenshot")                            \
    X(HotkeyNextSource, "Tab — следующий источник", "Tab — next source")                 \
    X(Screenshot, "Снимок", "Snapshot")                                                     \
    X(Signal, "Сигнал", "Signal")                                                           \
    X(Fps, "Кадр/с", "FPS")                                                                 \
    X(StatusConnected, "Подключено", "Connected")                                          \
    X(StatusDisconnected, "Отключено", "Disconnected")                                    \
    X(StatusOpening, "Открытие…", "Opening…")                                             \
    X(StatusError, "Ошибка", "Error")                                                       \
    X(NotAvailable, "н/д", "n/a")                                                           \
    X(StandardSwitchHint,                                                                   \
      "Этот граббер не переключает PAL/NTSC программно. Переключите стандарт "          \
      "перемычкой/меню самого приёмника или откройте устройство через DirectShow.",      \
      "This grabber cannot switch PAL/NTSC in software. Change the standard on the "     \
      "receiver itself, or open the device through DirectShow.")                          \
    X(SdrNotBuilt,                                                                          \
      "SDR-поток недоступен в этой сборке (собрано без FPV_ENABLE_SDR).",                \
      "SDR streaming is not available in this build (built without FPV_ENABLE_SDR).")    \
    X(SdrWinUsb, "Требуется драйвер WinUSB (Zadig)", "WinUSB driver required (Zadig)")   \
    X(IqDump, "Дамп I/Q", "I/Q dump")                                                     \
    X(CpuWarning,                                                                           \
      "Демодуляция SDR на CPU может тормозить при одновременной записи.",                \
      "CPU SDR demodulation may stutter when recording at the same time.")               \
    X(AboutText,                                                                            \
      "Открытый portable-приёмник аналогового FPV-видео для Windows. Не аффилирован "   \
      "с FPVDroid и производителями оборудования.",                                       \
      "Open-source portable analogue FPV video receiver for Windows. Not affiliated "    \
      "with FPVDroid or any hardware vendor.")                                             \
    X(Quit, "Выход (Esc)", "Quit (Esc)")

static const char* const kRu[] = {
#define X(name, ru, en) ru,
    FPV_STR_TABLE(X)
#undef X
};
static const char* const kEn[] = {
#define X(name, ru, en) en,
    FPV_STR_TABLE(X)
#undef X
};

static_assert(std::size(kRu) == StrCount(), "RU table out of sync with Str enum");
static_assert(std::size(kEn) == StrCount(), "EN table out of sync with Str enum");

const char* Tr(Str id, Language lang) noexcept {
    const std::size_t i = static_cast<std::size_t>(id);
    if (i >= StrCount()) return "";
    return lang == Language::English ? kEn[i] : kRu[i];
}

const char* LanguageCode(Language lang) noexcept {
    return lang == Language::English ? "en" : "ru";
}

Language LanguageFromCode(const char* code) noexcept {
    if (code && (std::strcmp(code, "en") == 0 || std::strcmp(code, "EN") == 0 ||
                 std::strcmp(code, "english") == 0)) {
        return Language::English;
    }
    return Language::Russian;
}

#undef FPV_STR_TABLE

}  // namespace fpv
