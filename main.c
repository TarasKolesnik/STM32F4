/*
 * Bare-metal console: USART1 RX via NVIC interrupt, line-based commands.
 * Target: QEMU olimex-stm32-h405 (USART1 @ 0x40011000, IRQ 37 -> chardev serial0).
 */
#include <stdint.h>
#include <stddef.h>

#define RCC_BASE         0x40023800UL
#define RCC_APB2ENR      (*(volatile uint32_t *)(RCC_BASE + 0x44U))
#define RCC_APB2_USART1  (1U << 14)
#define RCC_APB2_ADC1    (1U << 8)

#define USART1_BASE 0x40011000UL
#define USART_SR_RXNE (1U << 5)
#define USART_CR1_UE  (1U << 13)
#define USART_CR1_TE  (1U << 3)
#define USART_CR1_RE  (1U << 2)
#define USART_CR1_RXNEIE (1U << 5)

typedef struct {
    volatile uint32_t SR;
    volatile uint32_t DR;
    volatile uint32_t BRR;
    volatile uint32_t CR1;
    volatile uint32_t CR2;
    volatile uint32_t CR3;
    volatile uint32_t GTPR;
} USART_TypeDef;

#define USART1 ((USART_TypeDef *)USART1_BASE)

/* ADC1 — QEMU stm32f405-soc @ 0x40012000; DR read needs ADON+SWSTART (see hw/adc/stm32f2xx_adc.c) */
#define ADC1_BASE       0x40012000UL
#define ADC1_CR2        (*(volatile uint32_t *)(ADC1_BASE + 0x08U))
#define ADC1_DR         (*(volatile uint32_t *)(ADC1_BASE + 0x4CU))
#define ADC_CR2_ADON    (1U << 0)
#define ADC_CR2_SWSTART (1U << 30)

#define NVIC_ISER_BASE 0xE000E100UL
#define USART1_IRQn    37

#define DEMO_ADC_FALLBACK 1234U

extern uint32_t _sidata;
extern uint32_t _sdata;
extern uint32_t _edata;
extern uint32_t _sbss;
extern uint32_t _ebss;

#define RX_FIFO_SIZE 256U
static volatile uint8_t s_rx_fifo[RX_FIFO_SIZE];
static volatile uint32_t s_rx_head;
static volatile uint32_t s_rx_tail;

void startup_init(void)
{
    uint32_t *src = &_sidata;
    uint32_t *dst = &_sdata;
    while (dst < &_edata) {
        *dst++ = *src++;
    }
    for (dst = &_sbss; dst < &_ebss; ) {
        *dst++ = 0U;
    }
}

static void enable_cpu_irq(void)
{
    __asm volatile("cpsie i" ::: "memory");
}

static void usart_put_char(char c)
{
    while (!(USART1->SR & (1U << 7))) { /* TXE */
    }
    USART1->DR = (uint32_t)(uint8_t)c;
}

static void usart_puts(const char *s)
{
    while (*s) {
        usart_put_char(*s++);
    }
}

static void usart_put_uint32(uint32_t v)
{
    char buf[11];
    uint32_t i = 0U;

    if (v == 0U) {
        usart_put_char('0');
        return;
    }
    while (v > 0U && i < (uint32_t)sizeof(buf)) {
        buf[i++] = (char)('0' + (v % 10U));
        v /= 10U;
    }
    while (i > 0U) {
        usart_put_char(buf[--i]);
    }
}

static int fifo_try_pop(uint8_t *out)
{
    if (s_rx_head == s_rx_tail) {
        return 0;
    }
    *out = s_rx_fifo[s_rx_tail];
    s_rx_tail = (s_rx_tail + 1U) % RX_FIFO_SIZE;
    return 1;
}

void USART1_IRQHandler(void)
{
    if (USART1->SR & USART_SR_RXNE) {
        uint8_t c = (uint8_t)(USART1->DR & 0xFFU);
        uint32_t h = s_rx_head;
        uint32_t next = (h + 1U) % RX_FIFO_SIZE;
        if (next != s_rx_tail) {
            s_rx_fifo[h] = c;
            s_rx_head = next;
        }
    }
}

static void usart1_init(void)
{
    RCC_APB2ENR |= RCC_APB2_USART1;

    USART1->BRR = 0x8B;
    USART1->CR1 = USART_CR1_UE | USART_CR1_TE | USART_CR1_RE | USART_CR1_RXNEIE;
}

static void nvic_enable_irq(uint32_t irqn)
{
    volatile uint32_t *iser = (volatile uint32_t *)(NVIC_ISER_BASE + (irqn / 32U) * 4U);
    *iser = 1U << (irqn % 32U);
}

static int str_eq(const char *a, const char *b)
{
    while (*a && *b) {
        if (*a++ != *b++) {
            return 0;
        }
    }
    return *a == *b;
}

