/******************************************************************************
  * @file     main.c
  * @brief    五个示例合并版 —— 通过顶部的 DEMO_SELECT 宏选择运行哪一个
  *
  *   DEMO_KEY          原 key.c   —— K1/K2 双按钮 + RGB + TIM2 间断蜂鸣
  *   DEMO_RGB          原 rgb.c   —— RGB 七色流水灯
  *   DEMO_SOS          原 sos.c   —— 摩尔斯 SOS 求救蜂鸣
  *   DEMO_BEEP_TIM     原 main.c  —— TIM2 1ms 中断驱动的间断蜂鸣
  *   DEMO_KB_BEEP_TIM  【新增示例5】复位常响常亮 / K1灭LED / K2间断响(定时器)
  *   DEMO_LCD          【新增示例10】点亮 3.2 寸 LCD，纯英文界面显示温湿度/运行时间
  *
  * 用法：修改下面的 DEMO_SELECT 宏，只重新编译 main.c 即可切换示例。
  *      本文件同一时刻只编译一个 main()，不会产生多重定义。
  *      原 key.c / rgb.c / sos.c 保留在磁盘作为备份，不参与工程编译。
  *
  * 说明：示例 5 为本次新增，仅使用工程已有的 bsp_led / bsp_beep / bsp_key /
  *      bsp_tim 接口实现，未改动本文件夹中的任何其他文件。
  ******************************************************************************/
#include "stm32f10x.h"
#include "bsp_led.h"
#include "bsp_beep.h"
#include "bsp_key.h"
#include "bsp_tim.h"
#include "bsp_delay.h"
#include "bsp_lcd.h"

/*---------------------- 示例选择：改这一行即可切换 ----------------------*/
#define DEMO_KEY          1
#define DEMO_RGB          2
#define DEMO_SOS          3
#define DEMO_BEEP_TIM     4
#define DEMO_KB_BEEP_TIM  5   /* 本次新增：复位常响常亮 / K1灭LED / K2间断响 */
#define DEMO_USART_ECHO   6   /* 追加示例6：USART1 115200 中断回显（task06 实验） */
#define DEMO_RGB_SYSTICK  7   /* 新增示例7：SysTick 精准延时的 RGB 七色流水灯 */
#define DEMO_DHT11        8   /* 新增示例8：DHT11 温湿度采集 -> USART1 串口输出 */
#define DEMO_FREERTOS     9   /* 新增示例9：FreeRTOS 主任务管理 5 个子任务 */
#define DEMO_LCD          10  /* 新增示例10：LCD 纯英文界面（第一步：点亮屏幕） */

#ifndef DEMO_SELECT
#define DEMO_SELECT     DEMO_LCD           /* <== 在这里选择要运行的示例（示例10 LCD 纯英文界面） */
#endif
/*----------------------------------------------------------------------*/

#if (DEMO_SELECT != DEMO_KEY) && (DEMO_SELECT != DEMO_RGB) && \
    (DEMO_SELECT != DEMO_SOS) && (DEMO_SELECT != DEMO_BEEP_TIM) && \
    (DEMO_SELECT != DEMO_KB_BEEP_TIM) && (DEMO_SELECT != DEMO_USART_ECHO) && \
    (DEMO_SELECT != DEMO_RGB_SYSTICK) && (DEMO_SELECT != DEMO_DHT11) && \
    (DEMO_SELECT != DEMO_FREERTOS) && (DEMO_SELECT != DEMO_LCD)
#error "DEMO_SELECT 必须是 DEMO_KEY / DEMO_RGB / DEMO_SOS / DEMO_BEEP_TIM / DEMO_KB_BEEP_TIM / DEMO_USART_ECHO / DEMO_RGB_SYSTICK / DEMO_DHT11 / DEMO_FREERTOS / DEMO_LCD 之一"
#endif


/*======================================================================*
 * 示例 1：原 key.c
 *   野火「指南者」—— K1 / K2 双按钮 + TIM2 中断驱动的间断蜂鸣器
 *
 *   1. 按下 RESET（NRST）复位后：
 *        RGB 三个 LED 常亮；
 *        蜂鸣器由 TIM2 更新中断控制，响 500 ms / 停 500 ms 循环间断发声。
 *   2. 按下 K1（KEY1，PA0）：LED 全部熄灭（蜂鸣器不受影响，继续间断响）。
 *   3. 按下 K2（KEY2，PC13）：蜂鸣器彻底停止，TIM2 中断不再把它打开
 *      （LED 不受影响）。
 *
 *   节奏修改：改 bsp_tim.h 中的 BEEP_ON_MS / BEEP_OFF_MS 即可。
 *   注意：按键消抖仍用空循环，不依赖 bsp_delay.c（SysTick）。
 *======================================================================*/
#if (DEMO_SELECT == DEMO_KEY)
int main(void)
{
    /* 各模块自初始化 */
    LED_GPIO_Config();
    BEEP_GPIO_Config();
    KEY_GPIO_Config();

    /* 复位后初始状态：RGB 全亮 + 蜂鸣器间断响 */
    LED_RGB(1, 1, 1);
    BEEP_TIM_Interrupt_Config();     /* TIM2 1ms 中断，启动 500ms 响 / 500ms 停 */

    /* 一个主循环同时轮询两个按键，互不干扰 */
    while (1)
    {
        if (KEY1_PressEvent())       /* K1：只灭 LED */
        {
            LED_RGB(0, 0, 0);
        }

        if (KEY2_PressEvent())       /* K2：彻底关蜂鸣器（中断不再打开） */
        {
            BEEP_TIM_BeepStop();
        }
    }
}
#endif /* DEMO_KEY */


/*======================================================================*
 * 示例 2：原 rgb.c
 *   RGB 三色 LED 循环点亮：红 -> 绿 -> 蓝 -> 黄 -> 品红 -> 青 -> 白
 *
 *   注：原文件里的简易毫秒延时改名为 RGB_Delay_ms，
 *       避免与 bsp_delay.h 中声明的 Delay_ms 重名冲突，逻辑完全不变。
 *======================================================================*/
#if (DEMO_SELECT == DEMO_RGB)

/* 简易毫秒级延时（72MHz 主频下粗略延时；精确场合请用 SysTick） */
static void RGB_Delay_ms(uint32_t ms)
{
    volatile uint32_t i;
    while (ms--)
    {
        for (i = 0; i < 7200; i++)
        {
            __NOP();
        }
    }
}

