/******************************************************************************
  * @file     mpu6050.c
  * @brief    MPU-6050 六轴传感器驱动（软件 I2C）+ 计步算法
  *
  * 硬件：野火指南者板载 MPU-6050
  *   SCL = PB6, SDA = PB7（开漏输出 + 外部上拉，模块自带 4.7k 上拉）
  *
  * 计步原理（峰值检测法）：
  *   走路时加速度幅值（三轴合成）会随步态周期性起伏。取三轴合加速度
  *   的模长 |a| = sqrt(ax^2 + ay^2 + az^2)，与重力基线 1g 比较：
  *   - 迈步落地瞬间 |a| 出现一个超过阈值的峰
  *   - 用"动态阈值 + 时间窗去抖 + 峰谷穿越"识别一步
  *   这里采用简洁稳健的方案：动态阈值（近期均值 + 固定偏置），
  *   检测幅值穿越阈值且与上次计步间隔 > 200ms 时计一步。
  ******************************************************************************/
#include "mpu6050.h"
#include "systick.h"

/* MPU-6050 寄存器地址 */
#define MPU_REG_WHO_AM_I    0x75
#define MPU_REG_PWR_MGMT_1  0x6B
#define MPU_REG_SMPLRT_DIV  0x19
#define MPU_REG_CONFIG      0x1A
#define MPU_REG_ACCEL_CONFIG 0x1C
#define MPU_REG_ACCEL_XOUT_H 0x3B
#define MPU_REG_ACCEL_XOUT_L 0x3C
#define MPU_REG_ACCEL_YOUT_H 0x3D
#define MPU_REG_ACCEL_YOUT_L 0x3E
#define MPU_REG_ACCEL_ZOUT_H 0x3F
#define MPU_REG_ACCEL_ZOUT_L 0x40

/* 器件地址：AD0 接地 = 0x68 */
#define MPU_ADDR            0x68
#define MPU_READ_BIT        0x01

/* 加速度量程 +-2g => 16384 LSB/g */
#define MPU_ACCEL_SCALE     16384.0f

/* 计步参数 */
#define STEP_MIN_INTERVAL_MS  200    /* 两步之间最小间隔，防止抖动重复计步 */
#define STEP_THRESHOLD_MG     150    /* 动态阈值之上的偏置（mg，即 0.15g） */
#define STEP_DYNAMIC_ALPHA    8      /* 动态均值平滑系数（1/N，N=8） */

/* ---------------- 软件 I2C 底层（SDA 读/写切换方向） ----------------
 * SCL 推挽输出（单向）；SDA 写时开漏输出、读时上拉输入。
 * 读 SDA 前必须切成输入（GPIO_Mode_IPU），才能正确读到从机驱动的
 * 电平（否则开漏输出模式下 ODR 写 1 时，从机拉低会与内部驱动冲突，
 * 且 IDR 读到的是输出锁存而非真实总线电平）。
 * 内部上拉兜底，即使模块外部上拉不良也能工作。 */

static void I2C_SCL_H(void) { GPIO_SetBits(MPU_I2C_SCL_PORT, MPU_I2C_SCL_PIN); }
static void I2C_SCL_L(void) { GPIO_ResetBits(MPU_I2C_SCL_PORT, MPU_I2C_SCL_PIN); }
static void I2C_SDA_H(void) { GPIO_SetBits(MPU_I2C_SDA_PORT, MPU_I2C_SDA_PIN); }
static void I2C_SDA_L(void) { GPIO_ResetBits(MPU_I2C_SDA_PORT, MPU_I2C_SDA_PIN); }

/* SDA 切为输出（开漏）：写数据 / 发起始位时用 */
static void I2C_SDA_Out(void)
{
    GPIO_InitTypeDef g;
    g.GPIO_Pin   = MPU_I2C_SDA_PIN;
    g.GPIO_Mode  = GPIO_Mode_Out_OD;
    g.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(MPU_I2C_SDA_PORT, &g);
}

