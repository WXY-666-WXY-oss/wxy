/**
 ******************************************************************************
 * @file    bsp.c
 * @brief   板级硬件抽象层实现（STM32F10x SPL）
 ******************************************************************************
 */
#include "bsp.h"

/* 把 LED 编号映射到端口位 */
static const uint16_t ledPins[3] = { LED0_PIN, LED1_PIN, LED2_PIN };
static const uint16_t keyPins[KEY_COUNT] = { KEY0_PIN, KEY1_PIN, KEY2_PIN };

/*******************************************************************************
 * @brief  初始化全部板级外设（在调度器启动之前调用）
 *******************************************************************************/
void BSP_Init(void)
{
    GPIO_InitTypeDef gpio;
    USART_InitTypeDef usart;

    /* 中断优先级分组：FreeRTOS Cortex-M3 端口要求全部 4 位用于抢占优先级 */
    NVIC_PriorityGroupConfig(NVIC_PriorityGroup_4);

    /* 开启时钟 */
    RCC_APB2PeriphClockCmd(LED_CLK | BEEP_CLK | KEY_CLK | DHT11_CLK |
                           DEBUG_USART_GPIO_CLK, ENABLE);
    RCC_APB2PeriphClockCmd(DEBUG_USART_CLK, ENABLE);

    /* LED：推挽输出，默认熄灭 */
    gpio.GPIO_Pin = LED0_PIN | LED1_PIN | LED2_PIN;
    gpio.GPIO_Mode = GPIO_Mode_Out_PP;
    gpio.GPIO_Speed = GPIO_Speed_2MHz;
    GPIO_Init(LED_PORT, &gpio);
#if LED_ACTIVE_LOW
    GPIO_SetBits(LED_PORT, LED0_PIN | LED1_PIN | LED2_PIN);
#else
    GPIO_ResetBits(LED_PORT, LED0_PIN | LED1_PIN | LED2_PIN);
#endif

    /* 蜂鸣器：推挽输出，默认关闭 */
    gpio.GPIO_Pin = BEEP_PIN;
    GPIO_Init(BEEP_PORT, &gpio);
#if BEEP_ACTIVE_LEVEL
    GPIO_ResetBits(BEEP_PORT, BEEP_PIN);
#else
    GPIO_SetBits(BEEP_PORT, BEEP_PIN);
#endif

    /* 按键：上拉/浮空输入（外部按键接 VCC 时用浮空或下拉） */
    gpio.GPIO_Pin = KEY0_PIN | KEY1_PIN | KEY2_PIN;
    gpio.GPIO_Mode = GPIO_Mode_IN_FLOATING;
    GPIO_Init(KEY_PORT, &gpio);

    /* DHT11 数据脚：初始为推挽输出高电平 */
    gpio.GPIO_Pin = DHT11_PIN;
    gpio.GPIO_Mode = GPIO_Mode_Out_PP;
    gpio.GPIO_Speed = GPIO_Speed_2MHz;
    GPIO_Init(DHT11_PORT, &gpio);
    GPIO_SetBits(DHT11_PORT, DHT11_PIN);

    /* USART1 TX: 复用推挽输出 */
    gpio.GPIO_Pin = DEBUG_USART_TX_PIN;
    gpio.GPIO_Mode = GPIO_Mode_AF_PP;
    gpio.GPIO_Speed = GPIO_Speed_10MHz;
    GPIO_Init(DEBUG_USART_TX_PORT, &gpio);
    /* USART1 RX: 浮空输入 */
    gpio.GPIO_Pin = DEBUG_USART_RX_PIN;
    gpio.GPIO_Mode = GPIO_Mode_IN_FLOATING;
    GPIO_Init(DEBUG_USART_RX_PORT, &gpio);

    usart.USART_BaudRate = DEBUG_USART_BAUDRATE;
    usart.USART_WordLength = USART_WordLength_8b;
    usart.USART_StopBits = USART_StopBits_1;
    usart.USART_Parity = USART_Parity_No;
    usart.USART_HardwareFlowControl = USART_HardwareFlowControl_None;
    usart.USART_Mode = USART_Mode_Tx | USART_Mode_Rx;
    USART_Init(DEBUG_USART, &usart);
    USART_Cmd(DEBUG_USART, ENABLE);

    /* DWT 周期计数器（DHT11 精确延时用） */
    BSP_Delay_us_Init();
}

