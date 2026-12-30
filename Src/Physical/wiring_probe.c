/**
 * @file wiring_probe.c
 * @brief Measures the kit's wiring from inside the chip. wiring.py loads it into SRAM, so the
 *        firmware in Flash stays as it is, and reads the results over SWD.
 *
 * A bench tool, not firmware: it works on registers, because it has to put pins in states the HAL
 * drivers never use, such as PA5 charged through a weak pull and then let go. It touches only PA5 and
 * the I2C3, SPI4 and USART1 pins: the display and the gyroscope keep a pin's nonsense until the kit
 * loses power, so their lines stay alone. PA5 is not driven until the PC asks for it.
 */
#include <stdint.h>

#include "stm32f4xx.h"

#define MAGIC 0x31425057u /* "WPB1": the results are the probe's */
#define SCANS 40u
#define CURVE 48u
#define MHZ 168u

/** What the PC can ask for in results.command. */
enum { CMD_NONE, CMD_CAPACITOR, CMD_TONE };

/** Everything measured; wiring.py lists the same fields in the same order. */
typedef struct {
    uint32_t magic, finished;
    uint32_t crystal_ok, vdda_mv;
    uint32_t pa5_idle_mv, pa5_high_mv, pa5_low_mv; /* left alone; 1 ms after a charge up; after one down */
    uint32_t i2c_acks[128];                     /* answers in SCANS scans, by 7-bit address */
    uint32_t rtc_reads, rtc_bad, rtc_five_s_us;
    uint32_t rtc[7];                            /* its time registers */
    uint32_t eeprom_reads, eeprom_bad;
    uint32_t flash_id_up, flash_id_down;        /* JEDEC id with MISO pulled up, and down */
    uint32_t uart_bytes;
    volatile uint32_t command, tone_codes, tone_hz, tone_ms, commands_done;
    uint32_t step_base, step_us[CURVE], step_mv16[CURVE]; /* PA5 after a 0.3 V step, in 1/16 mV */
    uint32_t tone_low_mv, tone_high_mv, tone_vdda_mv;
} results_t;

__attribute__((section(".results"))) volatile results_t results;

enum { INPUT, OUTPUT, ALTERNATE, ANALOG };
enum { FLOATING, PULL_UP, PULL_DOWN };

/* ------------------------------------------------------------------ clock and pins */

/** @brief The cycle counter; it wraps after 25 s. */
static uint32_t now(void)
{
    return DWT->CYCCNT;
}

/** @brief Waits by the cycle counter. */
static void wait_us(uint32_t us)
{
    const uint32_t t0 = now();
    while (now() - t0 < us * MHZ) {}
}

/** @brief Sets a pin's mode and pull. */
static void pin(GPIO_TypeDef *g, uint32_t p, uint32_t mode, uint32_t pull)
{
    g->PUPDR = (g->PUPDR & ~(3u << (2u * p))) | pull << (2u * p);
    g->MODER = (g->MODER & ~(3u << (2u * p))) | mode << (2u * p);
}

/** @brief Drives a pin high or low; an open-drain one is only let go when high. */
static void drive(GPIO_TypeDef *g, uint32_t p, uint32_t high)
{
    g->BSRR = high ? 1u << p : 1u << (p + 16u);
}

/** @brief The level on a pin. */
static uint32_t level(GPIO_TypeDef *g, uint32_t p)
{
    return g->IDR >> p & 1u;
}

/** @brief 168 MHz from the 8 MHz crystal, or from the internal oscillator when it does not start. */
static void clock_start(void)
{
    RCC->APB1ENR |= RCC_APB1ENR_PWREN;
    PWR->CR |= PWR_CR_VOS;
    RCC->CR |= RCC_CR_HSEON;
    uint32_t tries = 2000000u;
    while (!(RCC->CR & RCC_CR_HSERDY) && --tries) {}
    results.crystal_ok = tries != 0;
    RCC->PLLCFGR = (tries ? 4u | RCC_PLLCFGR_PLLSRC_HSE : 8u) | 168u << 6 | 7u << 24;
    RCC->CR |= RCC_CR_PLLON;
    while (!(RCC->CR & RCC_CR_PLLRDY)) {}
    FLASH->ACR = FLASH_ACR_LATENCY_5WS;
    RCC->CFGR = RCC_CFGR_PPRE1_DIV4 | RCC_CFGR_PPRE2_DIV2 | RCC_CFGR_SW_PLL;
    while ((RCC->CFGR & RCC_CFGR_SWS) != RCC_CFGR_SWS_PLL) {}
}