static char *skip_ws(char *p)
{
    while (*p == ' ' || *p == '\t') {
        p++;
    }
    return p;
}

/* Розбиває рядок на перше слово та решту; змінює вміст (пробіл після cmd -> '\0'). */
static void parse_cmd_arg(char *line, char **cmd_out, char **arg_out)
{
    char *p = skip_ws(line);
    *cmd_out = p;
    while (*p != '\0' && *p != ' ' && *p != '\t') {
        p++;
    }
    if (*p != '\0') {
        *p++ = '\0';
        *arg_out = skip_ws(p);
    } else {
        *arg_out = p;
    }
}

typedef struct {
    const char *name;
    const char *blurb;
} cmd_help_entry_t;

static const cmd_help_entry_t s_cmd_help[] = {
    {"led_on", "Демо: повідомлення «LED ON» (немає реального GPIO в QEMU)."},
    {"led_off", "Демо: повідомлення «LED OFF»."},
    {"show_adc", "Читає ADC1->DR (QEMU: SWSTART+ADON); якщо 0 — демо-значення."},
    {"help", "help — список команд; help <cmd> — опис однієї команди."},
};

#define ARRAY_COUNT(a) (sizeof(a) / sizeof((a)[0]))

static void print_help_list(void)
{
    usart_puts("Доступні команди:\r\n");
    for (size_t i = 0; i < ARRAY_COUNT(s_cmd_help); i++) {
        usart_puts("  ");
        usart_puts(s_cmd_help[i].name);
        usart_puts("\r\n");
    }
    usart_puts("Деталі: help <cmd>   (наприклад: help show_adc)\r\n");
}

static void print_help_for(const char *name)
{
    for (size_t i = 0; i < ARRAY_COUNT(s_cmd_help); i++) {
        if (str_eq(name, s_cmd_help[i].name)) {
            usart_puts(s_cmd_help[i].name);
            usart_puts(": ");
            usart_puts(s_cmd_help[i].blurb);
            usart_puts("\r\n");
            return;
        }
    }
    usart_puts("ERR: немає довідки для '");
    usart_puts(name);
    usart_puts("'\r\n");
}

static void cmd_show_adc(void)
{
    RCC_APB2ENR |= RCC_APB2_ADC1;

    /* Модель QEMU: читання DR лише якщо вже виставлені ADON і SWSTART */
    ADC1_CR2 |= ADC_CR2_ADON;
    ADC1_CR2 |= ADC_CR2_SWSTART;
    uint32_t raw = ADC1_DR;

    if (raw == 0U) {
        usart_puts("ADC1: ");
        usart_put_uint32(DEMO_ADC_FALLBACK);
        usart_puts(" (demo fallback, DR=0)\r\n");
        return;
    }

    usart_puts("ADC1 DR=");
    usart_put_uint32(raw & 0xFFFU);
    usart_puts(" (12-bit, QEMU stm32f2xx-adc)\r\n");
}

#define LINE_CAP 80U
static char s_line[LINE_CAP];
static uint32_t s_line_len;

static void process_line(void)
{
    char *cmd;
    char *arg;

    if (s_line_len == 0U) {
        return;
    }
    s_line[s_line_len] = '\0';

    parse_cmd_arg(s_line, &cmd, &arg);

    if (cmd[0] == '\0') {
        return;
    }

    if (str_eq(cmd, "help")) {
        if (arg[0] == '\0') {
            print_help_list();
        } else {
            print_help_for(arg);
        }
        return;
    }

    if (str_eq(cmd, "led_on")) {
        usart_puts("OK: LED ON\r\n");
        return;
    }
    if (str_eq(cmd, "led_off")) {
        usart_puts("OK: LED OFF\r\n");
        return;
    }
    if (str_eq(cmd, "show_adc")) {
        cmd_show_adc();
        return;
    }

    usart_puts("ERR: unknown command (try: help)\r\n");
}

int main(void)
{
    usart1_init();
    nvic_enable_irq(USART1_IRQn);
    enable_cpu_irq();

    usart_puts("\r\nSTM32F405 QEMU console (USART1 + NVIC RX)\r\n");
    usart_puts("Type a command and press Enter. Try: help\r\n> ");

    for (;;) {
        uint8_t c;
        if (!fifo_try_pop(&c)) {
            __asm volatile("wfi");
            continue;
        }

        if (c == '\r' || c == '\n') {
            usart_puts("\r\n");
            process_line();
            s_line_len = 0U;
            usart_puts("> ");
            continue;
        }

        if (c == '\b' || c == 0x7F) {
            if (s_line_len > 0U) {
                s_line_len--;
                usart_puts("\b \b");
            }
            continue;
        }

        if (s_line_len + 1U < LINE_CAP) {
            s_line[s_line_len++] = (char)c;
            usart_put_char((char)c);
        }
    }
}
