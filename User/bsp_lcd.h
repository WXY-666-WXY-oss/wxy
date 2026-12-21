#ifndef __BSP_LCD_H
#define __BSP_LCD_H

#include "stm32f10x.h"

/*
 * 野火「指南者」STM32F103VET6 —— 3.2 寸 TFT LCD (ILI9341 / ST7789V) 驱动
 * 硬件依据：野火_指南者原理图_2020-05-06.pdf
 *   数据线  FSMC_D0~D15 : PD14 PD15 PD0 PD1 PE7~PE15 PD8 PD9 PD10
 *   片选 CS  FSMC_NE1    : PD7
 *   读   RD  FSMC_NOE    : PD4
 *   写   WR  FSMC_NWE    : PD5
 *   命令/数据 RS FSMC_A16: PD11   -> 命令地址 0x60000000，数据地址 0x60020000
 *   复位 RST             : PE1   (低电平复位)
 *   背光 BL              : PD12  (低电平点亮)
 *
 * 显示内容只使用 ASCII 字符(0x20~0x7E)，不依赖中文字库。
 */

/* 默认扫描模式：6 = 竖屏 240x320，文字正向（从左到右、从上到下，野火默认） */
#define LCD_SCAN_MODE_DEFAULT   6

/* RGB565 颜色构造 */
#define LCD_RGB565(r, g, b)  ((uint16_t)((((uint16_t)(r) & 0xF8U) << 8) | \
                                         (((uint16_t)(g) & 0xFCU) << 3) | \
                                         (((uint16_t)(b)) >> 3)))

/* 常用颜色 */
#define LCD_COLOR_BLACK    LCD_RGB565(0, 0, 0)
#define LCD_COLOR_WHITE    LCD_RGB565(255, 255, 255)
#define LCD_COLOR_RED      LCD_RGB565(255, 0, 0)
#define LCD_COLOR_GREEN    LCD_RGB565(0, 255, 0)
#define LCD_COLOR_BLUE     LCD_RGB565(0, 0, 255)
#define LCD_COLOR_YELLOW   LCD_RGB565(255, 255, 0)
#define LCD_COLOR_CYAN     LCD_RGB565(0, 255, 255)
#define LCD_COLOR_ORANGE   LCD_RGB565(255, 128, 0)
#define LCD_COLOR_GRAY     LCD_RGB565(128, 128, 128)

/* 点阵字体描述：95 个 ASCII 字符(0x20~0x7E)，行优先，每行 bytes_per_row 字节，MSB 在左 */
typedef struct
{
    uint8_t        width;          /* 字符宽度（像素） */
    uint8_t        height;         /* 字符高度（像素） */
    uint8_t        bytes_per_row;  /* 每行字节数 = (width + 7) / 8 */
    const uint8_t *data;           /* 字模数据 */
} LCD_Font_t;

/* 字库定义在 lcd_fonts.c（由 tools/gen_lcd_fonts.py 生成） */
extern const LCD_Font_t LCD_Font8x16;    /* 8x16 等宽，正文/标签 */
extern const LCD_Font_t LCD_Font16x32;   /* 16x32 粗体，标题/数值 */

/*---------------------------- 初始化与控制 ----------------------------*/
void     LCD_Init(void);                    /* GPIO + FSMC + 复位 + 初始化 + 开背光 */
void     LCD_SetBacklight(uint8_t on);      /* 1 = 点亮背光，0 = 关闭背光 */
uint32_t LCD_ReadID(void);                  /* 读控制器 ID（0x04 命令） */
const char *LCD_GetChipName(void);          /* "ILI9341" / "ST7789V" */
uint16_t LCD_GetWidth(void);                /* 当前扫描方向下的宽（像素） */
uint16_t LCD_GetHeight(void);               /* 当前扫描方向下的高（像素） */
void     LCD_SetScanMode(uint8_t option);   /* 0~7，见 bsp_lcd.c 注释 */

/*---------------------------- 绘图 ----------------------------*/
void LCD_Clear(uint16_t color);                                 /* 全屏填充 */
void LCD_Fill(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint16_t color);
void LCD_DrawPixel(uint16_t x, uint16_t y, uint16_t color);
void LCD_DrawHLine(uint16_t x, uint16_t y, uint16_t w, uint16_t color);
void LCD_DrawVLine(uint16_t x, uint16_t y, uint16_t h, uint16_t color);
void LCD_DrawRect(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint16_t color);

/*---------------------------- 英文文本 ----------------------------*/
void     LCD_SetFont(const LCD_Font_t *font);
void     LCD_SetColors(uint16_t front, uint16_t back);
uint16_t LCD_GetStringWidth(const char *str);   /* 字符串像素宽度（按当前字体） */
void     LCD_DrawChar(uint16_t x, uint16_t y, char ch);
void     LCD_DrawString(uint16_t x, uint16_t y, const char *str);
void     LCD_DrawStringCenter(uint16_t y, const char *str);  /* 按当前字体水平居中 */

/*---------------------------- 中文文本 ----------------------------*/
/* 绘制单个汉字（16x16 点阵），code 为 Unicode 码点。
 * 颜色沿用 LCD_SetColors 设置的前景色/背景色；返回 0=成功，1=字库未收录。 */
uint8_t  LCD_DrawChinese(uint16_t x, uint16_t y, uint16_t code);
/* 按码点查找字模（定义在 lcd_fonts.c），返回 32 字节点阵；未收录返回 0 */
const uint8_t *LCD_CN_GetGlyph(uint16_t code);

/*---------------------------- 位图 ----------------------------*/
/* 绘制任意单色位图（1=前景色，0=背景色，行优先，MSB 在左）。
 * w/h 为像素尺寸，bitmap 每行 (w+7)/8 字节。 */
void     LCD_DrawBitmap(uint16_t x, uint16_t y, uint16_t w, uint16_t h,
                        const uint8_t *bitmap);
/* 返回龙/凤剪影位图（64x64）。kind: 0=龙, 1=凤 */
const uint8_t *LCD_GetTotemBitmap(uint8_t kind);

#endif /* __BSP_LCD_H */
