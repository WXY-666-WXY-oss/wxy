#include "bsp_touch.h"
#include "bsp_lcd.h"      /* LCD_GetWidth / LCD_GetHeight */
#include "systick.h"      /* delay_us */

/*
 * ============================ 硬件连接 ============================
 * XPT2046 触摸控制器（SPI 从设备，命令字 8 位，数据 12 位）
 *   CS#   : PD13
 *   CLK   : PE0
 *   DIN   : PE2   (主机 -> XPT2046，MOSI)
 *   DOUT  : PE3   (XPT2046 -> 主机，MISO)
 *   PENIRQ: PE4   (触摸中断，低电平有效)
 * 本驱动用 GPIO 软件模拟 SPI（bit-bang），时序可控、无需硬件 SPI。
 * ================================================================
 */

#define TP_CS_PORT    GPIOD
#define TP_CS_PIN     GPIO_Pin_13
#define TP_CLK_PORT   GPIOE
#define TP_CLK_PIN    GPIO_Pin_0
#define TP_DIN_PORT   GPIOE
#define TP_DIN_PIN    GPIO_Pin_2
#define TP_DOUT_PORT  GPIOE
#define TP_DOUT_PIN   GPIO_Pin_3
#define TP_IRQ_PORT   GPIOE
#define TP_IRQ_PIN    GPIO_Pin_4

#define TP_CS_LOW()   GPIO_ResetBits(TP_CS_PORT, TP_CS_PIN)
#define TP_CS_HIGH()  GPIO_SetBits(TP_CS_PORT, TP_CS_PIN)
#define TP_CLK_LOW()  GPIO_ResetBits(TP_CLK_PORT, TP_CLK_PIN)
#define TP_CLK_HIGH() GPIO_SetBits(TP_CLK_PORT, TP_CLK_PIN)
#define TP_DIN_LOW()  GPIO_ResetBits(TP_DIN_PORT, TP_DIN_PIN)
#define TP_DIN_HIGH() GPIO_SetBits(TP_DIN_PORT, TP_DIN_PIN)
#define TP_DOUT_READ()  GPIO_ReadInputDataBit(TP_DOUT_PORT, TP_DOUT_PIN)

/* XPT2046 控制字节 */
#define CMD_READ_X   0x90   /* 读 X：差分，参考电压开，12 位 */
#define CMD_READ_Y   0xD0   /* 读 Y：差分，参考电压开，12 位 */

/*---------------------------- 坐标换算状态 ----------------------------*/
/* 实机校准（野火指南者 3.2 寸竖屏 240x320，XPT2046）——三次校正：
 *   实测 rawX：左上角≈237、右上角≈1989 → X 从左到右递增，范围约 200~2100
 *   实测 rawY：上方≈1562~1672、下方(About/Back按钮处)≈537、中间≈1106
 *             → Y 从上到下递减（上大下小），需 flip_y=1；
 *               下端实际 rawY ≈ 500（不是 380），上端 ≈ 1650。
 *   故 y_min=500, y_max=1650（与实测 537 下端、1562 上端对齐）。 */
static uint16_t s_cal_x_min = 200, s_cal_x_max = 2100;
static uint16_t s_cal_y_min = 500, s_cal_y_max = 1650;
static uint8_t  s_swap_xy = 0;   /* 1 = X/Y 交换 */
static uint8_t  s_flip_x  = 0;   /* 1 = X 取反 */
static uint8_t  s_flip_y  = 1;   /* 1 = Y 取反（本屏 Y 上大下小） */

/* 边沿检测状态：上次是否按下 */
static uint8_t s_last_pressed = 0;

