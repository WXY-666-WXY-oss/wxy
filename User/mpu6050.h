#ifndef __MPU6050_H
#define __MPU6050_H

#include "stm32f10x.h"

/* ======== 接线：野火指南者板载 MPU-6050（I2C1 软件模拟）========
   SCL  -> PB6
   SDA  -> PB7
   VCC  -> 3.3V
   GND  -> GND
   AD0  -> GND（器件地址 0x68）
   若换脚，只改下面 4 个宏。                                  */
#define MPU_I2C_SCL_PORT      GPIOB
#define MPU_I2C_SCL_PIN       GPIO_Pin_6
#define MPU_I2C_SDA_PORT      GPIOB
#define MPU_I2C_SDA_PIN       GPIO_Pin_7
#define MPU_I2C_RCC           RCC_APB2Periph_GPIOB

/* 计步结果结构 */
typedef struct {
    uint32_t steps;        /* 累计步数 */
    uint8_t  inited;       /* MPU-6050 是否初始化成功 */
} MPU6050_Step;

/*
 * 初始化：配置 GPIO + 软件 I2C 复位 MPU-6050 + 配置采样率/量程。
 * 返回 0 = 成功（读到了正确的 WHO_AM_I=0x68），非 0 = 失败（接线/供电问题）。
 */
uint8_t MPU6050_Init(void);

/*
 * 读取三轴加速度（原始值，量程 +-2g，即 16384 LSB/g）。
 * 返回 0 = 成功，非 0 = I2C 读取失败。
 */
uint8_t MPU6050_ReadAccel(int16_t *ax, int16_t *ay, int16_t *az);

/*
 * 计步采样：调用一次做一次步态检测（内部维护峰值/谷值状态）。
 * 建议以固定周期（如 20~50ms）周期性调用，检测到一步时 steps 自增。
 * 返回 0 = 正常，非 0 = 传感器读取失败。
 */
uint8_t MPU6050_StepUpdate(MPU6050_Step *step);

/* 读取器件 ID（WHO_AM_I，正常应为 0x68），用于诊断 */
uint8_t MPU6050_ReadID(void);

/*
 * 总线扫描：探测 0x08~0x77 范围内所有地址，看哪些器件有 ACK 响应。
 * 结果写入 buf（每个地址占 3 字符 + 空格，buf 至少 256 字节）。
 * 返回找到的器件数量。用于诊断 I2C 硬件连接。
 */
uint8_t MPU6050_ScanBus(char *buf, uint16_t buflen);

#endif /* __MPU6050_H */