/* ------------------------------------------------------------------ ADC */

/** @brief One conversion, 23 us; the pin must be in analog mode. */
static uint32_t adc(uint32_t channel)
{
    ADC1->SQR3 = channel;
    ADC1->CR2 |= ADC_CR2_SWSTART;
    while (!(ADC1->SR & ADC_SR_EOC)) {}
    return ADC1->DR;
}

/** @brief The supply in mV, from a reading of the internal reference (channel 17). */
static uint32_t supply_mv(uint32_t reading)
{
    return 3300u * *(const uint16_t *)0x1FFF7A2A / reading; /* factory reading at 3.3 V */
}

/** @brief An ADC code in mV. */
static uint32_t mv(uint32_t code)
{
    return code * results.vdda_mv / 4095u;
}

/** @brief PA5 averaged over n conversions, in 1/16 mV. */
static uint32_t pa5_mv16(uint32_t n)
{
    uint32_t sum = 0;
    for (uint32_t i = 0; i < n; ++i)
        sum += adc(5);
    return (uint32_t)((uint64_t)sum * results.vdda_mv * 16u / 4095u / n);
}

/** @brief Starts the ADC and measures the supply. */
static void adc_start(void)
{
    RCC->APB2ENR |= RCC_APB2ENR_ADC1EN;
    ADC->CCR = ADC_CCR_ADCPRE_0 | ADC_CCR_TSVREFE; /* 84 MHz / 4 */
    ADC1->SMPR1 = 0x07FFFFFFu;                     /* 480 cycles, for sources of high impedance */
    ADC1->SMPR2 = 0x3FFFFFFFu;
    ADC1->CR2 = ADC_CR2_ADON;
    wait_us(100);
    uint32_t sum = 0;
    adc(17);
    for (uint32_t i = 0; i < 64u; ++i)
        sum += adc(17);
    results.vdda_mv = supply_mv(sum / 64u);
}

/* ------------------------------------------------------------------ PA5, the speaker chain */

/** @brief Charges PA5 through a 40k pull for 20 us, lets go, and reads it 1 ms later. An open pin
 *         keeps the charge, an amplifier's input drains it. Too short to hear. */
static uint32_t charge(uint32_t pull)
{
    pin(GPIOA, 5, INPUT, pull);
    wait_us(20);
    pin(GPIOA, 5, ANALOG, FLOATING);
    wait_us(1000);
    return mv(adc(5));
}

/** @brief Looks at PA5 without driving it. */
static void look_at_pa5(void)
{
    pin(GPIOA, 5, ANALOG, FLOATING);
    wait_us(200000);
    results.pa5_idle_mv = pa5_mv16(64) / 16u;
    results.pa5_high_mv = charge(PULL_UP);
    wait_us(50000);
    results.pa5_low_mv = charge(PULL_DOWN);
}

/** @brief Turns DAC channel 2 on at 0 V. A code written before the enable leaves the pin undriven
 *         until the next write (seen on the kit), so it is written after. */
static void dac_start(uint32_t mode)
{
    RCC->APB1ENR |= RCC_APB1ENR_DACEN;
    pin(GPIOA, 5, ANALOG, FLOATING);
    DAC->CR = mode | DAC_CR_EN2;
    wait_us(20);
    DAC->DHR12R2 = 1;
    wait_us(20);
    DAC->DHR12R2 = 0;
}

/** @brief Steps PA5 by 0.3 V through the DAC's own 15k, output buffer off, and records it for 1 s.
 *         A capacitor in the amplifier's input shows as a slow last part of the curve. */