/*---------------------------- GPIO 初始化 ----------------------------*/
void Touch_Init(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;

    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOD | RCC_APB2Periph_GPIOE, ENABLE);

    /* 输出脚：CS / CLK / DIN */
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_InitStructure.GPIO_Mode  = GPIO_Mode_Out_PP;
    GPIO_InitStructure.GPIO_Pin   = TP_CS_PIN;
    GPIO_Init(TP_CS_PORT, &GPIO_InitStructure);
    GPIO_InitStructure.GPIO_Pin   = TP_CLK_PIN | TP_DIN_PIN;
    GPIO_Init(TP_CLK_PORT, &GPIO_InitStructure);

    /* 输入脚：DOUT / PENIRQ（上拉输入） */
    GPIO_InitStructure.GPIO_Mode = GPIO_Mode_IPU;
    GPIO_InitStructure.GPIO_Pin  = TP_DOUT_PIN | TP_IRQ_PIN;
    GPIO_Init(TP_DOUT_PORT, &GPIO_InitStructure);

    /* 初始状态：CS 拉高（不选中），CLK 空闲低，DIN 空闲低 */
    TP_CS_HIGH();
    TP_CLK_LOW();
    TP_DIN_LOW();
}

/*---------------------------- 软件 SPI ----------------------------*/
/* 发送 8 位命令，同时接收 16 位（前 12 位有效）数据。
 * XPT2046 SPI 模式 0：空闲 CLK 低，数据在 CLK 上升沿被主机采样。
 * 命令阶段：先放 DIN 数据，再拉高 CLK 产生上升沿让从机锁存。
 * 读阶段：XPT2046 在 CLK 下降沿输出下一个 bit，故应"拉高 CLK -> 读 DOUT"
 *        （在下降沿之后、即高电平期间读，或拉低后读均需与手册对齐；
 *         这里采用标准模式 0：上升沿采样，即 CLK 拉高后立即读 DOUT）。 */
static uint16_t TP_SendRead(uint8_t cmd)
{
    uint16_t val = 0;
    uint8_t i;

    TP_CS_LOW();
    delay_us(1);

    /* 发送 8 位命令（MSB 先，上升沿锁存） */
    for (i = 0; i < 8; i++)
    {
        TP_CLK_LOW();
        if (cmd & 0x80)
            TP_DIN_HIGH();
        else
            TP_DIN_LOW();
        cmd <<= 1;
        delay_us(1);
        TP_CLK_HIGH();   /* 上升沿：从机锁存 DIN */
        delay_us(1);
    }

    /* 接收 16 位（前 12 位有效，MSB 先）。
     * 第 1 个 bit 在最后 1 个命令时钟下降沿就已输出，上升沿采样。 */
    for (i = 0; i < 16; i++)
    {
        TP_CLK_LOW();
        delay_us(1);
        TP_CLK_HIGH();   /* 上升沿：采样 DOUT */
        delay_us(1);
        val <<= 1;
        if (TP_DOUT_READ())
            val |= 1;
    }

    TP_CS_HIGH();
    return (val >> 4) & 0x0FFF;   /* 去掉低 4 位无效位，得 12 位结果 */
}

/*---------------------------- 基本读取 ----------------------------*/
/* 不依赖 PENIRQ：直接读 ADC 判断是否触摸。
 * 未触摸时 XPT2046 的 DOUT 输出满量程（接近 0 或 4095，因内部下拉/上拉），
 * 触摸时读数落在正常范围。这里用"读数在合理区间内"判定为按下。 */
static uint8_t s_touch_valid = 0;   /* 最近一次读数是否有效（在触摸） */

uint8_t Touch_IsPressed(void)
{
    /* 兼容保留：仍读 PENIRQ，但用 ADC 判定为准（见 Touch_Scan）。
     * 注意：本板 PENIRQ 可能一直为低，故不要单独依赖它。 */
    return (GPIO_ReadInputDataBit(TP_IRQ_PORT, TP_IRQ_PIN) == 0) ? 1 : 0;
}

/* 读原始 ADC，多次采样取平均以消除电阻屏抖动 */
uint8_t Touch_ReadRaw(uint16_t *raw_x, uint16_t *raw_y)
{
    uint16_t x, y;
    uint32_t sx = 0, sy = 0;
    uint8_t i;

    /* 连续采样 3 次取平均，抑制电阻屏按下瞬间的读数抖动 */
    for (i = 0; i < 3; i++)
    {
        x = TP_SendRead(CMD_READ_X);
        delay_us(1);
        y = TP_SendRead(CMD_READ_Y);
        delay_us(1);
        sx += x;
        sy += y;
    }
    x = (uint16_t)(sx / 3);
    y = (uint16_t)(sy / 3);

    if (raw_x) *raw_x = x;
    if (raw_y) *raw_y = y;

    /* 判定：未触摸时 Y 读 0（或 X 读 2047 悬空值），触摸时 Y 落在 80~2000。
     * 阈值放宽到 80，覆盖屏幕右上角 rawY≈208 的情况。 */
    s_touch_valid = (y > 80 && y < 2000) ? 1 : 0;

    return 1;
}

