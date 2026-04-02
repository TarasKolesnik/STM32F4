Програма для `STM32F4` (емуляція в QEMU), яка:

- приймає символи через віртуальний `UART` (`USART1`);
- обробляє прийом через переривання `NVIC` (`USART1_IRQHandler`);
- збирає команду в рядок і виконує її після `Enter`.

Підтримувані команди:

- `led_on`
- `led_off`
- `show_adc` — спроба прочитати `ADC1->DR` у QEMU (модель потребує `ADON` + `SWSTART`); якщо `DR==0` — демо-значення
- `help` — перелік команд
- `help <cmd>` — короткий опис однієї команди (наприклад `help show_adc`)

## Залежності

Потрібні інструменти:

- `arm-none-eabi-gcc` (та `arm-none-eabi-objcopy`)
- `qemu-system-arm`
- `make`
- `nc` (для `run-tcp`)

### macOS (Homebrew)

```bash
brew install --cask gcc-arm-embedded
brew install qemu make netcat
```

> Якщо `arm-none-eabi-gcc` вже встановлений, достатньо `qemu`, `make`, `netcat`.

### Ubuntu / Debian

```bash
sudo apt update
sudo apt install -y gcc-arm-none-eabi binutils-arm-none-eabi qemu-system-arm make netcat-openbsd
```

## Збірка

```bash
cd /Users/taraskolts/Projects/STM32F4
make clean
make
```

Після збірки з’являться:

- `firmware.elf`
- `firmware.bin`

## Запуск

### Варіант 1: Інтерактивний UART через stdio

```bash
make run
```

Після старту з’явиться запрошення `>`. Вводьте команди й натискайте `Enter`.

### Варіант 2: TCP UART (зручно для скриптів)

У першому терміналі:

```bash
make run-tcp
```

QEMU відкриє порт `127.0.0.1:5555`.

У другому терміналі:

```bash
nc 127.0.0.1 5555
```

Або швидкий автотест:

```bash
printf 'led_on\nshow_adc\nhelp\nhelp show_adc\n' | nc 127.0.0.1 5555
```

## Очікуваний результат

При запуску:

```text
STM32F405 QEMU console (USART1 + NVIC RX)
Type a command and press Enter.
>
```

Приклад відповіді:

- `led_on` -> `OK: LED ON`
- `show_adc` -> рядок на кшталт `ADC1 DR=7 (12-bit, QEMU stm32f2xx-adc)` (значення залежить від емулятора) або `demo fallback`, якщо `DR=0`
- `help` -> список імен команд
- `help show_adc` -> текст довідки для `show_adc`