static void record_step(void)
{
    dac_start(DAC_CR_BOFF2);
    wait_us(500000);
    results.step_base = pa5_mv16(256);
    const uint32_t t0 = now();
    DAC->DHR12R2 = 420u;
    uint32_t at = 30;
    for (uint32_t i = 0; i < CURVE; ++i) {
        while ((now() - t0) / MHZ < at) {}
        results.step_us[i] = (now() - t0) / MHZ;
        /* Average over at most a tenth of the time gone by. */
        const uint32_t n = at / 230u;
        results.step_mv16[i] = pa5_mv16(n < 1u ? 1u : n > 64u ? 64u : n);
        at += at / 4u;
    }
    DAC->DHR12R2 = 0;
    wait_us(100000);
    DAC->CR = 0;
}

/** @brief Plays one tone around half the DAC's range, watching the pin and the supply. */
static void play_tone(void)
{
    static const int8_t SINE[32] = {0, 25, 49, 71, 90, 106, 117, 125, 127, 125, 117, 106, 90, 71, 49, 25,
                                    0, -25, -49, -71, -90, -106, -117, -125, -127, -125, -117, -106, -90, -71, -49, -25};
    dac_start(0);
    /* Up to the middle in 1.4 s, so the capacitor passes no thump. */
    for (uint32_t code = 0; code <= 2048u; ++code) {
        DAC->DHR12R2 = code;
        wait_us(700);
    }
    const uint32_t step = MHZ * 1000000u / (32u * results.tone_hz), fade = results.tone_hz * 32u / 20u;
    const uint32_t n = results.tone_ms * results.tone_hz / 1000u * 32u;
    uint32_t t = now(), reference = 0, low = 4095, high = 0;
    for (uint32_t i = 0; i < n; ++i) {
        const uint32_t e = i < fade ? i : n - i < fade ? n - i : fade;
        DAC->DHR12R2 = (uint32_t)(2048 + SINE[i % 32u] * (int32_t)results.tone_codes / 127 * (int32_t)e / (int32_t)fade);
        /* 3 and 33 share no factor with the 32 steps of a period, so every phase gets its turn. */
        if (i > 64u && i % 33u == 0) {
            const uint32_t code = adc(17);
            reference = code > reference ? code : reference;
        } else if (i > 64u && i % 3u == 0) {
            const uint32_t code = adc(5);
            low = code < low ? code : low;
            high = code > high ? code : high;
        }
        while (now() - t < step) {}
        t += step;
    }
    for (uint32_t code = 2048u; code > 0; --code) {
        DAC->DHR12R2 = code;
        wait_us(700);
    }
    DAC->CR = 0;
    results.tone_low_mv = mv(low);
    results.tone_high_mv = mv(high);
    /* The reference is fixed, so its highest reading marks the lowest supply. */
    results.tone_vdda_mv = supply_mv(reference);
}

/* ------------------------------------------------------------------ I2C3 on PA8 and PC9, 50 kHz */

/** @brief Clock line. A chip may hold it low to ask for time, so going high means waiting for it. */
static void scl(uint32_t high)
{
    drive(GPIOA, 8, high);
    const uint32_t t0 = now();
    while (high && !level(GPIOA, 8) && now() - t0 < 1000u * MHZ) {}
    wait_us(5);
}

/** @brief Data line. */
static void sda(uint32_t high)
{
    drive(GPIOC, 9, high);
    wait_us(5);
}

/** @brief START condition. */
static void i2c_start(void)
{
    sda(1);
    scl(1);
    sda(0);
    scl(0);
}

/** @brief STOP condition. */
static void i2c_stop(void)
{
    sda(0);
    scl(1);
    sda(1);
}

/** @brief Sends a byte; returns 1 when a chip acknowledged it. */
static uint32_t i2c_put(uint32_t byte)
{
    for (int32_t bit = 7; bit >= 0; --bit) {
        sda(byte >> bit & 1u);
        scl(1);
        scl(0);
    }
    sda(1);
    scl(1);
    const uint32_t ack = !level(GPIOC, 9);
    scl(0);
    return ack;
}

/** @brief Receives a byte, and acknowledges it unless it is the last. */
static uint32_t i2c_get(uint32_t last)
{
    uint32_t byte = 0;
    sda(1);
    for (uint32_t bit = 0; bit < 8u; ++bit) {
        scl(1);
        byte = byte << 1 | level(GPIOC, 9);
        scl(0);
    }
    sda(last);
    scl(1);
    scl(0);
    sda(1);
    return byte;
}