int main(void)
{
    LED_GPIO_Config();

    while (1)
    {
        LED_RGB(1, 0, 0);   /* 红 */
        RGB_Delay_ms(1000);

        LED_RGB(0, 1, 0);   /* 绿 */
        RGB_Delay_ms(1000);

        LED_RGB(0, 0, 1);   /* 蓝 */
        RGB_Delay_ms(1000);

        LED_RGB(1, 1, 0);   /* 红 + 绿 -> 黄色 */
        RGB_Delay_ms(1000);

        LED_RGB(1, 0, 1);   /* 红 + 蓝 -> 品红 */
        RGB_Delay_ms(1000);

        LED_RGB(0, 1, 1);   /* 绿 + 蓝 -> 青色 */
        RGB_Delay_ms(1000);

        LED_RGB(1, 1, 1);   /* 红 + 绿 + 蓝 -> 白色 */
        RGB_Delay_ms(1000);
    }
}
#endif /* DEMO_RGB */


/*======================================================================*
 * 示例 3：原 sos.c
 *   SOS 求救信号蜂鸣器（标准摩尔斯电码 ... --- ...）
 *
 *   标准摩尔斯时序（1 个时间单位 = 100ms）：
 *       点   = 1 单位 (100ms)
 *       划   = 3 单位 (300ms)
 *       符号间隔 = 1 单位 (100ms)
 *       字母间隔 = 3 单位 (300ms)
 *       单词间隔 = 7 单位 (700ms)
 *   音调：约 2.5kHz 方波（半周期 200us），无源/有源蜂鸣器都能响
 *   引脚：同时驱动 PA8(指南者) 和 PC0(霸道)，兼容两种野火板
 *======================================================================*/
#if (DEMO_SELECT == DEMO_SOS)

/* 标准摩尔斯时间单位 */
#define UNIT_MS          100U
#define DOT_MS           (1U * UNIT_MS)   /* 点     100ms */
#define DASH_MS          (3U * UNIT_MS)   /* 划     300ms */
#define ELEM_GAP_MS      (1U * UNIT_MS)   /* 符号间隔 100ms */
#define CHAR_GAP_MS      (3U * UNIT_MS)   /* 字母间隔 300ms */
#define WORD_GAP_MS      (7U * UNIT_MS)   /* 单词间隔 700ms */

/**
  * @brief  响一声：精确 ms 毫秒，期间输出 2.5kHz 方波
  * @param  ms 响声时长（毫秒）
  */
static void Beep_once(uint32_t ms)
{
    uint32_t cycles = (ms * 1000U) / (2U * BEEP_HALF_PERIOD_US);  /* 完整方波周期数 */
    while (cycles--)
    {
        BEEP_ALL_ON();
        Delay_us(BEEP_HALF_PERIOD_US);   /* 200us 高 */
        BEEP_ALL_OFF();
        Delay_us(BEEP_HALF_PERIOD_US);   /* 200us 低 */
    }
}

/* 字母 S = 三短 ... */
static void Morse_S(void)
{
    Beep_once(DOT_MS);  Delay_ms(ELEM_GAP_MS);
    Beep_once(DOT_MS);  Delay_ms(ELEM_GAP_MS);
    Beep_once(DOT_MS);
}

/* 字母 O = 三长 --- */
static void Morse_O(void)
{
    Beep_once(DASH_MS); Delay_ms(ELEM_GAP_MS);
    Beep_once(DASH_MS); Delay_ms(ELEM_GAP_MS);
    Beep_once(DASH_MS);
}

int main(void)
{
    BEEP_GPIO_Config();              /* PA8 + PC0 推挽输出，默认静音 */

    while (1)
    {
        Morse_S();                   /* S: ... */
        Delay_ms(CHAR_GAP_MS);

        Morse_O();                   /* O: --- */
        Delay_ms(CHAR_GAP_MS);

        Morse_S();                   /* S: ... */
        Delay_ms(WORD_GAP_MS);       /* 一轮结束，停 700ms 再循环 */
    }
}
#endif /* DEMO_SOS */


/*======================================================================*
 * 示例 4：原 main.c
 *   蜂鸣器间断发声 —— 使用 TIM2 更新中断控制
 *
 *   原先的 SOS 程序靠软件延时产生节奏，现在改为硬件定时器中断：
 *     TIM2 每 1 ms 中断一次，在中断服务程序里切换蜂鸣器，
 *     实现 "响 500 ms -> 停 500 ms" 的间断效果。
 *     节奏可在 bsp_tim.h 中修改 BEEP_ON_MS / BEEP_OFF_MS。
 *     引脚：PA8(指南者) + PC0(霸道) 同时驱动。
 *======================================================================*/
#if (DEMO_SELECT == DEMO_BEEP_TIM)
int main(void)
{
    BEEP_GPIO_Config();          /* PA8 / PC0 推挽输出，默认静音 */

    BEEP_TIM_Interrupt_Config(); /* TIM2 1ms 中断，启动间断发声 */

    /* 发声节奏完全由 TIM2 中断控制，主循环无需做任何事 */
    while (1)
    {
    }
}
#endif /* DEMO_BEEP_TIM */


/*======================================================================*
 * 示例 5（本次新增）：复位常响常亮 + K1 灭 LED + K2 定时器间断响
 *
 *   野火「指南者」STM32F103 —— 使用定时器（TIM2）
 *
 *   1. 按下 RESET（NRST）复位后：
 *        - RGB 三个 LED 常亮；
 *        - 蜂鸣器【常响】（PA8 常开，不启动间断节拍）。
 *   2. 按下 K1（KEY1，PA0）：LED 全部熄灭（蜂鸣器不受影响，仍常响）。
 *   3. 按下 K2（KEY2，PC13）：启动 TIM2 1ms 更新中断，
 *        蜂鸣器改为【间断响】（响 BEEP_ON_MS / 停 BEEP_OFF_MS 循环，
 *        节奏在 bsp_tim.h 中修改，当前为 500ms/500ms）。
 *
 *   定时器说明：
 *       - 复位后常响阶段 TIM2 不参与，蜂鸣器由 GPIO 持续打开；
 *       - K2 按下后调用 BEEP_TIM_Interrupt_Config() 启动 TIM2，
 *         由 TIM2 中断服务程序（在 bsp_tim.c 中）产生间断节拍。
 *
 *   仅复用工程已有的 bsp_led / bsp_beep / bsp_key / bsp_tim 接口，
 *   未改动本文件夹中的任何其他文件。
 *======================================================================*/
