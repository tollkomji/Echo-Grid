# EchoGrid

Білостенний Богдан Ігорович, ІО-36. Ручна карта відстаней на Nucleo-C031C6.

Відкрити корінь проєкту у VS Code. Виконати `make build` з Docker, потім
`Wokwi: Start Simulator`. Після зміни прошивки перезапустити симуляцію.
UART2 працює з 115200 біт/с, 8N1. `make clean` видаляє лише firmware/build.
Стартовий проєкт побудовано на [прикладі Wokwi](https://github.com/wokwi/stm32-hello-wokwi).
Ліцензія прикладу у LICENSE, ST і CMSIS у firmware/Drivers.

[Вимоги та тести](docs/PRD.md) · [Сигнали](docs/hardware-components.md).

ЛР1 перевіряє збірку, ініціалізацію, адресу MPU, UART і LED.
ЛР2 додає драйвери та спільне опитування. Зіставлення напрямку з об’єктом
виконує оператор, відстань у симуляторі задається окремо.

[ЛР2](docs/lab2-report.md). Запустити `make test`, потім `make build`.
`make flash` відкриває проєкт для запуску Wokwi у VS Code,
`make monitor` читає локальний порт 49731 під час симуляції.
