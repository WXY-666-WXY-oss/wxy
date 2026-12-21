#include "bsp_lcd.h"
#include "systick.h"    /* delay_ms()：基于 DWT 周期计数器，不占用 SysTick 中断 */
#include <string.h>     /* strlen() */

/*
 * ============================ 硬件连接 ============================
 * 野火「指南者」STM32F103VET6 + 3.2 寸 TFT LCD（8080 并口，16 位）
 *
 *   FSMC 数据线 D0~D15 : PD14 PD15 PD0 PD1 PE7~PE15 PD8 PD9 PD10
 *   片选 CS   FSMC_NE1 : PD7
 *   读   RD   FSMC_NOE : PD4
 *   写   WR   FSMC_NWE : PD5
 *   命令/数据 RS FSMC_A16: PD11
 *       -> 16 位数据宽度下 FSMC_A16 对应 HADDR[17]，
 *          所以命令地址 = 0x60000000，数据地址 = 0x60000000 + 0x20000
 *   复位 RST           : PE1  （低电平复位）
 *   背光 BL            : PD12 （低电平点亮）
 * ================================================================
 */

#define LCD_CMD_ADDR      ((volatile uint16_t *)0x60000000UL)   /* RS = 0 */
#define LCD_DATA_ADDR     ((volatile uint16_t *)0x60020000UL)   /* RS = 1 */

#define LCD_RST_PORT      GPIOE
#define LCD_RST_PIN       GPIO_Pin_1
#define LCD_BL_PORT       GPIOD
#define LCD_BL_PIN        GPIO_Pin_12

/* 背光极性：野火指南者 3.2 寸屏硬件为【低电平点亮】。
 * 若上电后屏幕全黑但背光不亮，可把下面宏改成 1 再试。 */
#define LCD_BL_ACTIVE_HIGH   0

#if (LCD_BL_ACTIVE_HIGH == 0)
#define LCD_BL_ON()       GPIO_ResetBits(LCD_BL_PORT, LCD_BL_PIN)
#define LCD_BL_OFF()      GPIO_SetBits(LCD_BL_PORT, LCD_BL_PIN)
#else
#define LCD_BL_ON()       GPIO_SetBits(LCD_BL_PORT, LCD_BL_PIN)
#define LCD_BL_OFF()      GPIO_ResetBits(LCD_BL_PORT, LCD_BL_PIN)
#endif

#define LCD_CHIP_ILI9341  0
#define LCD_CHIP_ST7789V  1

/*---------------------------- 模块内部状态 ----------------------------*/
static uint8_t  s_chip   = LCD_CHIP_ILI9341;
static uint16_t s_width  = 240;
static uint16_t s_height = 320;

static const LCD_Font_t *s_font = &LCD_Font8x16;
static uint16_t s_text_color = LCD_COLOR_WHITE;
static uint16_t s_back_color = LCD_COLOR_BLACK;

/*---------------------------- 底层读写 ----------------------------*/
static __inline void LCD_WriteCmd(uint16_t cmd)
{
    *LCD_CMD_ADDR = cmd;
}

static __inline void LCD_WriteData(uint16_t data)
{
    *LCD_DATA_ADDR = data;
}

static __inline uint16_t LCD_ReadData(void)
{
    return *LCD_DATA_ADDR;
}

