# EchoGrid

Білостенний Богдан Ігорович, ІО-36. Ручна карта відстаней на Nucleo-C031C6.

Відкрити корінь проєкту у VS Code. Виконати `make build` з Docker, потім
`Wokwi: Start Simulator`. Після зміни прошивки перезапустити симуляцію.
UART2 працює з 115200 біт/с, 8N1. `make clean` видаляє лише firmware/build.
Стартовий проєкт побудовано на [прикладі Wokwi](https://github.com/wokwi/stm32-hello-wokwi).
Ліцензія прикладу у LICENSE, ST і CMSIS у firmware/Drivers.
