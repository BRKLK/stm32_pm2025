#include <stdint.h>
#include <stm32f10x.h>

#define UART_BAUDRATE 1200U

typedef struct {
    int32_t a;
    int32_t b;
    char operation;
    uint8_t hasA;
    uint8_t hasB;
    uint8_t negativeA;
    uint8_t negativeB;
    uint8_t error;
} CalcState;

// UART initialization
void UART_Init(void)
{
    SystemCoreClockUpdate();

    RCC->APB2ENR |= RCC_APB2ENR_IOPAEN |
                    RCC_APB2ENR_AFIOEN |
                    RCC_APB2ENR_USART1EN;

    uint32_t crh = GPIOA->CRH;

    crh &= ~(GPIO_CRH_MODE9  |
             GPIO_CRH_CNF9   |
             GPIO_CRH_MODE10 |
             GPIO_CRH_CNF10);

    crh |= GPIO_CRH_MODE9_1 |
           GPIO_CRH_CNF9_1  |
           GPIO_CRH_CNF10_0;

    GPIOA->CRH = crh;

    uint32_t ppre2 = (RCC->CFGR & RCC_CFGR_PPRE2) >> 11U;
    uint32_t pclk2 = SystemCoreClock;

    if (ppre2 >= 4U) {
        pclk2 >>= (ppre2 - 3U);
    }

    USART1->CR1 = 0U;
    USART1->CR2 = 0U;
    USART1->CR3 = 0U;

    USART1->BRR = (pclk2 + (UART_BAUDRATE / 2U)) / UART_BAUDRATE;

    USART1->CR1 = USART_CR1_UE |
                  USART_CR1_TE |
                  USART_CR1_RE;
}

// Send character
void UART_SendChar(char c)
{
    while ((USART1->SR & USART_SR_TXE) == 0U) {
    }

    USART1->DR = (uint8_t)c;
}

// Send string
void UART_SendString(const char *str)
{
    for (; *str != '\0'; str++) {
        UART_SendChar(*str);
    }
}

// Receive one character
char UART_ReceiveChar(void)
{
    while ((USART1->SR & USART_SR_RXNE) == 0U) {
    }

    return (char)(USART1->DR & 0xFFU);
}

// Send integer
void UART_SendInt(int32_t number)
{
    char buffer[12];
    uint32_t index = 0U;
    uint32_t value;

    if (number < 0) {
        UART_SendChar('-');
        value = 0U - (uint32_t)number;
    } else {
        value = (uint32_t)number;
    }

    do {
        buffer[index++] = (char)('0' + (value % 10U));
        value /= 10U;
    } while (value != 0U);

    for (uint32_t i = index; i > 0U; i--) {
        UART_SendChar(buffer[i - 1U]);
    }
}

// Reset calculator state
static void Calc_Reset(CalcState *state)
{
    state->a         = 0;
    state->b         = 0;
    state->operation = 0;
    state->hasA      = 0U;
    state->hasB      = 0U;
    state->negativeA = 0U;
    state->negativeB = 0U;
    state->error     = 0U;
}

// Append digit with overflow check
static void Calc_AppendDigit(int32_t *operand, uint8_t *has_operand, uint8_t *error, int32_t digit)
{
    if (*operand > ((INT32_MAX - digit) / 10)) {
        *error = 1U;
    } else {
        *operand = (*operand * 10) + digit;
        *has_operand = 1U;
    }
}

// Evaluate expression and print result
static void Calc_Evaluate(const CalcState *state)
{
    UART_SendString("\r\n");

    if ((state->error != 0U) || (state->hasA == 0U) ||
        (state->hasB == 0U) || (state->operation == 0)) {
        UART_SendString("Error: invalid expression\r\n");
        return;
    }

    int32_t a = (state->negativeA != 0U) ? -state->a : state->a;
    int32_t b = (state->negativeB != 0U) ? -state->b : state->b;
    int64_t result = 0;

    switch (state->operation) {
        case '+':
            result = (int64_t)a + (int64_t)b;
            break;

        case '-':
            result = (int64_t)a - (int64_t)b;
            break;

        case '*':
            result = (int64_t)a * (int64_t)b;
            break;

        case '/':
            if (b == 0) {
                UART_SendString("Error: division by zero\r\n");
                return;
            }
            result = (int64_t)(a / b);
            break;

        default:
            return;
    }

    if ((result > INT32_MAX) || (result < INT32_MIN)) {
        UART_SendString("Error: integer overflow\r\n");
    } else {
        UART_SendString("Result: ");
        UART_SendInt((int32_t)result);
        UART_SendString("\r\n");
    }
}

// Main
int __attribute__((noreturn)) main(void)
{
    CalcState state;
    Calc_Reset(&state);

    UART_Init();

    UART_SendString("\r\nSTM32 UART Calculator\r\n");
    UART_SendString("Send one character at a time\r\n");
    UART_SendString("Press = to calculate\r\n");
    UART_SendString("Press C to clear\r\n\r\n");
    UART_SendString("> ");

    for (;;) {
        char c = UART_ReceiveChar();

        // Ignore line endings and spaces
        if ((c == '\r') || (c == '\n') || (c == ' ')) {
            continue;
        }

        // Clear calculator
        if ((c == 'C') || (c == 'c')) {
            Calc_Reset(&state);
            UART_SendString("\r\nCleared\r\n> ");
            continue;
        }

        // Display received character
        UART_SendChar(c);

        // Read digit
        if ((c >= '0') && (c <= '9')) {
            if (state.error == 0U) {
                int32_t digit = (int32_t)(c - '0');

                if (state.operation == 0) {
                    Calc_AppendDigit(&state.a, &state.hasA, &state.error, digit);
                } else {
                    Calc_AppendDigit(&state.b, &state.hasB, &state.error, digit);
                }
            }
        }
        // Read operation
        else if ((c == '+') || (c == '-') || (c == '*') || (c == '/')) {
            if ((c == '-') && (state.hasA == 0U) && (state.operation == 0)) {
                state.negativeA = 1U;
            } else if ((c == '-') && (state.operation != 0) && (state.hasB == 0U)) {
                state.negativeB = 1U;
            } else if ((state.hasA != 0U) && (state.operation == 0)) {
                state.operation = c;
            } else {
                state.error = 1U;
            }
        }
        // Calculate result
        else if (c == '=') {
            Calc_Evaluate(&state);
            Calc_Reset(&state);
            UART_SendString("\r\n> ");
        }
        else {
            state.error = 1U;
        }
    }
}