/** @brief Reads n bytes from an address of `width` bytes; returns 1 when the chip acknowledged all. */
static uint32_t i2c_read(uint32_t chip, uint32_t width, uint32_t from, uint32_t *out, uint32_t n)
{
    i2c_start();
    uint32_t ok = i2c_put(chip << 1);
    if (width == 2u)
        ok &= i2c_put(from >> 8);
    ok &= i2c_put(from & 0xFFu);
    i2c_start();
    ok &= i2c_put(chip << 1 | 1u);
    for (uint32_t i = 0; i < n; ++i)
        out[i] = i2c_get(i == n - 1u);
    i2c_stop();
    return ok;
}

/** @brief Counts which addresses answer, over SCANS scans. Each gets two calls: the kit's touch chip
 *         answers only every second one (measured over 32 calls in a row), probably because it goes
 *         to sleep by itself in between. */
static void scan_i2c(void)
{
    sda(1);
    scl(1);
    GPIOA->OTYPER |= 1u << 8;
    GPIOC->OTYPER |= 1u << 9;
    pin(GPIOA, 8, OUTPUT, FLOATING);
    pin(GPIOC, 9, OUTPUT, FLOATING);
    if (!level(GPIOA, 8) || !level(GPIOC, 9))
        return; /* a line is stuck low */
    /* Nine clocks and a stop take a chip that was left in the middle of a byte to its end. */
    for (uint32_t i = 0; i < 9u; ++i) {
        scl(0);
        scl(1);
    }
    i2c_stop();
    for (uint32_t scan = 0; scan < SCANS; ++scan) {
        for (uint32_t chip = 0x08; chip < 0x78u; ++chip) {
            uint32_t answer = 0;
            for (uint32_t call = 0; call < 2u && !answer; ++call) {
                i2c_start();
                answer = i2c_put(chip << 1);
                i2c_stop();
            }
            results.i2c_acks[chip] += answer;
        }
    }
}

/** @brief Five ticks of the RTC against the kit's crystal, in us; 0 when it does not tick. */
static uint32_t rtc_five_seconds(void)
{
    uint32_t seconds, last, ticks = 0, first = 0;
    const uint32_t t0 = now();
    i2c_read(0x68, 1, 0, &last, 1);
    while (now() - t0 < 7000000u * MHZ) {
        i2c_read(0x68, 1, 0, &seconds, 1);
        if (seconds == last)
            continue;
        last = seconds;
        if (++ticks == 1u)
            first = now();
        if (ticks == 6u)
            return (now() - first) / MHZ;
    }
    return 0;
}

/** @brief Reads the RTC and the EEPROM over and over, when they are there. */
static void read_i2c_chips(void)
{
    if (results.i2c_acks[0x68]) {
        uint32_t date[3], again[3], time[7];
        uint32_t bad = !i2c_read(0x68, 1, 0, time, 7);
        for (uint32_t i = 0; i < 7u; ++i)
            results.rtc[i] = time[i];
        /* Day, month and year stand still, so a change is a fault on the wire. */
        i2c_read(0x68, 1, 4, date, 3);
        for (uint32_t i = 0; i < 200u; ++i)
            bad += !i2c_read(0x68, 1, 4, again, 3) || again[0] != date[0] || again[1] != date[1] || again[2] != date[2];
        results.rtc_reads = 201u;
        results.rtc_bad = bad;
        results.rtc_five_s_us = rtc_five_seconds();
    }
    uint32_t chip = 0x50;
    while (chip < 0x58u && !results.i2c_acks[chip])
        ++chip;
    if (chip < 0x58u) {
        static uint32_t first[64], again[64];
        uint32_t bad = !i2c_read(chip, 2, 0, first, 64);
        for (uint32_t i = 0; i < 50u; ++i) {
            uint32_t differs = !i2c_read(chip, 2, 0, again, 64);
            for (uint32_t k = 0; k < 64u; ++k)
                differs |= first[k] != again[k];
            bad += differs;
        }
        results.eeprom_reads = 51u;
        results.eeprom_bad = bad;
    }
}