/*---------------------------- GPIO / FSMC ----------------------------*/
static void LCD_GPIO_Config(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;

    /* 使能 GPIOD / GPIOE 时钟（APB2）与 FSMC 时钟（AHB） */
    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOD | RCC_APB2Periph_GPIOE, ENABLE);
    RCC_AHBPeriphClockCmd(RCC_AHBPeriph_FSMC, ENABLE);

    /* 1. FSMC 数据线 + 控制线：复用推挽输出 50MHz
     *    PD: D0=PD14 D1=PD15 D2=PD0 D3=PD1 D13=PD8 D14=PD9 D15=PD10
     *        NOE(RD)=PD4  NWE(WR)=PD5  NE1(CS)=PD7  A16(RS)=PD11      */
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_InitStructure.GPIO_Mode  = GPIO_Mode_AF_PP;
    GPIO_InitStructure.GPIO_Pin   = GPIO_Pin_0  | GPIO_Pin_1  | GPIO_Pin_4  |
                                    GPIO_Pin_5  | GPIO_Pin_7  | GPIO_Pin_8  |
                                    GPIO_Pin_9  | GPIO_Pin_10 | GPIO_Pin_11 |
                                    GPIO_Pin_14 | GPIO_Pin_15;
    GPIO_Init(GPIOD, &GPIO_InitStructure);

    /*    PE: D4~D12 = PE7~PE15                                      */
    GPIO_InitStructure.GPIO_Pin   = GPIO_Pin_7  | GPIO_Pin_8  | GPIO_Pin_9  |
                                    GPIO_Pin_10 | GPIO_Pin_11 | GPIO_Pin_12 |
                                    GPIO_Pin_13 | GPIO_Pin_14 | GPIO_Pin_15;
    GPIO_Init(GPIOE, &GPIO_InitStructure);

    /* 2. 普通推挽输出：PE1 = LCD_RST，PD12 = LCD_BL */
    GPIO_InitStructure.GPIO_Mode = GPIO_Mode_Out_PP;
    GPIO_InitStructure.GPIO_Pin  = LCD_RST_PIN;
    GPIO_Init(LCD_RST_PORT, &GPIO_InitStructure);
    GPIO_InitStructure.GPIO_Pin  = LCD_BL_PIN;
    GPIO_Init(LCD_BL_PORT, &GPIO_InitStructure);

    /* 3. 初始状态：复位脚释放（高），背光关闭（高） */
    GPIO_SetBits(LCD_RST_PORT, LCD_RST_PIN);
    LCD_BL_OFF();
}

static void LCD_FSMC_Config(void)
{
    FSMC_NORSRAMInitTypeDef        FSMC_NORSRAMInitStructure;
    FSMC_NORSRAMTimingInitTypeDef  FSMC_NORSRAMTimingInitStructure;

    /* 时序：HCLK = 72MHz，1 个 HCLK ≈ 13.9ns
     * 地址建立 1 个 HCLK，数据保持 8 个 HCLK（约 111ns），稳定可靠          */
    FSMC_NORSRAMTimingInitStructure.FSMC_AddressSetupTime      = 1;
    FSMC_NORSRAMTimingInitStructure.FSMC_AddressHoldTime       = 0;
    FSMC_NORSRAMTimingInitStructure.FSMC_DataSetupTime         = 8;
    FSMC_NORSRAMTimingInitStructure.FSMC_BusTurnAroundDuration = 0;
    FSMC_NORSRAMTimingInitStructure.FSMC_CLKDivision            = 0;
    FSMC_NORSRAMTimingInitStructure.FSMC_DataLatency           = 0;
    FSMC_NORSRAMTimingInitStructure.FSMC_AccessMode            = FSMC_AccessMode_A;

    FSMC_NORSRAMInitStructure.FSMC_Bank                  = FSMC_Bank1_NORSRAM1; /* NE1 */
    FSMC_NORSRAMInitStructure.FSMC_DataAddressMux        = FSMC_DataAddressMux_Disable;
    FSMC_NORSRAMInitStructure.FSMC_MemoryType            = FSMC_MemoryType_SRAM;
    FSMC_NORSRAMInitStructure.FSMC_MemoryDataWidth       = FSMC_MemoryDataWidth_16b;
    FSMC_NORSRAMInitStructure.FSMC_BurstAccessMode       = FSMC_BurstAccessMode_Disable;
    FSMC_NORSRAMInitStructure.FSMC_WaitSignalPolarity    = FSMC_WaitSignalPolarity_Low;
    FSMC_NORSRAMInitStructure.FSMC_WrapMode              = FSMC_WrapMode_Disable;
    FSMC_NORSRAMInitStructure.FSMC_WaitSignalActive      = FSMC_WaitSignalActive_BeforeWaitState;
    FSMC_NORSRAMInitStructure.FSMC_WriteOperation        = FSMC_WriteOperation_Enable;
    FSMC_NORSRAMInitStructure.FSMC_WaitSignal            = FSMC_WaitSignal_Disable;
    FSMC_NORSRAMInitStructure.FSMC_ExtendedMode          = FSMC_ExtendedMode_Disable;
    FSMC_NORSRAMInitStructure.FSMC_WriteBurst            = FSMC_WriteBurst_Disable;
    FSMC_NORSRAMInitStructure.FSMC_ReadWriteTimingStruct = &FSMC_NORSRAMTimingInitStructure;
    FSMC_NORSRAMInitStructure.FSMC_WriteTimingStruct     = &FSMC_NORSRAMTimingInitStructure;

    FSMC_NORSRAMInit(&FSMC_NORSRAMInitStructure);
    FSMC_NORSRAMCmd(FSMC_Bank1_NORSRAM1, ENABLE);
}

