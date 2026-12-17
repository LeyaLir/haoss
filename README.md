# HArtOSS

**Архив.** Событийно-ориентированная платформа автоматизации, 2012–2016. Проект свёрнут, код выложен как есть.

Задумка шире «умного дома»: платформа по принципу 1С. Ядро обрабатывает поток событий в реальном времени, а прикладная логика живёт в подключаемых модулях-конфигурациях под конкретный объект: приточная вентиляция, насосный агрегат, защита скважины, управление септиком и т. п. Датчики и контроллеры — 1-Wire, Z-Wave, Modbus, CAN.

В 2015 году проект остановлен: импортозамещение тогда существовало на бумаге, а без двадцати лет на рынке такие системы не покупали.

## Что есть в коде

- `src/core` — демон: запуск, конфигурация в INI-файлах, загрузка модулей.
- `src/lib/hanter` — сетевой транспорт событий между узлами (multicast и unicast).
- `src/lib/events` — очередь и обработка событий.
- `src/lib/haoss` — объектная модель: шаблоны, объекты, свойства (`haoss_mesh.h`).
- `src/modules` — модули `core`, `hanter`, `hmi` (веб-сервер на libmicrohttpd с HTTPS), `mysql`, пример `foo`.
- `hmi/` — заготовка веб-интерфейса оператора на jQuery Mobile.
- `contrib/` — модули CMake, пример конфигурации, сценарий init.d.
- `scripts/` — забирали HMI и прошивки с прежнего сервера `code.haoss.ru`, его больше нет. HMI теперь лежит в `hmi/`.

Модулей под оборудование и протоколов полевых шин в этом архиве нет: до них дело не дошло.

## Сборка

Linux, CMake, компилятор C, libmicrohttpd, libmagic, pthreads; Doxygen для документации.

```sh
./configure && make && sudo make install
```

## English

**Archive.** An event-driven automation platform (2012–2016) designed like 1C: a real-time event core plus plug-in configuration modules for specific equipment such as ventilation, pump units, well protection or septic control, over 1-Wire, Z-Wave, Modbus and CAN. The project was stopped in 2015. This repository holds the core: daemon, inter-node event transport (`hanter`), event queue, object model, web HMI module and a jQuery Mobile operator UI skeleton. Equipment modules were never written.

## Лицензия

MIT, см. [LICENSE](LICENSE). jQuery и jQuery Mobile в `hmi/` — под своими лицензиями.
