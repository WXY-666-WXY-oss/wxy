/******************************************************************************
  * @file     main.c
  * @brief    SOS 求救信号蜂鸣器（标准摩尔斯电码 ... --- ...）
  * @note     标准摩尔斯时序（1 个时间单位 = 100ms）：
  *             点   = 1 单位 (100ms)
  *             划   = 3 单位 (300ms)
  *             符号间隔 = 1 单位 (100ms)
  *             字母间隔 = 3 单位 (300ms)
  *             单词间隔 = 7 单位 (700ms)
  *           音调：约 2.5kHz 方波（半周期 200us），无源/有源蜂鸣器都能响
  *           引脚：同时驱动 PA8(指南者) 和 PC0(霸道)，兼容两种野火板
  ******************************************************************************/
#include "stm32f10x.h"
#include "bsp_beep.h"
#include "bsp_delay.h"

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