#if (DEMO_SELECT == DEMO_KB_BEEP_TIM)
int main(void)
{
    uint8_t tim_started = 0u;   /* TIM2 是否已启动，避免 K2 连按时重复初始化 */

    /* 各模块自初始化 */
    LED_GPIO_Config();
    BEEP_GPIO_Config();
    KEY_GPIO_Config();

    /* 复位后初始状态：RGB 全亮 + 蜂鸣器常响 */
    LED_RGB(1, 1, 1);
    BEEP_ALL_ON();              /* 常响：PA8(指南者)/PC0(霸道) 持续输出 */

    while (1)
    {
        if (KEY1_PressEvent())       /* K1：只灭 LED */
        {
            LED_RGB(0, 0, 0);
        }

        if (KEY2_PressEvent())       /* K2：启动 TIM2，蜂鸣器改为间断响 */
        {
            if (tim_started == 0u)
            {
                BEEP_TIM_Interrupt_Config();  /* TIM2 1ms 中断 + 启动间断发声 */
                tim_started = 1u;
            }
            else
            {
                BEEP_TIM_BeepStart();         /* 已启动则恢复间断发声 */
            }
        }
    }
}
#endif /* DEMO_KB_BEEP_TIM */


/*======================================================================*
 * 示例 6（修改）：USART1 RXNE 中断 —— 串口命令控制红灯和蜂鸣器
 *
 *   硬件：野火指南者 STM32F103ZE，USART1 = PA9(TX) / PA10(RX)
 *   参数：115200 - 8 - N - 1，APB2=72MHz，BRR=0x0271
 *
 *   在野火多功能调试助手中发送单个字符（也兼容十六进制发送 01/02/03/04）：
 *     发 '1' -> 红灯亮（RGB 中只有 R=PB5 点亮，G/B 熄灭）
 *     发 '2' -> 红灯灭（RGB 全灭）
 *     发 '3' -> 蜂鸣器响（PA8 / PC0 置高）
 *     发 '4' -> 蜂鸣器不响（PA8 / PC0 置低）
 *   每次执行后串口回显一条确认信息；其他字符仍原样回显。
 *
 *   注意：PA9/PA10 在 GPIOA->CRH 中的配置位 ——
 *         PA9 对应 bits[7:4]，PA10 对应 bits[8:11]。
 *         0x4B<<4 表示 PA9=0xB(复用推挽输出 TX)、PA10=0x4(浮空输入 RX)。
 *======================================================================*/
#if (DEMO_SELECT == DEMO_USART_ECHO)

/* 查询方式发送一个字符串（阻塞等待 TXE 置位） */
static void USART1_SendString(const char *str)
{
    while (*str)
    {
        while (!(USART1->SR & USART_SR_TXE)) { }
        USART1->DR = (uint16_t)(*str++);
    }
}

/* USART1 初始化：PA9=TX / PA10=RX, 115200-8N1, 使能 RXNE 中断 */
static void USART1_Init_115200(void)
{
    /* 1. 时钟：GPIOA + AFIO + USART1（均挂 APB2） */
    RCC->APB2ENR |= RCC_APB2ENR_IOPAEN | RCC_APB2ENR_AFIOEN | RCC_APB2ENR_USART1EN;

    /* 2. PA9(TX): 复用推挽输出 50MHz -> 0xB
          PA10(RX): 浮空输入          -> 0x4
          CRH 中 PA9(pin9) 占 bits[7:4]，PA10(pin10) 占 bits[11:8] */
    GPIOA->CRH &= ~((uint32_t)0xFF << 4);
    GPIOA->CRH |=  ((uint32_t)0x4B << 4);   /* PA9=0xB(TX), PA10=0x4(RX) */

    /* 3. 波特率：72MHz / 115200 = 39.0625 -> DIV mantissa=39(0x27) frac=1 -> 0x271 */
    USART1->BRR = (uint16_t)0x0271;

    /* 4. CR1: UE | TE | RE | RXNEIE */
    USART1->CR1 = (uint16_t)(USART_CR1_UE | USART_CR1_TE |
                             USART_CR1_RE | USART_CR1_RXNEIE);

    /* 5. NVIC：使能 USART1 中断 */
    {
        NVIC_InitTypeDef NVIC_InitStructure;
        NVIC_InitStructure.NVIC_IRQChannel = USART1_IRQn;
        NVIC_InitStructure.NVIC_IRQChannelPreemptionPriority = 1;
        NVIC_InitStructure.NVIC_IRQChannelSubPriority = 1;
        NVIC_InitStructure.NVIC_IRQChannelCmd = ENABLE;
        NVIC_Init(&NVIC_InitStructure);
    }
}

int main(void)
{
    LED_GPIO_Config();
    BEEP_GPIO_Config();

    LED_RGB(0, 0, 0);       /* 初始状态：红灯灭（RGB 全灭） */
    BEEP_ALL_OFF();         /* 初始状态：蜂鸣器不响 */

    /* 串口初始化 + 上电只发一次的 banner */
    USART1_Init_115200();
    USART1_SendString("\r\n=== Task06 USART1 command control ===\r\n");
    USART1_SendString("Baud 115200 8-N-1. Commands:\r\n");
    USART1_SendString("  1 -> RED ON    2 -> RED OFF\r\n");
    USART1_SendString("  3 -> BEEP ON   4 -> BEEP OFF\r\n");

    /* 所有控制都在 USART1 接收中断中完成，主循环空闲 */
    while (1)
    {
    }
}

