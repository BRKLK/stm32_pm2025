#include <stdint.h>
#include <stm32f10x.h>

// SSD1306 pins
#define OLED_RES (1U << 2)  // PA2
#define OLED_DC  (1U << 3)  // PA3
#define OLED_CS  (1U << 4)  // PA4

// SPI1 pins:
// PA5 - SCK
// PA6 - MISO
// PA7 - MOSI

volatile uint8_t digit = 0U;

// =====================================
// Digits 0-9
// =====================================

static const uint8_t digits[10][5] = {
    {0x3E, 0x51, 0x49, 0x45, 0x3E}, // 0
    {0x00, 0x42, 0x7F, 0x40, 0x00}, // 1
    {0x42, 0x61, 0x51, 0x49, 0x46}, // 2
    {0x21, 0x41, 0x45, 0x4B, 0x31}, // 3
    {0x18, 0x14, 0x12, 0x7F, 0x10}, // 4
    {0x27, 0x45, 0x45, 0x45, 0x39}, // 5
    {0x3C, 0x4A, 0x49, 0x49, 0x30}, // 6
    {0x01, 0x71, 0x09, 0x05, 0x03}, // 7
    {0x36, 0x49, 0x49, 0x49, 0x36}, // 8
    {0x06, 0x49, 0x49, 0x29, 0x1E}  // 9
};

// =====================================
// Delay
// =====================================

void Delay_Init(void)
{
    SystemCoreClockUpdate();
}

void Delay_ms(uint32_t ms)
{
    if (ms == 0U) {
        return;
    }

    SysTick->LOAD = (SystemCoreClock / 1000U) - 1U;
    SysTick->VAL  = 0U;

    SysTick->CTRL = SysTick_CTRL_CLKSOURCE_Msk |
                    SysTick_CTRL_ENABLE_Msk;

    for (uint32_t i = 0U; i < ms; i++) {
        while ((SysTick->CTRL & SysTick_CTRL_COUNTFLAG_Msk) == 0U) {
        }
    }

    SysTick->CTRL = 0U;
}

// =====================================
// SPI1 initialization
// =====================================

void SPI1_Init(void)
{
    RCC->APB2ENR |= RCC_APB2ENR_IOPAEN |
                    RCC_APB2ENR_AFIOEN |
                    RCC_APB2ENR_SPI1EN;

    uint32_t crl = GPIOA->CRL;

    crl &= ~(GPIO_CRL_CNF2 | GPIO_CRL_MODE2 |
             GPIO_CRL_CNF3 | GPIO_CRL_MODE3 |
             GPIO_CRL_CNF4 | GPIO_CRL_MODE4 |
             GPIO_CRL_CNF5 | GPIO_CRL_MODE5 |
             GPIO_CRL_CNF6 | GPIO_CRL_MODE6 |
             GPIO_CRL_CNF7 | GPIO_CRL_MODE7);

    // PA2, PA3, PA4: Output Push-Pull
    // PA5, PA7: Alternate Function Push-Pull
    // PA6: Floating Input
    crl |= GPIO_CRL_MODE2_1 | GPIO_CRL_MODE3_1 | GPIO_CRL_MODE4_1 |
           GPIO_CRL_MODE5_1 | GPIO_CRL_CNF5_1 |
           GPIO_CRL_CNF6_0  |
           GPIO_CRL_MODE7_1 | GPIO_CRL_CNF7_1;

    GPIOA->CRL = crl;

    GPIOA->BSRR = OLED_CS | OLED_RES;
    GPIOA->BRR  = OLED_DC;

    SPI1->CR1 = 0U;
    SPI1->CR2 = 0U;

    // Master, 8-bit, Mode 0, Software NSS
    // Baud rate = PCLK2 / 16
    SPI1->CR1 = SPI_CR1_MSTR |
                SPI_CR1_SSM  |
                SPI_CR1_SSI  |
                SPI_CR1_BR_1 |
                SPI_CR1_BR_0;

    SPI1->CR1 |= SPI_CR1_SPE;
}

// =====================================
// SPI1 write
// =====================================

void SPI1_Write(uint8_t data)
{
    while ((SPI1->SR & SPI_SR_TXE) == 0U) {
    }

    *(__IO uint8_t *)&SPI1->DR = data;

    while ((SPI1->SR & SPI_SR_RXNE) == 0U) {
    }

    (void)*(__IO uint8_t *)&SPI1->DR;

    while ((SPI1->SR & SPI_SR_BSY) != 0U) {
    }
}

// =====================================
// SSD1306 command / data
// =====================================

static void SSD1306_SendByte(uint8_t is_data, uint8_t value)
{
    if (is_data != 0U) {
        GPIOA->BSRR = OLED_DC;
    } else {
        GPIOA->BRR = OLED_DC;
    }

    GPIOA->BRR = OLED_CS;
    SPI1_Write(value);
    GPIOA->BSRR = OLED_CS;
}

void SSD1306_Command(uint8_t command)
{
    SSD1306_SendByte(0U, command);
}