/* SDA 切为输入（上拉）：读数据 / 等 ACK 时用，从机才能拉低总线 */
static void I2C_SDA_In(void)
{
    GPIO_InitTypeDef g;
    g.GPIO_Pin   = MPU_I2C_SDA_PIN;
    g.GPIO_Mode  = GPIO_Mode_IPU;
    g.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(MPU_I2C_SDA_PORT, &g);
}

static uint8_t I2C_SDA_Read(void)
{
    return GPIO_ReadInputDataBit(MPU_I2C_SDA_PORT, MPU_I2C_SDA_PIN);
}

static void I2C_Delay(void)
{
    delay_us(10);   /* 约 50kHz，慢速最稳，减少偶发位错误 */
}

static void I2C_Start(void)
{
    I2C_SDA_Out();
    I2C_SDA_H(); I2C_Delay();
    I2C_SCL_H(); I2C_Delay();
    I2C_SDA_L(); I2C_Delay();
    I2C_SCL_L(); I2C_Delay();
}

static void I2C_Stop(void)
{
    I2C_SDA_Out();
    I2C_SDA_L(); I2C_Delay();
    I2C_SCL_H(); I2C_Delay();
    I2C_SDA_H(); I2C_Delay();
}

static uint8_t I2C_WaitAck(void)
{
    uint8_t ack;
    I2C_SDA_In();                 /* 切输入，释放 SDA，等从机拉低 */
    I2C_Delay();
    I2C_SCL_H(); I2C_Delay();
    ack = I2C_SDA_Read();         /* 0 = ACK，1 = NACK */
    I2C_SCL_L(); I2C_Delay();
    I2C_SDA_Out();                /* 恢复输出，供后续写 */
    return ack;
}

static void I2C_SendAck(uint8_t ack)
{
    I2C_SDA_Out();
    if (ack) I2C_SDA_H(); else I2C_SDA_L();
    I2C_Delay();
    I2C_SCL_H(); I2C_Delay();
    I2C_SCL_L(); I2C_Delay();
    I2C_SDA_H();
}

static void I2C_SendByte(uint8_t byte)
{
    uint8_t i;
    I2C_SDA_Out();
    for (i = 0; i < 8; i++)
    {
        if (byte & 0x80) I2C_SDA_H(); else I2C_SDA_L();
        I2C_Delay();
        I2C_SCL_H(); I2C_Delay();
        I2C_SCL_L(); I2C_Delay();
        byte <<= 1;
    }
    I2C_SDA_H();                  /* 释放 SDA 供从机应答 */
}

static uint8_t I2C_ReadByte(uint8_t ack)
{
    uint8_t i, byte = 0;
    I2C_SDA_In();                 /* 切输入，由从机驱动 SDA */
    I2C_Delay();
    for (i = 0; i < 8; i++)
    {
        I2C_SCL_H(); I2C_Delay();
        byte <<= 1;
        if (I2C_SDA_Read()) byte |= 0x01;
        I2C_SCL_L(); I2C_Delay();
    }
    I2C_SendAck(ack);             /* 内部会切回输出 */
    return byte;
}

/* 写单个寄存器，返回 0 = 成功 */
static uint8_t MPU_WriteReg(uint8_t reg, uint8_t val)
{
    I2C_Start();
    I2C_SendByte(MPU_ADDR << 1);         /* 写地址 */
    if (I2C_WaitAck()) { I2C_Stop(); return 1; }
    I2C_SendByte(reg);
    if (I2C_WaitAck()) { I2C_Stop(); return 1; }
    I2C_SendByte(val);
    if (I2C_WaitAck()) { I2C_Stop(); return 1; }
    I2C_Stop();
    return 0;
}