/* USART1 接收中断：'1'/'2' 控制红灯，'3'/'4' 控制蜂鸣器 */
void USART1_IRQHandler(void)
{
    uint16_t ch;

    if (USART1->SR & USART_SR_RXNE)
    {
        ch = (uint16_t)(USART1->DR & (uint16_t)0x00FF);  /* 读 DR 自动清 RXNE */

        switch (ch)
        {
            case '1':                          /* 字符 '1' 或十六进制 01：红灯亮 */
            case 0x01:
                LED_RGB(1, 0, 0);
                USART1_SendString("\r\n[1] RED ON\r\n");
                break;

            case '2':                          /* 字符 '2' 或十六进制 02：红灯灭 */
            case 0x02:
                LED_RGB(0, 0, 0);
                USART1_SendString("\r\n[2] RED OFF\r\n");
                break;

            case '3':                          /* 字符 '3' 或十六进制 03：蜂鸣器响 */
            case 0x03:
                BEEP_ALL_ON();
                USART1_SendString("\r\n[3] BEEP ON\r\n");
                break;

            case '4':                          /* 字符 '4' 或十六进制 04：蜂鸣器不响 */
            case 0x04:
                BEEP_ALL_OFF();
                USART1_SendString("\r\n[4] BEEP OFF\r\n");
                break;

            default:                           /* 其他字符原样回显 */
                USART1->DR = ch;
                break;
        }
    }
}

#endif /* DEMO_USART_ECHO */


/*======================================================================*
 * 示例 7（本次新增）：SysTick 精准延时的 RGB 七色流水灯
 *
 *   在示例 2（原 rgb.c）的基础上改造：LED 流水顺序与节奏完全不变
 *       红 -> 绿 -> 蓝 -> 黄 -> 品红 -> 青 -> 白，每色停留 1000 ms，
 *   仅把原先靠空循环粗略计时的 RGB_Delay_ms() 换成 SysTick 精准延时。
 *
 *   SysTick 说明：
 *       - 复用 bsp_delay.c 中的 Delay_ms()，其内部由 SysTick 实现：
 *         重装值 = SystemCoreClock/1000 - 1，随系统主频自动计算；
 *       - 采用查询 COUNTFLAG 的轮询方式，不开启 SysTick 中断，
 *         因此无需编写 SysTick_Handler()，也不占用中断资源；
 *       - bsp_delay.c 已在工程中参与编译，这里只需包含 bsp_delay.h。
 *
 *   示例 1~6 的代码保持原样，本示例通过 DEMO_SELECT 切换运行。
 *======================================================================*/
#if (DEMO_SELECT == DEMO_RGB_SYSTICK)
int main(void)
{
    LED_GPIO_Config();

    while (1)
    {
        LED_RGB(1, 0, 0);   /* 红 */
        Delay_ms(1000);

        LED_RGB(0, 1, 0);   /* 绿 */
        Delay_ms(1000);

        LED_RGB(0, 0, 1);   /* 蓝 */
        Delay_ms(1000);

        LED_RGB(1, 1, 0);   /* 红 + 绿 -> 黄色 */
        Delay_ms(1000);

        LED_RGB(1, 0, 1);   /* 红 + 蓝 -> 品红 */
        Delay_ms(1000);

        LED_RGB(0, 1, 1);   /* 绿 + 蓝 -> 青色 */
        Delay_ms(1000);

        LED_RGB(1, 1, 1);   /* 红 + 绿 + 蓝 -> 白色 */
        Delay_ms(1000);
    }
}
#endif /* DEMO_RGB_SYSTICK */


/*======================================================================*
 * 示例 8（本次新增）：DHT11 温湿度采集 -> USART1 串口输出
 *
 *   野火「指南者」STM32F103ZE：DHT11 DATA -> PE6（见 dht11.h 的宏配置）
 *   USART1 = PA9(TX)/PA10(RX)，115200-8N-1，输出格式 Temp:29C Humi:16%
 *
 *   实现要点（不改动示例1~7，也不改动工程已有文件）：
 *     1) DHT11 驱动与 us 级延时通过 #include 在本编译单元内引入：
 *          #include "systick.c"   -> delay_us / delay_ms（HCLK/8 时基）
 *          #include "dht11.c"     -> DHT11_Init / DHT11_Read
 *        这两个 .c 已随本次放到 User/ 目录，但未登记进 Keil 工程分组，
 *        故用 #include 引入以避免改动 .uvprojx；相应地【不要把这两个 .c
 *        再加进 Keil 的 USER 组】，否则会重复定义。
 *     2) 串口采用寄存器直驱（与示例6相同），不依赖 stm32f10x_usart.c，
 *        因为工程 FWLB 组并未添加该库文件。BRR=0x0271 对应 115200。
 *     3) 只包含一个 main()，与其他示例互斥，不会产生多重定义。
 *
 *   接线：VCC->3.3V，GND->GND，DATA->PE6，DATA与VCC之间加4.7kΩ上拉。
 *======================================================================*/
#if (DEMO_SELECT == DEMO_DHT11)

/* 【FreeRTOS 合并改造】原为 #include "systick.c"/"dht11.c"，
   现两文件已正式加入 Keil 工程的 USER 组统一编译，这里改为包含头文件。 */
#include "systick.h"   /* 提供 delay_us / delay_ms（DHT11 时序所需） */
#include "dht11.h"     /* 提供 DHT11_Init / DHT11_Read */

/* 寄存器直驱 USART1 发送一个字符串（阻塞等待 TXE 置位） */
static void DHT11_USART1_SendString(const char *str)
{
    while (*str)
    {
        while (!(USART1->SR & USART_SR_TXE)) { }
        USART1->DR = (uint16_t)(*str++);
    }
}

/* 发送一个无符号整数（十进制） */
static void DHT11_USART1_SendUint(uint32_t v)
{
    char buf[12];
    uint8_t i = 0;
    char c;

    if (v == 0) { DHT11_USART1_SendString("0"); return; }
    while (v > 0) { buf[i++] = (char)('0' + (v % 10)); v /= 10; }
    while (i > 0)
    {
        c = buf[--i];
        while (!(USART1->SR & USART_SR_TXE)) { }
        USART1->DR = (uint16_t)c;
    }
}

/* USART1 初始化：PA9=TX / PA10=RX, 115200-8N1（寄存器方式） */
static void DHT11_USART1_Init(void)
{
    RCC->APB2ENR |= RCC_APB2ENR_IOPAEN | RCC_APB2ENR_AFIOEN | RCC_APB2ENR_USART1EN;
    GPIOA->CRH &= ~((uint32_t)0xFF << 4);
    GPIOA->CRH |=  ((uint32_t)0x4B << 4);   /* PA9=0xB(TX), PA10=0x4(RX) */
    USART1->BRR = (uint16_t)0x0271;         /* 72MHz / 115200 */
    USART1->CR1 = (uint16_t)(USART_CR1_UE | USART_CR1_TE | USART_CR1_RE);
}

