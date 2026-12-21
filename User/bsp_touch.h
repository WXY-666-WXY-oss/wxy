#ifndef __BSP_TOUCH_H
#define __BSP_TOUCH_H

#include "stm32f10x.h"

/*
 * 野火「指南者」STM32F103VET6 —— 电阻式触摸屏 XPT2046 驱动
 * 硬件依据：野火_指南者原理图_2020-05-06.pdf
 *   片选 CS   LCD_TP_CS   : PD13
 *   时钟 CLK  LCD_TP_CLK  : PE0
 *   数据入 DIN (MOSI)     : PE2
 *   数据出 DOUT (MISO)    : PE3
 *   触摸中断 PENIRQ       : PE4  (低电平表示有触摸)
 *
 * XPT2046 为标准 SPI 接口，命令字 8 位：
 *   0x90 = 读 X 轴（12 位，差分，参考电压模式）
 *   0xD0 = 读 Y 轴（12 位，差分）
 * 坐标原始值 0~4095，与屏幕 240x320 存在比例换算关系。
 */

/* 触摸事件类型 */
typedef enum
{
    TOUCH_NONE = 0,   /* 无触摸 */
    TOUCH_PRESSED,    /* 本次检测到按下（边沿，可用于按钮触发） */
    TOUCH_HELD        /* 持续按住 */
} TouchState_t;

/* 一次触摸读数：原始 ADC 值与换算后的屏幕坐标 */
typedef struct
{
    uint16_t raw_x;      /* X 轴原始值 0~4095 */
    uint16_t raw_y;      /* Y 轴原始值 0~4095 */
    uint16_t x;          /* 换算后的屏幕 X 坐标（0~LCD_WIDTH-1） */
    uint16_t y;          /* 换算后的屏幕 Y 坐标（0~LCD_HEIGHT-1） */
} TouchPoint_t;

void     Touch_Init(void);                              /* GPIO 初始化 */
uint8_t  Touch_IsPressed(void);                         /* 读 PENIRQ：1=有触摸 */
uint8_t  Touch_ReadRaw(uint16_t *raw_x, uint16_t *raw_y); /* 读原始 ADC，返回 1=成功 */
uint8_t  Touch_GetPoint(TouchPoint_t *pt);              /* 读屏幕坐标（含换算），1=按下 */

/* 触摸扫描：返回状态。TOUCH_PRESSED 仅在“从无触摸变为有触摸”时上报一次，
 * 避免主循环里按钮被连续触发；之后保持按下期间返回 TOUCH_HELD。 */
TouchState_t Touch_Scan(TouchPoint_t *pt);

/* 复位边沿检测状态：切换界面时调用，防止上一个界面的抬指抖动
 * 导致新界面第一次按下无法触发 TOUCH_PRESSED。 */
void     Touch_ResetPressState(void);

/* 坐标校准：把 XPT2046 原始值线性映射到屏幕像素。
 * 默认值对应野火 3.2 寸屏横屏；如需竖屏可调用 Touch_SetOrientation 切换。 */
void     Touch_SetCalibration(uint16_t x_min, uint16_t x_max,
                              uint16_t y_min, uint16_t y_max);
void     Touch_SetOrientation(uint8_t swap_xy, uint8_t flip_x, uint8_t flip_y);

#endif /* __BSP_TOUCH_H */