/* 读单个寄存器 */
static uint8_t MPU_ReadReg(uint8_t reg)
{
    uint8_t val = 0;
    I2C_Start();
    I2C_SendByte(MPU_ADDR << 1);         /* 写地址 */
    if (I2C_WaitAck()) { I2C_Stop(); return 0; }
    I2C_SendByte(reg);
    if (I2C_WaitAck()) { I2C_Stop(); return 0; }
    I2C_Start();
    I2C_SendByte((MPU_ADDR << 1) | MPU_READ_BIT);  /* 读地址 */
    if (I2C_WaitAck()) { I2C_Stop(); return 0; }
    val = I2C_ReadByte(0);               /* 最后字节 NACK */
    I2C_Stop();
    return val;
}

/* ---------------- 对外接口 ---------------- */

uint8_t MPU6050_ReadID(void)
{
    return MPU_ReadReg(MPU_REG_WHO_AM_I);
}

/* 探测单个地址是否有 ACK 响应（写地址后看从机是否应答） */
static uint8_t I2C_ProbeAddr(uint8_t addr)
{
    uint8_t ack;
    I2C_Start();
    I2C_SendByte(addr << 1);       /* 写地址 */
    ack = I2C_WaitAck();           /* 0 = 有器件应答 */
    I2C_Stop();
    return (ack == 0) ? 1 : 0;
}

uint8_t MPU6050_ScanBus(char *buf, uint16_t buflen)
{
    uint8_t addr, found = 0;
    int     n = 0;

    buf[0] = 0;
    for (addr = 0x08; addr <= 0x77; addr++)
    {
        if (I2C_ProbeAddr(addr))
        {
            if (n < (int)buflen - 8)
                n += snprintf(buf + n, buflen - n, "0x%02X ", addr);
            found++;
        }
    }
    if (found == 0)
        snprintf(buf, buflen, "(none)");

    return found;
}

uint8_t MPU6050_Init(void)
{
    GPIO_InitTypeDef g;

    /* SCL(PB6) 推挽输出，SDA(PB7) 开漏输出（配合模块 4.7k 上拉） */
    RCC_APB2PeriphClockCmd(MPU_I2C_RCC, ENABLE);

    g.GPIO_Pin   = MPU_I2C_SCL_PIN;
    g.GPIO_Mode  = GPIO_Mode_Out_PP;      /* SCL 推挽 */
    g.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(MPU_I2C_SCL_PORT, &g);

    g.GPIO_Pin   = MPU_I2C_SDA_PIN;
    g.GPIO_Mode  = GPIO_Mode_Out_OD;      /* SDA 开漏 */
    g.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(MPU_I2C_SDA_PORT, &g);

    /* 总线空闲：SCL/SDA 置高 */
    I2C_SCL_H();
    I2C_SDA_H();
    delay_ms(20);

    /* 复位器件 */
    MPU_WriteReg(MPU_REG_PWR_MGMT_1, 0x80);
    delay_ms(100);

    /* 退出睡眠（内部 8MHz 时钟，标准唤醒值） */
    MPU_WriteReg(MPU_REG_PWR_MGMT_1, 0x00);
    delay_ms(50);

    /* 采样率分频：1kHz / (1+4) = 200Hz */
    MPU_WriteReg(MPU_REG_SMPLRT_DIV, 0x04);

    /* 数字低通滤波：DLPF=3（44Hz 加速度带宽），抑制高频抖动 */
    MPU_WriteReg(MPU_REG_CONFIG, 0x03);

    /* 加速度量程 +-2g */
    MPU_WriteReg(MPU_REG_ACCEL_CONFIG, 0x00);

    /* 校验器件是否正常：不依赖 WHO_AM_I（部分兼容芯片该寄存器返回
     * 0x00/0x07/0x70 等非标准值，但加速度寄存器完全兼容）。
     * 改为读取三轴加速度，判断数据是否"像真实重力读数"：
     *   - 静止时合加速度约 1g（三轴原始值量级 1000~16000）
     *   - 若三轴全为 0 或量级异常，说明器件未就绪/未供电
     * 连续读 3 次，只要有一次三轴不全为 0 即判定成功。 */
    {
        int i, ok = 0;
        int16_t ax, ay, az;
        delay_ms(30);                        /* 复位+唤醒后多给一点稳定时间 */
        for (i = 0; i < 3; i++)
        {
            ax = ay = az = 0;
            MPU6050_ReadAccel(&ax, &ay, &az);
            /* 有任意一轴明显偏离 0（量级 > 200），说明芯片在输出真实数据 */
            if (ax > 200 || ax < -200 ||
                ay > 200 || ay < -200 ||
                az > 200 || az < -200)
                ok++;
            delay_ms(5);
        }
        if (ok < 1)
            return 1;
    }

    return 0;
}

