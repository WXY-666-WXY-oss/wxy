#include "systick.h"

/* 本工程的精简版 core_cm3.h 未定义 DWT，这里按 Cortex-M3 手册直接映射寄存器 */
typedef struct
{
    volatile uint32_t CTRL;      /* 0x00 */
    volatile uint32_t CYCCNT;    /* 0x04 */
} DWT_Regs_Type;
#define DWT  ((DWT_Regs_Type *)0xE0001000UL)
#define DWT_CTRL_CYCCNTENA_Msk  (1UL << 0)

/*
 * 【FreeRTOS 合并改造】
 * 原实现用 SysTick 轮询做延时，会改写 SysTick->LOAD/VAL/CTRL。
 * FreeRTOS 需要独占 SysTick 作为系统心跳，因此这里改用 Cortex-M3 的
 * DWT->CYCCNT 周期计数器实现 delay_us / delay_ms：
 *   - 接口函数不变，dht11.c 等原有代码无需修改；
 *   - 不再触碰 SysTick，与 FreeRTOS 心跳完全互不干扰；
 *   - 裸机示例（DEMO_DHT11 等）同样可正常使用。
 */
static uint8_t dwt_ready = 0;

static void DWT_Init(void)
{
    if (dwt_ready) return;
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;   /* 使能跟踪部件（core_cm3.h 已定义）*/
    DWT->CYCCNT = 0;
    DWT->CTRL  |= DWT_CTRL_CYCCNTENA_Msk;             /* 使能周期计数器 */
    dwt_ready = 1;
}

void SysTick_Init(void)
{
    /* 保留原接口：现在只初始化 DWT 时基（SysTick 交给 FreeRTOS 管理） */
    DWT_Init();
}

void delay_us(uint32_t us)
{
    uint32_t start;
    uint32_t ticks;

    DWT_Init();
    ticks = us * (SystemCoreClock / 1000000UL);
    if (ticks == 0) return;

    start = DWT->CYCCNT;
    while ((DWT->CYCCNT - start) < ticks)
    {
    }
}

void delay_ms(uint32_t ms)
{
    while (ms--)
    {
        delay_us(1000);
    }
}

/*
 * 毫秒计时：基于 DWT->CYCCNT 累加，返回上电以来的毫秒数。
 * CYCCNT 为 32 位、72MHz 下约 59.6s 回绕一次；本函数用无符号差值
 * 处理回绕，调用间隔只要小于 59s 就不会丢时间（主循环每 1s 调用）。
 */
static uint32_t s_ms_last_cyc = 0;
static uint32_t s_ms_total    = 0;
static uint32_t s_ms_rem      = 0;

uint32_t millis(void)
{
    uint32_t now, delta, ticks_per_ms;

    DWT_Init();
    now   = DWT->CYCCNT;
    delta = now - s_ms_last_cyc;      /* 无符号减法自动处理回绕 */
    s_ms_last_cyc = now;

    ticks_per_ms = SystemCoreClock / 1000UL;
    s_ms_rem  += delta;
    s_ms_total += s_ms_rem / ticks_per_ms;
    s_ms_rem   = s_ms_rem % ticks_per_ms;

    return s_ms_total;
}