/* ------------------------------------------------------------------ SPI flash, wired as in Lab02 */

/** @brief Asks for the JEDEC id: SCK PE2, CS PE4, MISO PE5, MOSI PE6. Read only. With nothing on
 *         MISO the answer is just the pull. */
static uint32_t flash_id(uint32_t pull)
{
    uint32_t id = 0;
    drive(GPIOE, 4, 1);
    drive(GPIOE, 2, 0);
    drive(GPIOE, 6, 0);
    pin(GPIOE, 4, OUTPUT, FLOATING);
    pin(GPIOE, 2, OUTPUT, FLOATING);
    pin(GPIOE, 6, OUTPUT, FLOATING);
    pin(GPIOE, 5, INPUT, pull);
    wait_us(50);
    drive(GPIOE, 4, 0);
    for (uint32_t bit = 0; bit < 32u; ++bit) {
        drive(GPIOE, 6, bit < 8u ? 0x9Fu >> (7u - bit) & 1u : 0u);
        wait_us(2);
        drive(GPIOE, 2, 1);
        wait_us(2);
        if (bit >= 8u)
            id = id << 1 | level(GPIOE, 5);
        drive(GPIOE, 2, 0);
    }
    drive(GPIOE, 4, 1);
    for (uint32_t p = 2; p <= 6u; ++p)
        pin(GPIOE, p, INPUT, FLOATING);
    return id;
}

/* ------------------------------------------------------------------ USART1 to the ST-LINK */

/** @brief 921,600 baud, the Link's speed, on PA9 and PA10. */
static void uart_start(void)
{
    RCC->APB2ENR |= RCC_APB2ENR_USART1EN;
    GPIOA->AFR[1] = (GPIOA->AFR[1] & ~0xFF0u) | 0x770u;
    pin(GPIOA, 9, ALTERNATE, FLOATING);
    pin(GPIOA, 10, ALTERNATE, PULL_UP);
    USART1->BRR = 84000000u / 921600u;
    USART1->CR1 = USART_CR1_UE | USART_CR1_TE | USART_CR1_RE;
}

/** @brief Returns every byte with one bit changed, so a loop in the cable cannot pass for the kit. */
static void uart_answer(void)
{
    if (!(USART1->SR & USART_SR_RXNE))
        return;
    const uint32_t byte = USART1->DR;
    while (!(USART1->SR & USART_SR_TXE)) {}
    USART1->DR = byte ^ 0x20u;
    results.uart_bytes += 1;
}

/* ------------------------------------------------------------------ start */

/** @brief Measures once, then answers the PC. */
int main(void)
{
    for (uint32_t i = 0; i < sizeof results / 4u; ++i)
        ((volatile uint32_t *)&results)[i] = 0;
    RCC->AHB1ENR |= 0x7Fu;
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
    clock_start();
    results.magic = MAGIC;
    adc_start();
    look_at_pa5();
    scan_i2c();
    read_i2c_chips();
    results.flash_id_up = flash_id(PULL_UP);
    results.flash_id_down = flash_id(PULL_DOWN);
    uart_start();
    results.finished = 1;
    for (;;) {
        uart_answer();
        if (results.command == CMD_NONE)
            continue;
        if (results.command == CMD_CAPACITOR)
            record_step();
        else if (results.command == CMD_TONE)
            play_tone();
        /* Cleared at the end: the programmer reads its write back to check it. */
        results.command = CMD_NONE;
        results.commands_done += 1;
    }
}

extern uint32_t _estack;

/** @brief Entry point, set by the debugger: stack, FPU, main. */
__attribute__((naked, noreturn)) void Reset_Handler(void)
{
    __asm volatile("cpsid i\n ldr r0, =_estack\n msr msp, r0\n ldr r1, =0xE000ED88\n ldr r2, [r1]\n"
                   "orr r2, r2, #0xF00000\n str r2, [r1]\n dsb\n isb\n b main\n");
}

/** Stack and entry point, where wiring.py looks for them. */
__attribute__((section(".vectors"), used)) const void *const vectors[2] = {&_estack, Reset_Handler};