uint8_t MPU6050_ReadAccel(int16_t *ax, int16_t *ay, int16_t *az)
{
    uint8_t xh, xl, yh, yl, zh, zl;

    /* 逐寄存器单字节读取，避免连续读的时序错位 */
    xh = MPU_ReadReg(MPU_REG_ACCEL_XOUT_H);
    xl = MPU_ReadReg(MPU_REG_ACCEL_XOUT_L);
    yh = MPU_ReadReg(MPU_REG_ACCEL_YOUT_H);
    yl = MPU_ReadReg(MPU_REG_ACCEL_YOUT_L);
    zh = MPU_ReadReg(MPU_REG_ACCEL_ZOUT_H);
    zl = MPU_ReadReg(MPU_REG_ACCEL_ZOUT_L);

    *ax = (int16_t)((uint16_t)xh << 8 | xl);
    *ay = (int16_t)((uint16_t)yh << 8 | yl);
    *az = (int16_t)((uint16_t)zh << 8 | zl);

    return 0;
}

/* ---------------- 计步算法 ---------------- */

/* 内部状态 */
static uint32_t s_last_step_ms = 0;       /* 上次计步时间 */
static uint8_t  s_above_th = 0;           /* 当前是否处于"高于阈值"状态 */
static float    s_min = 100000.0f;        /* 记录窗口内最小值（用于动态基线） */
static float    s_max = 0.0f;             /* 记录窗口内最大值 */

uint8_t MPU6050_StepUpdate(MPU6050_Step *step)
{
    int16_t ax, ay, az;
    float   x, est, mag;        /* 合加速度模长（mg） */
    uint32_t now;

    if (MPU6050_ReadAccel(&ax, &ay, &az) != 0)
        return 1;

    /* 三轴合成加速度模长，换算成 mg（毫 g）。
     * 静止时 ≈ 1000mg（1g 重力）；走路时随步态偏离 1000，出现周期峰值。 */
    x = (float)ax * (float)ax + (float)ay * (float)ay + (float)az * (float)az;
    est = 16384.0f;                        /* 初值 ~1g 模长 */
    {
        int i;
        for (i = 0; i < 6; i++)
            est = (est + x / est) * 0.5f;
    }
    mag = est / MPU_ACCEL_SCALE * 1000.0f;

    now = millis();

    /* 更新窗口内最大/最小值，用于计算峰谷差值 */
    if (mag > s_max) s_max = mag;
    if (mag < s_min) s_min = mag;

    /* 峰谷穿越检测：
     *   偏离量超过阈值 -> 进入"高"状态；
     *   回落后 -> 若峰谷差值足够大，确认一步并计步，随后重置窗口。 */
    if (mag > 1000.0f + STEP_THRESHOLD_MG)
    {
        s_above_th = 1;
    }
    else if (s_above_th && mag < 1000.0f)
    {
        float swing = s_max - s_min;       /* 本次步态摆动幅度 */

        if (swing > STEP_THRESHOLD_MG &&
            now - s_last_step_ms >= STEP_MIN_INTERVAL_MS)
        {
            step->steps++;
            s_last_step_ms = now;
        }

        /* 重置状态和窗口，准备检测下一步 */
        s_above_th = 0;
        s_min = 100000.0f;
        s_max = 0.0f;
    }

    return 0;
}