int main(void)
{
    DHT11_Data dht;

    SysTick_Init();             /* 初始化 us 延时时基（HCLK/8，SystemCoreClock/8） */
    DHT11_Init();               /* PE6 数据脚初始化，空闲高电平 */
    DHT11_USART1_Init();        /* USART1 115200-8N1 */

    DHT11_USART1_SendString("\r\n=== DHT11 -> USART1 115200 8-N-1 ===\r\n");

    delay_ms(2000);             /* 上电后等待传感器稳定（说明书要求 >1s，取 2s） */

    while (1)
    {
        if (DHT11_Read(&dht) == 0)   /* 0 = 校验通过 */
        {
            DHT11_USART1_SendString("Temp:");
            DHT11_USART1_SendUint(dht.temp_int);
            DHT11_USART1_SendString("C Humi:");
            DHT11_USART1_SendUint(dht.hum_int);
            DHT11_USART1_SendString("%\r\n");
        }
        else
        {
            DHT11_USART1_SendString("DHT11 read error!\r\n");
        }
        delay_ms(2000);         /* 两次读取间隔 >= 2s（说明书要求） */
    }
}

#endif /* DEMO_DHT11 */


/*======================================================================*
 * 示例 9（本次新增）：FreeRTOS 主任务管理 5 个子任务
 *
 *   野火「指南者」STM32F103ZE —— 引入 FreeRTOS v10.5.1
 *       main task（优先级4）创建并管理 5 个子任务：
 *         LED(1) / BEEP(1) / KEY(3) / UART(2) / DHT11(2)
 *
 *   硬件驱动全部复用工程已有文件，未另起一套：
 *       bsp_led.c  -> LED_RGB()
 *       bsp_beep.c -> BEEP_ALL_ON/OFF()
 *       bsp_key.c  -> KEY1_PressEvent()/KEY2_PressEvent()
 *       dht11.c    -> DHT11_Init()/DHT11_Read()
 *       usart1.c   -> USART1_Init() + printf 重定向
 *
 *   管理逻辑（见 Tasks 下的 ft_*.c）：
 *       - 按键/串口命令统一进命令队列，由 main task 挂起/恢复子任务；
 *       - 每个子任务周期性汇报心跳，3 秒无心跳由 main task 自动重建；
 *       - main task 每秒打印一次系统状态（串口 115200）。
 *
 *   操作：K1 切 LED 任务，K2 切 BEEP 任务；
 *         串口发 help 查看命令（help/status/led/beep/dht）。
 *
 *   注意：SysTick 已交给 FreeRTOS 作心跳；原 systick.c 的延时改为
 *         DWT 周期计数器实现，接口不变，裸机示例仍可正常切换使用。
 *======================================================================*/
#if (DEMO_SELECT == DEMO_FREERTOS)

#include "app_tasks.h"
#include "usart1.h"
#include "dht11.h"

int main(void)
{
    /* 1. 复用现有驱动初始化硬件（中断优先级分组须在启动调度器前设置） */
    NVIC_PriorityGroupConfig(NVIC_PriorityGroup_4);

    LED_GPIO_Config();
    BEEP_GPIO_Config();
    KEY_GPIO_Config();
    DHT11_Init();                 /* PE6 数据脚 */
    USART1_Init(115200);          /* PA9/PA10，printf 已重定向到此 */

    /* 2. 创建通信对象与主任务，由主任务再创建 5 个子任务 */
    MainTask_Create();

    /* 3. 启动调度器（此后不再返回） */
    vTaskStartScheduler();

    /* 若返回说明堆内存不足，调度器启动失败 */
    for (;;)
    {
    }
}

#endif /* DEMO_FREERTOS */

/*======================================================================*
 * 示例 10（本次新增）：第一步 —— 点亮野火指南者 3.2 寸 LCD，纯英文界面
 *
 *   硬件：野火「指南者」STM32F103VET6 + 3.2 寸 TFT LCD（FSMC 8080 并口）
 *         CS=PD7(NE1) RS=PD11(A16) RD=PD4(NOE) WR=PD5(NWE)
 *         RST=PE1 BL=PD12(低电平点亮) 数据线 FSMC_D0~D15
 *         屏幕控制器自动识别：ILI9341 / ST7789V
 *
 *   显示：竖屏 240x320（扫描模式 6，文字正向），全部使用 ASCII 字符，
 *         不依赖任何中文字库。界面内容：
 *             SMART BAND              标题栏（青色）
 *             STEP 1  LCD READY       本步完成标志
 *             TEMPERATURE  28 C       来自 DHT11（PE6），每 2 秒刷新
 *             HUMIDITY     16 %       来自 DHT11（PE6），每 2 秒刷新
 *             RUN TIME     000123 s   上电运行秒数，每 1 秒刷新
 *             DHT11 : OK / NO SIGNAL  传感器状态
 *             LCD   : ILI9341 240x320 控制器型号与分辨率
 *
 *   调试：USART1（PA9/PA10，板载 USB 转串口）115200-8-N-1，
 *         上电打印 LCD ID 以及每次 DHT11 读数。
 *
 *   说明：本示例为裸机运行（不启动 FreeRTOS 调度器），
 *         延时/计时用 systick.c 的 DWT 时基，不占用 SysTick 中断。
 *======================================================================*/
#if (DEMO_SELECT == DEMO_LCD)

#include "usart1.h"
#include "systick.h"
#include "dht11.h"
#include "bsp_touch.h"
#include "mpu6050.h"
#include <stdio.h>
#include <string.h>