/*---------------------------- 复位与 ID ----------------------------*/
static void LCD_Reset(void)
{
    GPIO_ResetBits(LCD_RST_PORT, LCD_RST_PIN);   /* 低电平复位 */
    delay_ms(10);
    GPIO_SetBits(LCD_RST_PORT, LCD_RST_PIN);     /* 拉高释放复位 */
    delay_ms(120);                               /* 等待控制器稳定 */
}

/* 读 0x04 命令返回的 3 字节 ID：ILI9341 -> 0x009341，ST7789V -> 0x858552 */
uint32_t LCD_ReadID(void)
{
    uint16_t b1, b2, b3;

    LCD_WriteCmd(0x04);
    (void)LCD_ReadData();        /* 第 1 个返回值为无效数据 */
    b1 = LCD_ReadData();
    b2 = LCD_ReadData();
    b3 = LCD_ReadData();

    return ((uint32_t)(b1 & 0xFF) << 16) |
           ((uint32_t)(b2 & 0xFF) << 8)  |
           ((uint32_t)(b3 & 0xFF));
}

/*---------------------------- 初始化序列 ----------------------------*/
/* ILI9341 寄存器初始化（野火 3.2 寸屏标准配置，RGB565） */
static void LCD_Init_ILI9341(void)
{
    /* Power control B (CFh) */
    LCD_WriteCmd(0xCF); LCD_WriteData(0x00); LCD_WriteData(0xC1); LCD_WriteData(0x30);
    /* Power on sequence control (EDh) */
    LCD_WriteCmd(0xED); LCD_WriteData(0x64); LCD_WriteData(0x03); LCD_WriteData(0x12); LCD_WriteData(0x81);
    /* Driver timing control A (E8h) */
    LCD_WriteCmd(0xE8); LCD_WriteData(0x85); LCD_WriteData(0x10); LCD_WriteData(0x78);
    /* Power control A (CBh) */
    LCD_WriteCmd(0xCB); LCD_WriteData(0x39); LCD_WriteData(0x2C); LCD_WriteData(0x00);
                        LCD_WriteData(0x34); LCD_WriteData(0x02);
    /* Pump ratio control (F7h) */
    LCD_WriteCmd(0xF7); LCD_WriteData(0x20);
    /* Driver timing control B (EAh) */
    LCD_WriteCmd(0xEA); LCD_WriteData(0x00); LCD_WriteData(0x00);
    /* Power Control 1 (C0h) */
    LCD_WriteCmd(0xC0); LCD_WriteData(0x23);
    /* Power Control 2 (C1h) */
    LCD_WriteCmd(0xC1); LCD_WriteData(0x10);
    /* VCOM Control 1 (C5h) */
    LCD_WriteCmd(0xC5); LCD_WriteData(0x3E); LCD_WriteData(0x28);
    /* VCOM Control 2 (C7h) */
    LCD_WriteCmd(0xC7); LCD_WriteData(0x86);
    /* Memory Access Control (36h)：先给默认竖屏方向，稍后由 LCD_SetScanMode 覆盖 */
    LCD_WriteCmd(0x36); LCD_WriteData(0x48);
    /* Pixel Format Set (3Ah)：16 位 RGB565 */
    LCD_WriteCmd(0x3A); LCD_WriteData(0x55);
    /* Frame Rate Control (B1h) */
    LCD_WriteCmd(0xB1); LCD_WriteData(0x00); LCD_WriteData(0x18);
    /* Display Function Control (B6h) */
    LCD_WriteCmd(0xB6); LCD_WriteData(0x08); LCD_WriteData(0x82); LCD_WriteData(0x27);
    /* Enable 3G (F2h) */
    LCD_WriteCmd(0xF2); LCD_WriteData(0x00);
    /* Gamma Set (26h) */
    LCD_WriteCmd(0x26); LCD_WriteData(0x01);
    /* Positive Gamma Correction (E0h) */
    LCD_WriteCmd(0xE0);
    LCD_WriteData(0x0F); LCD_WriteData(0x31); LCD_WriteData(0x2B); LCD_WriteData(0x0C);
    LCD_WriteData(0x0E); LCD_WriteData(0x08); LCD_WriteData(0x4E); LCD_WriteData(0xF1);
    LCD_WriteData(0x37); LCD_WriteData(0x07); LCD_WriteData(0x10); LCD_WriteData(0x03);
    LCD_WriteData(0x0E); LCD_WriteData(0x09); LCD_WriteData(0x00);
    /* Negative Gamma Correction (E1h) */
    LCD_WriteCmd(0xE1);
    LCD_WriteData(0x00); LCD_WriteData(0x0E); LCD_WriteData(0x14); LCD_WriteData(0x03);
    LCD_WriteData(0x11); LCD_WriteData(0x07); LCD_WriteData(0x31); LCD_WriteData(0xC1);
    LCD_WriteData(0x48); LCD_WriteData(0x08); LCD_WriteData(0x0F); LCD_WriteData(0x0C);
    LCD_WriteData(0x31); LCD_WriteData(0x36); LCD_WriteData(0x0F);
    /* Sleep Out (11h) + 120ms，Display ON (29h) */
    LCD_WriteCmd(0x11);
    delay_ms(120);
    LCD_WriteCmd(0x29);
}