/*--------------------------------- LED ---------------------------------------*/
void BSP_LED_On(uint8_t led)
{
    if (led >= 3) return;
#if LED_ACTIVE_LOW
    GPIO_ResetBits(LED_PORT, ledPins[led]);
#else
    GPIO_SetBits(LED_PORT, ledPins[led]);
#endif
}

void BSP_LED_Off(uint8_t led)
{
    if (led >= 3) return;
#if LED_ACTIVE_LOW
    GPIO_SetBits(LED_PORT, ledPins[led]);
#else
    GPIO_ResetBits(LED_PORT, ledPins[led]);
#endif
}

void BSP_LED_Toggle(uint8_t led)
{
    if (led >= 3) return;
    /* 翻转输出电平即可，亮/灭逻辑由 LED_ACTIVE_LOW 统一处理 */
    if (GPIO_ReadOutputDataBit(LED_PORT, ledPins[led]) == Bit_SET)
        GPIO_ResetBits(LED_PORT, ledPins[led]);
    else
        GPIO_SetBits(LED_PORT, ledPins[led]);
}

/*-------------------------------- 蜂鸣器 --------------------------------------*/
void BSP_Beep_On(void)
{
#if BEEP_ACTIVE_LEVEL
    GPIO_SetBits(BEEP_PORT, BEEP_PIN);
#else
    GPIO_ResetBits(BEEP_PORT, BEEP_PIN);
#endif
}

void BSP_Beep_Off(void)
{
#if BEEP_ACTIVE_LEVEL
    GPIO_ResetBits(BEEP_PORT, BEEP_PIN);
#else
    GPIO_SetBits(BEEP_PORT, BEEP_PIN);
#endif
}

void BSP_Beep_Toggle(void)
{
    if (GPIO_ReadOutputDataBit(BEEP_PORT, BEEP_PIN) == Bit_SET)
        BSP_Beep_Off();
    else
        BSP_Beep_On();
}

/*--------------------------------- 按键 ---------------------------------------*/
uint8_t BSP_Key_Read(uint8_t key)
{
    if (key >= KEY_COUNT) return 0;
#if KEY_ACTIVE_LEVEL
    return GPIO_ReadInputDataBit(KEY_PORT, keyPins[key]) == Bit_SET ? 1 : 0;
#else
    return GPIO_ReadInputDataBit(KEY_PORT, keyPins[key]) == Bit_RESET ? 1 : 0;
#endif
}

/*-------------------------------- 串口 ----------------------------------------*/
void BSP_USART_SendChar(uint8_t ch)
{
    while (USART_GetFlagStatus(DEBUG_USART, USART_FLAG_TXE) == RESET);
    USART_SendData(DEBUG_USART, ch);
}

void BSP_USART_SendString(const char *str)
{
    while (*str != '\0')
        BSP_USART_SendChar((uint8_t)(*str++));
}

/*-------------------------------- DHT11 ---------------------------------------*/
void BSP_DHT11_IO_Out(void)
{
    GPIO_InitTypeDef gpio;
    gpio.GPIO_Pin = DHT11_PIN;
    gpio.GPIO_Mode = GPIO_Mode_Out_PP;
    gpio.GPIO_Speed = GPIO_Speed_2MHz;
    GPIO_Init(DHT11_PORT, &gpio);
}

void BSP_DHT11_IO_In(void)
{
    GPIO_InitTypeDef gpio;
    gpio.GPIO_Pin = DHT11_PIN;
    gpio.GPIO_Mode = GPIO_Mode_IN_FLOATING;
    GPIO_Init(DHT11_PORT, &gpio);
}

void BSP_DHT11_Write(uint8_t level)
{
    if (level) GPIO_SetBits(DHT11_PORT, DHT11_PIN);
    else       GPIO_ResetBits(DHT11_PORT, DHT11_PIN);
}

uint8_t BSP_DHT11_Read(void)
{
    return GPIO_ReadInputDataBit(DHT11_PORT, DHT11_PIN) == Bit_SET ? 1 : 0;
}

/*------------------------- 基于 DWT 的 us 延时 ---------------------------------*/
void BSP_Delay_us_Init(void)
{
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CYCCNT = 0;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
}

void BSP_Delay_us(uint32_t us)
{
    uint32_t start = DWT->CYCCNT;
    uint32_t ticks = us * (SystemCoreClock / 1000000UL);

    while ((DWT->CYCCNT - start) < ticks);
}