/*------------------------- 界面配色（RGB565）— 龙凤呈祥·红金主题 -------------------------*/
#define UI_BG        LCD_RGB565(16, 6, 6)        /* 深红黑背景（庄重） */
#define UI_HEADER    LCD_RGB565(146, 20, 12)     /* 标题栏：中国红 */
#define UI_TEXT      LCD_RGB565(250, 235, 180)   /* 主文字：金色偏白 */
#define UI_MUTED     LCD_RGB565(190, 150, 90)    /* 标签：暗金 */
#define UI_GREEN     LCD_RGB565(74, 222, 128)    /* 正常状态：绿 */
#define UI_YELLOW    LCD_RGB565(255, 205, 60)    /* 数值/单位：亮金 */
#define UI_LABEL     LCD_RGB565(255, 180, 80)    /* 标签：金橙 */
#define UI_LINE      LCD_RGB565(120, 70, 20)     /* 分隔线：暗金 */
#define UI_BTN_BG    LCD_RGB565(146, 20, 12)     /* 按钮：中国红 */
#define UI_BTN_BG2   LCD_RGB565(146, 20, 12)     /* 按钮：中国红（Back） */
#define UI_MAGENTA   LCD_RGB565(236, 72, 153)    /* 保留 */
#define UI_TOTEM     LCD_RGB565(200, 130, 40)    /* 龙/凤图腾：古铜金 */

/* 界面状态机 */
#define UI_STATE_MAIN   0
#define UI_STATE_ABOUT  1

/* 按钮区域 */
#define BTN_ABOUT_X   176
#define BTN_ABOUT_Y   272
#define BTN_ABOUT_W   52
#define BTN_ABOUT_H   30
/* Back 按钮：底部居中偏右、加大，便于点按（避开与 About 同位置） */
#define BTN_BACK_X    140
#define BTN_BACK_Y    270
#define BTN_BACK_W    84
#define BTN_BACK_H    30

/* 判断坐标是否落在按钮内 */
static uint8_t UI_InButton(uint16_t x, uint16_t y, uint16_t bx, uint16_t by,
                           uint16_t bw, uint16_t bh)
{
    return (x >= bx && x < bx + bw && y >= by && y < by + bh) ? 1 : 0;
}

/* 画一个按钮（白色边框），文字在按钮区域内水平居中 */
static void UI_DrawButton(uint16_t x, uint16_t y, uint16_t w, uint16_t h,
                          uint16_t bg, const char *label)
{
    uint16_t tw, tx;

    LCD_Fill(x, y, w, h, bg);
    LCD_Fill(x, y, w, 1, LCD_COLOR_WHITE);
    LCD_Fill(x, y + h - 1, w, 1, LCD_COLOR_WHITE);
    LCD_Fill(x, y, 1, h, LCD_COLOR_WHITE);
    LCD_Fill(x + w - 1, y, 1, h, LCD_COLOR_WHITE);

    LCD_SetFont(&LCD_Font8x16);
    LCD_SetColors(LCD_COLOR_WHITE, bg);
    tw = LCD_GetStringWidth(label);
    tx = x + (tw < w ? (w - tw) / 2 : 0);   /* 按钮内居中 */
    LCD_DrawString(tx, y + (h - 16) / 2, label);
}

/*====================== 主界面：龙凤呈祥 + 温湿度 + About 按钮 ======================*/
/* 画龙（左）和凤（右）图腾，64x64 金色剪影，位于标题下方 */
static void LCD_UI_DrawTotem(void)
{
    /* 左龙 x=8~72，右凤 x=168~232，均 y=52~116 */
    LCD_SetColors(UI_TOTEM, UI_BG);
    LCD_DrawBitmap(8, 52, 64, 64, LCD_GetTotemBitmap(0));    /* 龙 */
    LCD_DrawBitmap(168, 52, 64, 64, LCD_GetTotemBitmap(1));  /* 凤 */
}

static void LCD_UI_DrawStatic(void)
{
    LCD_SetColors(UI_TEXT, UI_BG);
    LCD_Clear(UI_BG);

    /* 标题栏：中国红底 + 金字「龙凤呈祥」居中 */
    LCD_Fill(0, 0, 240, 40, UI_HEADER);
    LCD_Fill(0, 0, 240, 2, UI_YELLOW);    /* 顶部金线 */
    LCD_Fill(0, 38, 240, 2, UI_YELLOW);   /* 底部金线 */

    LCD_SetColors(UI_YELLOW, UI_HEADER);
    LCD_DrawChinese(72, 12, 0x9F99);   /* 龙 */
    LCD_DrawChinese(88, 12, 0x51E4);   /* 凤 */
    LCD_DrawChinese(104, 12, 0x5448);  /* 呈 */
    LCD_DrawChinese(120, 12, 0x7965);  /* 祥 */

    /* 左龙右凤图腾 */
    LCD_UI_DrawTotem();

    /* 图腾下方金色分隔线 */
    LCD_Fill(12, 124, 216, 2, UI_LINE);

    /* 四个数据项的标签（8x16，金橙色）：数值用 16x32 大字体，标签纵向居中 */
    LCD_SetFont(&LCD_Font8x16);
    LCD_SetColors(UI_LABEL, UI_BG);
    LCD_DrawString(16, 140, "Temp :");
    LCD_DrawString(16, 176, "Humi :");
    LCD_DrawString(16, 212, "Steps:");
    LCD_DrawString(16, 248, "Run  :");

    /* About 按钮（右下角） */
    UI_DrawButton(BTN_ABOUT_X, BTN_ABOUT_Y, BTN_ABOUT_W, BTN_ABOUT_H,
                  UI_BTN_BG, "About");
}

/* 刷新会变化的部分：温湿度、步数、运行时间 */
static void LCD_UI_DrawValues(uint8_t dht_ok, uint8_t mpu_ok,
                              const DHT11_Data *dht, uint32_t steps, uint32_t sec)
{
    char buf[32];

    /* 每次先清掉数值区域，避免旧内容残留 */
    LCD_Fill(80, 132, 148, 32, UI_BG);   /* 温度数值 */
    LCD_Fill(80, 168, 148, 32, UI_BG);   /* 湿度数值 */
    LCD_Fill(80, 204, 148, 32, UI_BG);   /* 步数数值 */
    LCD_Fill(80, 246, 148, 16, UI_BG);   /* 运行时间数值（8x16） */

    /* 温度（16x32，三位补零，金色数值+单位） */
    LCD_SetFont(&LCD_Font16x32);
    LCD_SetColors(UI_YELLOW, UI_BG);
    if (dht_ok)
        snprintf(buf, sizeof(buf), "%03u C", (unsigned)dht->temp_int);
    else
        strcpy(buf, "--- C");
    LCD_DrawString(80, 132, buf);

    /* 湿度（16x32，三位补零，金色） */
    LCD_SetColors(UI_YELLOW, UI_BG);
    if (dht_ok)
        snprintf(buf, sizeof(buf), "%03u %%", (unsigned)dht->hum_int);
    else
        strcpy(buf, "--- %");
    LCD_DrawString(80, 168, buf);

    /* 步数（16x32，金色，最多 6 位） */
    LCD_SetColors(UI_GREEN, UI_BG);
    snprintf(buf, sizeof(buf), "%lu", (unsigned long)steps);
    LCD_DrawString(80, 204, buf);

    /* 运行时间（8x16，金色，六位补零） */
    LCD_SetFont(&LCD_Font8x16);
    LCD_SetColors(UI_MUTED, UI_BG);
    snprintf(buf, sizeof(buf), "%06lu s", (unsigned long)sec);
    LCD_DrawString(80, 248, buf);
}