/* ST7789V 寄存器初始化（部分批次 3.2 寸屏使用该控制器，兼容处理） */
static void LCD_Init_ST7789V(void)
{
    LCD_WriteCmd(0x11);                 /* Sleep Out */
    delay_ms(120);
    LCD_WriteCmd(0x36); LCD_WriteData(0x00);
    LCD_WriteCmd(0x3A); LCD_WriteData(0x55);   /* RGB565 */
    LCD_WriteCmd(0xB2); LCD_WriteData(0x0C); LCD_WriteData(0x0C); LCD_WriteData(0x00);
                        LCD_WriteData(0x33); LCD_WriteData(0x33);
    LCD_WriteCmd(0xB7); LCD_WriteData(0x35);
    LCD_WriteCmd(0xBB); LCD_WriteData(0x19);
    LCD_WriteCmd(0xC0); LCD_WriteData(0x2C);
    LCD_WriteCmd(0xC2); LCD_WriteData(0x01);
    LCD_WriteCmd(0xC3); LCD_WriteData(0x12);
    LCD_WriteCmd(0xC4); LCD_WriteData(0x20);
    LCD_WriteCmd(0xC6); LCD_WriteData(0x0F);
    LCD_WriteCmd(0xD0); LCD_WriteData(0xA4); LCD_WriteData(0xA1);
    LCD_WriteCmd(0xE0);
    LCD_WriteData(0xD0); LCD_WriteData(0x04); LCD_WriteData(0x0D); LCD_WriteData(0x11);
    LCD_WriteData(0x13); LCD_WriteData(0x2B); LCD_WriteData(0x3F); LCD_WriteData(0x54);
    LCD_WriteData(0x4C); LCD_WriteData(0x18); LCD_WriteData(0x0D); LCD_WriteData(0x0B);
    LCD_WriteData(0x1F); LCD_WriteData(0x23);
    LCD_WriteCmd(0xE1);
    LCD_WriteData(0xD0); LCD_WriteData(0x04); LCD_WriteData(0x0C); LCD_WriteData(0x11);
    LCD_WriteData(0x13); LCD_WriteData(0x2C); LCD_WriteData(0x3F); LCD_WriteData(0x44);
    LCD_WriteData(0x51); LCD_WriteData(0x2F); LCD_WriteData(0x1F); LCD_WriteData(0x1F);
    LCD_WriteData(0x20); LCD_WriteData(0x23);
    LCD_WriteCmd(0x21);                 /* IPS 屏开启反显 */
    LCD_WriteCmd(0x29);                 /* Display ON */
}