void SSD1306_Data(uint8_t data)
{
    SSD1306_SendByte(1U, data);
}

static void SSD1306_SetPageCol(uint8_t page, uint8_t col)
{
    SSD1306_Command((uint8_t)(0xB0U | (page & 0x07U)));
    SSD1306_Command((uint8_t)(0x00U | (col & 0x0FU)));
    SSD1306_Command((uint8_t)(0x10U | ((col >> 4U) & 0x0FU)));
}

// =====================================
// SSD1306 initialization
// =====================================

void SSD1306_Init(void)
{
    static const uint8_t init_sequence[] = {
        0xAEU,        // Display OFF
        0xD5U, 0x80U, // Clock divide
        0xA8U, 0x3FU, // Multiplex 64
        0xD3U, 0x00U, // Display offset
        0x40U,        // Start line
        0x8DU, 0x14U, // Charge pump ON
        0x20U, 0x02U, // Page addressing mode
        0xA1U,        // Segment remap
        0xC8U,        // COM scan direction
        0xDAU, 0x12U, // COM pins
        0x81U, 0x7FU, // Contrast
        0xD9U, 0xF1U, // Pre-charge
        0xDBU, 0x40U, // VCOMH
        0xA4U,        // Normal display RAM
        0xA6U,        // Normal colors
        0x2EU,        // Deactivate scroll
        0xAFU         // Display ON
    };

    // Hardware reset
    GPIOA->BRR = OLED_RES;
    Delay_ms(20U);

    GPIOA->BSRR = OLED_RES;
    Delay_ms(20U);

    for (uint32_t i = 0U; i < sizeof(init_sequence); i++) {
        SSD1306_Command(init_sequence[i]);
    }
}

// =====================================
// Clear display
// =====================================

void SSD1306_Clear(void)
{
    for (uint8_t page = 0U; page < 8U; page++) {
        SSD1306_SetPageCol(page, 0U);

        for (uint8_t x = 0U; x < 128U; x++) {
            SSD1306_Data(0x00U);
        }
    }
}

// =====================================
// Draw digit (40x56 pixels)
// =====================================

void SSD1306_DrawDigit(uint8_t number)
{
    if (number > 9U) {
        return;
    }

    for (uint8_t page = 0U; page < 7U; page++) {
        // Start column = 44
        SSD1306_SetPageCol(page, 44U);

        for (uint8_t col = 0U; col < 5U; col++) {
            uint8_t pixel = ((digits[number][col] & (1U << page)) != 0U) ? 0xFFU : 0x00U;

            for (uint8_t i = 0U; i < 8U; i++) {
                SSD1306_Data(pixel);
            }
        }
    }
}

// =====================================
// TIM1 initialization (1 second)
// =====================================

void TIM1_Init(void)
{
    // Enable TIM1 clock
    RCC->APB2ENR |= RCC_APB2ENR_TIM1EN;

    TIM1->CR1  = 0U;
    TIM1->DIER = 0U;

    // Calculate TIM1 clock frequency
    uint32_t ppre2 = (RCC->CFGR & RCC_CFGR_PPRE2) >> 11U;
    uint32_t timerClock = SystemCoreClock;

    if (ppre2 >= 4U) {
        uint32_t divider = 1U << (ppre2 - 3U);
        timerClock = (SystemCoreClock / divider) * 2U;
    }

    // Timer frequency = 10000 Hz, update event every 1 second
    TIM1->PSC = (uint16_t)((timerClock / 10000U) - 1U);
    TIM1->ARR = 10000U - 1U;

    TIM1->CNT = 0U;
    TIM1->RCR = 0U;

    // Load prescaler and clear flags
    TIM1->EGR = TIM_EGR_UG;
    TIM1->SR  = 0U;

    // Enable update interrupt
    TIM1->DIER |= TIM_DIER_UIE;

    // Enable interrupt in NVIC
    NVIC_ClearPendingIRQ(TIM1_UP_IRQn);
    NVIC_EnableIRQ(TIM1_UP_IRQn);

    // Start timer
    TIM1->CR1 |= TIM_CR1_CEN;
}

// =====================================
// TIM1 interrupt handler
// =====================================

void TIM1_UP_IRQHandler(void)
{
    if ((TIM1->SR & TIM_SR_UIF) != 0U) {
        // Clear interrupt flag
        TIM1->SR &= ~TIM_SR_UIF;

        // Increment digit (0..9)
        uint8_t next = (uint8_t)(digit + 1U);
        digit = (next >= 10U) ? 0U : next;

        // Update display
        SSD1306_DrawDigit(digit);
    }
}

// =====================================
// Main
// =====================================

int __attribute__((noreturn)) main(void)
{
    Delay_Init();
    SPI1_Init();

    Delay_ms(100U);

    SSD1306_Init();
    SSD1306_Clear();

    // Display initial digit
    SSD1306_DrawDigit(0U);

    // Start timer
    TIM1_Init();

    for (;;) {
        __NOP();
    }
}