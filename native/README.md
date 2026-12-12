# native/ — низкоуровневые системные шимы

Здесь лежат объявления/адаптеры, которые нельзя получить из Windows SDK
напрямую, но которые нужны для работы с реальным железом.

## `dshow/dshow_common.hpp`

`ISampleGrabber` / `ISampleGrabberCB` + их CLSID. Интерфейсы класса
DirectShow `qedit.h` были удалены из современного SDK, но SampleGrabber-фильтр
присутствует в Windows до сих пор — через него идёт захват на
DirectShow-пути (EasyCap-чипсеты). Также здесь `FreeMediaType`/`DeleteMediaType`
для корректной очистки `AM_MEDIA_TYPE`.

CLSIDs объявлены как `constexpr GUID` с собственными именами
(`fpv::dshow::kCLSID_SampleGrabber`), чтобы не зависеть от наличия символов в
`strmiids.lib` и не создать LNK2005.

## `demod/` (планируется)

Место под низкоуровневую реализацию этапа 2 SDR-пути (см.
`docs/ARCHITECTURE.md`): ФМ/АМ-демодуляция видеонесущей, детектор
строчной/кадровой развёртки, декодер поднесущей цветности PAL/NTSC/SECAM.
Пока DSP-конвейер живёт в `src/sdr/demod/` (FFT, спектр, RSSI) и покрыт
тестами.

Правило каталога: только код, зависящий от конкретных ABI/драйверов
(USB, COM, DSP-инструкции). Вся бизнес-логика — в `src/` и `include/`.
