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
    // Enable GPIOA, AFIO and SPI1 clocks
    RCC->APB2ENR |= RCC_APB2ENR_IOPAEN |
                    RCC_APB2ENR_AFIOEN |
                    RCC_APB2ENR_SPI1EN;

    // Configure PA2-PA7 in a single read-modify-write
    uint32_t crl = GPIOA->CRL;

    crl &= ~(GPIO_CRL_CNF2 | GPIO_CRL_MODE2 |
             GPIO_CRL_CNF3 | GPIO_CRL_MODE3 |
             GPIO_CRL_CNF4 | GPIO_CRL_MODE4 |
             GPIO_CRL_CNF5 | GPIO_CRL_MODE5 |
             GPIO_CRL_CNF6 | GPIO_CRL_MODE6 |
             GPIO_CRL_CNF7 | GPIO_CRL_MODE7);

    // PA2, PA3, PA4: Output Push-Pull, 2 MHz
    // PA5 (SCK), PA7 (MOSI): Alternate Function Push-Pull, 2 MHz
    // PA6 (MISO): Floating Input
    crl |= GPIO_CRL_MODE2_1 | GPIO_CRL_MODE3_1 | GPIO_CRL_MODE4_1 |
           GPIO_CRL_MODE5_1 | GPIO_CRL_CNF5_1 |
           GPIO_CRL_CNF6_0  |
           GPIO_CRL_MODE7_1 | GPIO_CRL_CNF7_1;

    GPIOA->CRL = crl;

    // Initial pin states
    GPIOA->BSRR = OLED_CS | OLED_RES;
    GPIOA->BRR  = OLED_DC;

    // Disable SPI before configuration
    SPI1->CR1 = 0U;
    SPI1->CR2 = 0U;

    // Master, 8-bit, Mode 0, Software NSS, Baud rate = PCLK2 / 16
    SPI1->CR1 = SPI_CR1_MSTR  |
                SPI_CR1_SSM   |
                SPI_CR1_SSI   |
                SPI_CR1_BR_1  |
                SPI_CR1_BR_0;

    // Enable SPI1
    SPI1->CR1 |= SPI_CR1_SPE;
}

// =====================================
// SPI1 transfer / write / read
// =====================================

static uint8_t SPI1_Transfer(uint8_t data)
{
    while ((SPI1->SR & SPI_SR_TXE) == 0U) {
    }

    *(__IO uint8_t *)&SPI1->DR = data;

    while ((SPI1->SR & SPI_SR_RXNE) == 0U) {
    }

    uint8_t received = *(__IO uint8_t *)&SPI1->DR;

    while ((SPI1->SR & SPI_SR_BSY) != 0U) {
    }

    return received;
}

void SPI1_Write(uint8_t data)
{
    (void)SPI1_Transfer(data);
}

uint8_t SPI1_Read(void)
{
    return SPI1_Transfer(0xFFU);
}

// =====================================
// SSD1306 command / data
// =====================================

static void SSD1306_SendByte(uint8_t is_data, uint8_t value)
{
    if (is_data != 0U) {
        GPIOA->BSRR = OLED_DC; // Data mode
    } else {
        GPIOA->BRR = OLED_DC;  // Command mode
    }

    GPIOA->BRR = OLED_CS;      // Select display
    SPI1_Write(value);
    GPIOA->BSRR = OLED_CS;     // Deselect display
}

void SSD1306_Command(uint8_t command)
{
    SSD1306_SendByte(0U, command);
}

void SSD1306_Data(uint8_t data)
{
    SSD1306_SendByte(1U, data);
}

// =====================================
// SSD1306 initialization
// =====================================

void SSD1306_Init(void)
{
    static const uint8_t init_sequence[] = {
        0xAEU,       // Display OFF
        0xD5U, 0x80U,// Clock divide
        0xA8U, 0x3FU,// Multiplex 64
        0xD3U, 0x00U,// Display offset
        0x40U,       // Start line
        0x8DU, 0x14U,// Charge pump ON
        0x20U, 0x02U,// Page addressing mode
        0xA1U,       // Segment remap
        0xC8U,       // COM scan direction
        0xDAU, 0x12U,// COM pins
        0x81U, 0x7FU,// Contrast
        0xD9U, 0xF1U,// Pre-charge
        0xDBU, 0x40U,// VCOMH
        0xA4U,       // Normal display RAM
        0xA6U,       // Normal colors
        0x2EU,       // Deactivate scroll
        0xAFU        // Display ON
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
// Draw chessboard 8x8
// =====================================

void SSD1306_DrawChessboard(void)
{
    // Display: 128x64 pixels
    // Each square: 16x8 pixels
    for (uint8_t page = 0U; page < 8U; page++) {
        SSD1306_Command((uint8_t)(0xB0U | page)); // Select page
        SSD1306_Command(0x00U);                   // Column lower nibble
        SSD1306_Command(0x10U);                   // Column higher nibble

        for (uint8_t col = 0U; col < 128U; col++) {
            uint8_t is_white = (uint8_t)(((col >> 4U) + page) & 1U);
            SSD1306_Data(is_white ? 0xFFU : 0x00U);
        }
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
    SSD1306_DrawChessboard();

    for (;;) {
        __NOP();
    }
}