/*---------------------------- 坐标换算 ----------------------------*/
static uint16_t Touch_MapX(uint16_t raw)
{
    uint16_t v;
    if (s_cal_x_max <= s_cal_x_min) return 0;

    if (raw < s_cal_x_min) raw = s_cal_x_min;
    if (raw > s_cal_x_max) raw = s_cal_x_max;

    v = (uint16_t)((uint32_t)(raw - s_cal_x_min) * (LCD_GetWidth() - 1)
                   / (s_cal_x_max - s_cal_x_min));
    if (s_flip_x) v = (uint16_t)(LCD_GetWidth() - 1 - v);
    return v;
}

static uint16_t Touch_MapY(uint16_t raw)
{
    uint16_t v;
    if (s_cal_y_max <= s_cal_y_min) return 0;

    if (raw < s_cal_y_min) raw = s_cal_y_min;
    if (raw > s_cal_y_max) raw = s_cal_y_max;

    v = (uint16_t)((uint32_t)(raw - s_cal_y_min) * (LCD_GetHeight() - 1)
                   / (s_cal_y_max - s_cal_y_min));
    if (s_flip_y) v = (uint16_t)(LCD_GetHeight() - 1 - v);
    return v;
}

uint8_t Touch_GetPoint(TouchPoint_t *pt)
{
    uint16_t rx, ry;

    /* 读一次 ADC；若读数无效（未触摸）直接返回 0 */
    Touch_ReadRaw(&rx, &ry);
    if (!s_touch_valid)
        return 0;

    if (s_swap_xy)
    {
        pt->raw_x = ry;
        pt->raw_y = rx;
        pt->x = Touch_MapX(ry);
        pt->y = Touch_MapY(rx);
    }
    else
    {
        pt->raw_x = rx;
        pt->raw_y = ry;
        pt->x = Touch_MapX(rx);
        pt->y = Touch_MapY(ry);
    }
    return 1;
}

TouchState_t Touch_Scan(TouchPoint_t *pt)
{
    /* 用 ADC 读数判定是否真正触摸（不依赖不可靠的 PENIRQ） */
    uint16_t rx, ry;

    Touch_ReadRaw(&rx, &ry);

    if (!s_touch_valid)
    {
        /* 无触摸 */
        s_last_pressed = 0;
        return TOUCH_NONE;
    }

    /* 有触摸：填充坐标 */
    if (pt)
    {
        if (s_swap_xy)
        {
            pt->raw_x = ry;
            pt->raw_y = rx;
            pt->x = Touch_MapX(ry);
            pt->y = Touch_MapY(rx);
        }
        else
        {
            pt->raw_x = rx;
            pt->raw_y = ry;
            pt->x = Touch_MapX(rx);
            pt->y = Touch_MapY(ry);
        }
    }

    if (!s_last_pressed)
    {
        s_last_pressed = 1;
        return TOUCH_PRESSED;   /* 刚按下，上报一次边沿 */
    }
    return TOUCH_HELD;
}

/* 复位边沿检测状态：切界面/切换场景时调用，避免上一个界面的
 * 手指抬起抖动把 s_last_pressed 锁在 1，导致新界面第一次按下
 * 无法产生 TOUCH_PRESSED 边沿。 */
void Touch_ResetPressState(void)
{
    s_last_pressed = 0;
    s_touch_valid = 0;
}

void Touch_SetCalibration(uint16_t x_min, uint16_t x_max,
                          uint16_t y_min, uint16_t y_max)
{
    s_cal_x_min = x_min; s_cal_x_max = x_max;
    s_cal_y_min = y_min; s_cal_y_max = y_max;
}

void Touch_SetOrientation(uint8_t swap_xy, uint8_t flip_x, uint8_t flip_y)
{
    s_swap_xy = swap_xy;
    s_flip_x  = flip_x;
    s_flip_y  = flip_y;
}