/*---------------------------- 显示窗口 ----------------------------*/
static void LCD_SetWindow(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1)
{
    LCD_WriteCmd(0x2A);                 /* 列地址范围 */
    LCD_WriteData(x0 >> 8); LCD_WriteData(x0 & 0xFF);
    LCD_WriteData(x1 >> 8); LCD_WriteData(x1 & 0xFF);

    LCD_WriteCmd(0x2B);                 /* 行地址范围 */
    LCD_WriteData(y0 >> 8); LCD_WriteData(y0 & 0xFF);
    LCD_WriteData(y1 >> 8); LCD_WriteData(y1 & 0xFF);

    LCD_WriteCmd(0x2C);                 /* 开始写 GRAM */
}

/*
 * 设置 GRAM 扫描方向（0~7）
 *   0x36 参数 = 颜色顺序位 | (option << 5)
 *   option 的 bit5/6/7 分别对应 MV/MX/MY：
 *     偶模式(0/2/4/6)：X 方向 240，Y 方向 320（竖屏）
 *     奇模式(1/3/5/7)：X 方向 320，Y 方向 240（横屏）
 *   0、3、5、6 模式文字不镜像；6 = 竖屏正向（野火默认，本工程使用）
 *   1 = 横屏正向（需把板子顺时针转 90° 观看）
 */
void LCD_SetScanMode(uint8_t option)
{
    uint8_t madctl;
    uint8_t color_bit = (s_chip == LCD_CHIP_ST7789V) ? 0x00 : 0x08;  /* ILI9341 用 BGR */

    if (option > 7)
    {
        return;
    }

    if (option & 0x01)
    {
        s_width  = 320;
        s_height = 240;
    }
    else
    {
        s_width  = 240;
        s_height = 320;
    }

    madctl = (uint8_t)(color_bit | (uint8_t)(option << 5));
    LCD_WriteCmd(0x36);
    LCD_WriteData(madctl);

    LCD_SetWindow(0, 0, (uint16_t)(s_width - 1), (uint16_t)(s_height - 1));
}

/*---------------------------- 对外接口 ----------------------------*/
void LCD_Init(void)
{
    uint32_t id;

    LCD_GPIO_Config();
    LCD_FSMC_Config();
    LCD_BL_OFF();
    LCD_Reset();

    /* 读 ID 自动识别控制器：0x858552 = ST7789V，其余按 ILI9341 处理 */
    id = LCD_ReadID();
    if (id == 0x858552UL)
    {
        s_chip = LCD_CHIP_ST7789V;
        LCD_Init_ST7789V();
    }
    else
    {
        s_chip = LCD_CHIP_ILI9341;
        LCD_Init_ILI9341();
    }

    LCD_SetScanMode(LCD_SCAN_MODE_DEFAULT);
    LCD_Clear(LCD_COLOR_BLACK);
    LCD_BL_ON();                        /* 初始化完成后再点亮背光，避免闪花屏 */
}

void LCD_SetBacklight(uint8_t on)
{
    if (on)
    {
        LCD_BL_ON();
    }
    else
    {
        LCD_BL_OFF();
    }
}

const char *LCD_GetChipName(void)
{
    return (s_chip == LCD_CHIP_ST7789V) ? "ST7789V" : "ILI9341";
}

uint16_t LCD_GetWidth(void)
{
    return s_width;
}

uint16_t LCD_GetHeight(void)
{
    return s_height;
}

void LCD_Fill(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint16_t color)
{
    uint32_t count;

    if (w == 0 || h == 0 || x >= s_width || y >= s_height)
    {
        return;
    }
    if ((uint32_t)x + w > s_width)
    {
        w = (uint16_t)(s_width - x);
    }
    if ((uint32_t)y + h > s_height)
    {
        h = (uint16_t)(s_height - y);
    }

    LCD_SetWindow(x, y, (uint16_t)(x + w - 1), (uint16_t)(y + h - 1));

    count = (uint32_t)w * h;
    while (count--)
    {
        *LCD_DATA_ADDR = color;
    }
}

void LCD_Clear(uint16_t color)
{
    LCD_Fill(0, 0, s_width, s_height, color);
}

void LCD_DrawPixel(uint16_t x, uint16_t y, uint16_t color)
{
    if (x >= s_width || y >= s_height)
    {
        return;
    }
    LCD_SetWindow(x, y, x, y);
    LCD_WriteData(color);
}

void LCD_DrawHLine(uint16_t x, uint16_t y, uint16_t w, uint16_t color)
{
    LCD_Fill(x, y, w, 1, color);
}