/*====================== About 界面 ======================*/
/* 姓名：武星宇 / 班级：24应用物理一班 / 学号：249051191017
 * 中文用 LCD_DrawChinese（16x16 点阵，Unicode 码点），数字用 LCD_DrawString。 */
static void LCD_UI_DrawAbout(void)
{
    LCD_SetColors(UI_TEXT, UI_BG);
    LCD_Clear(UI_BG);

    /* 标题栏：中国红底 + 金字 + 金线 */
    LCD_Fill(0, 0, 240, 40, UI_HEADER);
    LCD_Fill(0, 0, 240, 2, UI_YELLOW);
    LCD_Fill(0, 38, 240, 2, UI_YELLOW);
    LCD_SetFont(&LCD_Font8x16);
    LCD_SetColors(UI_YELLOW, UI_HEADER);
    LCD_DrawStringCenter(12, "About");

    /* 标题下方金色分隔线 */
    LCD_Fill(12, 48, 216, 2, UI_LINE);

    /* ---- 信息行：中文标签(16x16) + 英文数字(8x16) ---- */
    LCD_SetColors(UI_LABEL, UI_BG);

    /* 姓名：武星宇 */
    LCD_DrawChinese(16, 70, 0x59D3);  /* 姓 */
    LCD_DrawChinese(32, 70, 0x540D);  /* 名 */
    LCD_SetColors(UI_TEXT, UI_BG);
    LCD_SetFont(&LCD_Font8x16);
    LCD_DrawString(50, 74, ":");
    LCD_SetColors(UI_YELLOW, UI_BG);
    LCD_DrawChinese(70, 70, 0x6B66);  /* 武 */
    LCD_DrawChinese(86, 70, 0x661F);  /* 星 */
    LCD_DrawChinese(102, 70, 0x5B87); /* 宇 */

    /* 班级：24应用物理一班 */
    LCD_SetColors(UI_LABEL, UI_BG);
    LCD_DrawChinese(16, 104, 0x73ED);  /* 班 */
    LCD_DrawChinese(32, 104, 0x7EA7);  /* 级 */
    LCD_SetColors(UI_TEXT, UI_BG);
    LCD_SetFont(&LCD_Font8x16);
    LCD_DrawString(50, 108, ":");
    LCD_SetColors(UI_YELLOW, UI_BG);
    LCD_DrawString(70, 108, "24");
    LCD_DrawChinese(86, 104, 0x5E94);  /* 应 */
    LCD_DrawChinese(102, 104, 0x7528); /* 用 */
    LCD_DrawChinese(118, 104, 0x7269); /* 物 */
    LCD_DrawChinese(134, 104, 0x7406); /* 理 */
    LCD_DrawChinese(150, 104, 0x4E00); /* 一 */
    LCD_DrawChinese(166, 104, 0x73ED); /* 班 */

    /* 学号：249051191017 */
    LCD_SetColors(UI_LABEL, UI_BG);
    LCD_DrawChinese(16, 138, 0x5B66); /* 学 */
    LCD_DrawChinese(32, 138, 0x53F7); /* 号 */
    LCD_SetColors(UI_TEXT, UI_BG);
    LCD_SetFont(&LCD_Font8x16);
    LCD_DrawString(50, 142, ":");
    LCD_SetColors(UI_YELLOW, UI_BG);
    LCD_DrawString(70, 142, "249051191017");

    /* 底部装饰：凤图腾小剪影居中 */
    LCD_SetColors(UI_TOTEM, UI_BG);
    LCD_DrawBitmap(88, 176, 64, 64, LCD_GetTotemBitmap(1));  /* 凤 */

    /* Back 按钮（底部居中偏右，加大） */
    UI_DrawButton(BTN_BACK_X, BTN_BACK_Y, BTN_BACK_W, BTN_BACK_H,
                  UI_BTN_BG2, "Back");
}