void LCD_DrawVLine(uint16_t x, uint16_t y, uint16_t h, uint16_t color)
{
    LCD_Fill(x, y, 1, h, color);
}

void LCD_DrawRect(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint16_t color)
{
    if (w == 0 || h == 0)
    {
        return;
    }
    LCD_Fill(x, y, w, 1, color);                        /* 上边 */
    LCD_Fill(x, (uint16_t)(y + h - 1), w, 1, color);    /* 下边 */
    LCD_Fill(x, y, 1, h, color);                        /* 左边 */
    LCD_Fill((uint16_t)(x + w - 1), y, 1, h, color);    /* 右边 */
}

/*---------------------------- 英文文本 ----------------------------*/
void LCD_SetFont(const LCD_Font_t *font)
{
    if (font != 0)
    {
        s_font = font;
    }
}

void LCD_SetColors(uint16_t front, uint16_t back)
{
    s_text_color = front;
    s_back_color = back;
}

uint16_t LCD_GetStringWidth(const char *str)
{
    return (uint16_t)(s_font->width * strlen(str));
}

void LCD_DrawChar(uint16_t x, uint16_t y, char ch)
{
    const uint8_t *glyph;
    uint8_t  c = (uint8_t)ch;
    uint8_t  bpr = s_font->bytes_per_row;
    uint16_t row, col;

    if (c < 0x20 || c > 0x7E)
    {
        c = (uint8_t)'?';
    }
    if ((uint32_t)x + s_font->width > s_width || (uint32_t)y + s_font->height > s_height)
    {
        return;
    }

    glyph = &s_font->data[(uint32_t)(c - 0x20) * s_font->height * bpr];

    LCD_SetWindow(x, y,
                  (uint16_t)(x + s_font->width - 1),
                  (uint16_t)(y + s_font->height - 1));

    for (row = 0; row < s_font->height; row++)
    {
        for (col = 0; col < s_font->width; col++)
        {
            uint8_t bits = glyph[(uint32_t)row * bpr + (col >> 3)];
            *LCD_DATA_ADDR = (bits & (uint8_t)(0x80U >> (col & 7))) ? s_text_color : s_back_color;
        }
    }
}

void LCD_DrawString(uint16_t x, uint16_t y, const char *str)
{
    while (*str != '\0')
    {
        LCD_DrawChar(x, y, *str++);
        x = (uint16_t)(x + s_font->width);
    }
}

void LCD_DrawStringCenter(uint16_t y, const char *str)
{
    uint16_t w = LCD_GetStringWidth(str);
    uint16_t x = (w < s_width) ? (uint16_t)((s_width - w) / 2) : 0;

    LCD_DrawString(x, y, str);
}

/*---------------------------- 中文文本 ----------------------------*/
uint8_t LCD_DrawChinese(uint16_t x, uint16_t y, uint16_t code)
{
    const uint8_t *glyph = LCD_CN_GetGlyph(code);
    uint16_t row, col;

    if (glyph == 0)
        return 1;   /* 未收录 */

    if ((uint32_t)x + 16 > s_width || (uint32_t)y + 16 > s_height)
        return 1;

    LCD_SetWindow(x, y, (uint16_t)(x + 15), (uint16_t)(y + 15));

    for (row = 0; row < 16; row++)
    {
        for (col = 0; col < 16; col++)
        {
            uint8_t bits = glyph[(uint32_t)row * 2 + (col >> 3)];
            *LCD_DATA_ADDR = (bits & (uint8_t)(0x80U >> (col & 7))) ? s_text_color : s_back_color;
        }
    }
    return 0;
}

/*---------------------------- 位图 ----------------------------*/
void LCD_DrawBitmap(uint16_t x, uint16_t y, uint16_t w, uint16_t h,
                    const uint8_t *bitmap)
{
    uint16_t row, col;
    uint8_t  bpr = (uint8_t)((w + 7) / 8);

    LCD_SetWindow(x, y, (uint16_t)(x + w - 1), (uint16_t)(y + h - 1));

    for (row = 0; row < h; row++)
    {
        for (col = 0; col < w; col++)
        {
            uint8_t bits = bitmap[(uint32_t)row * bpr + (col >> 3)];
            *LCD_DATA_ADDR = (bits & (uint8_t)(0x80U >> (col & 7))) ? s_text_color : s_back_color;
        }
    }
}