int main(void)
{
    DHT11_Data dht = {0};
    uint8_t  dht_ok = 0;
    MPU6050_Step step = {0};
    uint32_t t_ui = 0;
    uint32_t t_dht = 0;
    uint32_t t_step = 0;
    uint32_t t_step_dbg = 0;
    uint32_t now;

    uint8_t        ui_state = UI_STATE_MAIN;
    TouchPoint_t   touch;
    TouchState_t   tstate;
    uint32_t       t_dbg = 0;

    SysTick_Init();
    USART1_Init(115200);
    printf("\r\n=== Smart Band: LCD + Touch + MPU6050 Pedometer ===\r\n");

    /* 诊断：打印实际系统时钟，确认时钟配置正确（应为 72000000） */
    printf("[CLK] SystemCoreClock = %lu Hz\r\n",
           (unsigned long)SystemCoreClock);

    /* 1. 点亮屏幕 + 初始化触摸 */
    LCD_Init();
    Touch_Init();
    printf("LCD ID = 0x%06lX, chip = %s, %ux%u, scan mode = %d\r\n",
           (unsigned long)LCD_ReadID(), LCD_GetChipName(),
           LCD_GetWidth(), LCD_GetHeight(), LCD_SCAN_MODE_DEFAULT);

    /* 2. 初始化传感器 */
    DHT11_Init();

    /* 总线扫描：探测 I2C 上所有器件地址，判断硬件连接 */
    {
        char scanbuf[256];
        uint8_t n = MPU6050_ScanBus(scanbuf, sizeof(scanbuf));
        printf("[SCAN] found=%u : %s\r\n", (unsigned)n, scanbuf);
    }

    step.inited = (MPU6050_Init() == 0) ? 1 : 0;
    printf("MPU6050 WHO_AM_I = 0x%02X %s\r\n",
           (unsigned)MPU6050_ReadID(),
           step.inited ? "(init OK)" : "(init FAIL - accel data abnormal)");

    /* 诊断：连续读 10 次 WHO_AM_I，看 I2C 通信是否稳定（应全为 68） */
    {
        uint8_t ids[10];
        int i;
        for (i = 0; i < 10; i++)
        {
            ids[i] = MPU6050_ReadID();
            delay_ms(5);
        }
        printf("[ID]");
        for (i = 0; i < 10; i++)
            printf(" %02X", (unsigned)ids[i]);
        printf("\r\n");
    }

    /* 3. 进入主界面 */
    LCD_UI_DrawStatic();
    LCD_UI_DrawValues(0, step.inited, &dht, 0, 0);
    delay_ms(1500);

    /* 4. 主循环 */
    while (1)
    {
        now = millis();

        /* 温湿度：每 2 秒读一次（主界面才需要刷新显示） */
        if (t_dht == 0 || (uint32_t)(now - t_dht) >= 2000)
        {
            uint8_t rc;
            t_dht = now;
            rc = DHT11_Read(&dht);
            dht_ok = (rc == 0) ? 1 : 0;
            if (dht_ok)
                printf("[%lus] Temp=%uC Humi=%u%% Steps=%lu\r\n",
                       (unsigned long)(now / 1000), dht.temp_int, dht.hum_int,
                       (unsigned long)step.steps);
            else
                printf("[%lus] DHT11 err=%u (1=no ack 2=timeout 3=badsum 4=allzero)\r\n",
                       (unsigned long)(now / 1000), (unsigned)rc);
        }

        /* 计步采样：每 40ms 采一次加速度，做步态检测 */
        if (step.inited && (t_step == 0 || (uint32_t)(now - t_step) >= 40))
        {
            t_step = now;
            if (MPU6050_StepUpdate(&step) != 0)
            {
                /* 连续失败可在此告警，这里保持静默避免刷屏 */
            }
        }

        /* 调试：每 2 秒打印一次加速度原始值 + WHO_AM_I，判断 I2C 是否稳定 */
        if (t_step_dbg == 0 || (uint32_t)(now - t_step_dbg) >= 2000)
        {
            int16_t ax, ay, az;
            uint8_t id;
            t_step_dbg = now;
            id = MPU6050_ReadID();
            if (MPU6050_ReadAccel(&ax, &ay, &az) == 0)
            {
                printf("[ACC] id=%02X ax=%d ay=%d az=%d  steps=%lu\r\n",
                       (unsigned)id, (int)ax, (int)ay, (int)az,
                       (unsigned long)step.steps);
            }
            else
            {
                printf("[ACC] id=%02X I2C read FAIL (check MPU6050 wiring)\r\n",
                       (unsigned)id);
            }
        }

        /* 界面刷新：主界面每 1 秒，About 界面每 200ms 刷新触摸诊断 */
        if (ui_state == UI_STATE_MAIN)
        {
            if (t_ui == 0 || (uint32_t)(now - t_ui) >= 1000)
            {
                t_ui = now;
                LCD_UI_DrawValues(dht_ok, step.inited, &dht, step.steps, now / 1000);
            }
        }

        /* 触摸扫描：边沿触发，处理按钮 */
        tstate = Touch_Scan(&touch);
        if (tstate == TOUCH_PRESSED)
        {
            /* 调试：打印触摸坐标（方便确认触摸是否读到、坐标是否偏移）
             * raw = XPT2046 原始 12 位 ADC 值（0~4095）
             * x/y = 换算到 240x320 屏幕坐标 */
            printf("[TOUCH] rawX=%u rawY=%u  ->  x=%u y=%u\r\n",
                   (unsigned)touch.raw_x, (unsigned)touch.raw_y,
                   (unsigned)touch.x, (unsigned)touch.y);

            if (ui_state == UI_STATE_MAIN)
            {
                if (UI_InButton(touch.x, touch.y, BTN_ABOUT_X, BTN_ABOUT_Y,
                                BTN_ABOUT_W, BTN_ABOUT_H))
                {
                    ui_state = UI_STATE_ABOUT;
                    Touch_ResetPressState();   /* 切界面复位触摸边沿状态 */
                    LCD_UI_DrawAbout();
                    printf("-> About\r\n");
                }
            }
            else /* UI_STATE_ABOUT */
            {
                if (UI_InButton(touch.x, touch.y, BTN_BACK_X, BTN_BACK_Y,
                                BTN_BACK_W, BTN_BACK_H))
                {
                    ui_state = UI_STATE_MAIN;
                    Touch_ResetPressState();   /* 切回主界面同样复位 */
                    LCD_UI_DrawStatic();
                    LCD_UI_DrawValues(dht_ok, step.inited, &dht, step.steps, now / 1000);
                    printf("<- Back to main\r\n");
                }
            }
        }
        else if (tstate == TOUCH_HELD)
        {
            /* 按住期间也检测按钮（About 界面的 Back 尤其重要）：
             * 用坐标直接判定，不依赖边沿，避免抬指抖动吃掉边沿。 */
            if (ui_state == UI_STATE_ABOUT)
            {
                if (UI_InButton(touch.x, touch.y, BTN_BACK_X, BTN_BACK_Y,
                                BTN_BACK_W, BTN_BACK_H))
                {
                    ui_state = UI_STATE_MAIN;
                    Touch_ResetPressState();
                    LCD_UI_DrawStatic();
                    LCD_UI_DrawValues(dht_ok, step.inited, &dht, step.steps, now / 1000);
                    printf("<- Back to main (held)\r\n");
                }
            }
        }

        /* 调试：每 3 秒打印一次 ADC 读数（用 ADC 判定触摸，不再依赖 PENIRQ） */
        if (t_dbg == 0 || (uint32_t)(now - t_dbg) >= 3000)
        {
            uint16_t drx, dry;
            t_dbg = now;
            Touch_ReadRaw(&drx, &dry);
            printf("[ADC] rawX=%u rawY=%u (不触摸应接近 0/4095，触摸时在中间)\r\n",
                   (unsigned)drx, (unsigned)dry);
        }
    }
}

#endif /* DEMO_LCD */

