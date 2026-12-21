#include "dht11.h"
#include "systick.h"

/* 时序参数
 * 【2026-12-16 修复】原代码用 delay_us(1) 累加高电平宽度、以 50 为阈值判 0/1，
 * 但 delay_us(1) 每次调用都有 SysTick 重装+轮询的固定开销，实测每循环约 1.7us，
 * 导致"1"(71us)只累加到约 41、"0"(24us)约 14，都达不到 50 → 全部误判为 0。
 * 现改为"延时 40us 后读电平"法：0 的高电平 26~28us 已转低，1 的 70us 仍为高，
 * 在 28~70us 之间取 40us 采样，容差大且已在实机验证可读出正确温湿度。 */
#define DHT_SAMPLE_DELAY_US    40
#define DHT_WAIT_TIMEOUT_US    100

/* 把数据脚配置为推挽输出（主机驱动总线） */
static void DHT11_Mode_Output(void) {
  GPIO_InitTypeDef g;
  g.GPIO_Pin   = DHT11_PIN;
  g.GPIO_Mode  = GPIO_Mode_Out_PP;
  g.GPIO_Speed = GPIO_Speed_50MHz;
  GPIO_Init(DHT11_PORT, &g);
}

/* 把数据脚配置为上拉输入（释放总线，读取传感器） */
static void DHT11_Mode_Input(void) {
  GPIO_InitTypeDef g;
  g.GPIO_Pin  = DHT11_PIN;
  g.GPIO_Mode = GPIO_Mode_IPU;
  GPIO_Init(DHT11_PORT, &g);
}

/* 读取一个数据位：等低->高后，延时 40us 再读电平判定
 * 数据位起始为约 54us 低电平，随后高电平：0 为 26~28us，1 为 70us。
 * 在变高后延时 40us 采样：若是"0"此时已回落为低，若是"1"仍为高。 */
static uint8_t DHT11_Read_Bit(void) {
  uint16_t cnt = 0;

  // 等低电平开始（每位前约 54us 低电平）
  while (GPIO_ReadInputDataBit(DHT11_PORT, DHT11_PIN) == 1) {
    if (++cnt > DHT_WAIT_TIMEOUT_US) return 2;   // 超时
    delay_us(1);
  }
  // 等低电平结束（转高）
  cnt = 0;
  while (GPIO_ReadInputDataBit(DHT11_PORT, DHT11_PIN) == 0) {
    if (++cnt > DHT_WAIT_TIMEOUT_US) return 2;
    delay_us(1);
  }
  // 关键点：变高后延时 40us 再读电平（不要用累加计数测宽度）
  delay_us(DHT_SAMPLE_DELAY_US);
  return GPIO_ReadInputDataBit(DHT11_PORT, DHT11_PIN) ? 1 : 0;
}

/* 读取一个字节，高位先传 */
static uint8_t DHT11_Read_Byte(void) {
  uint8_t i, byte = 0, bit;
  for (i = 0; i < 8; i++) {
    bit = DHT11_Read_Bit();
    if (bit > 1) return 0xFF;                    // 超时错误标记
    byte = (uint8_t)((byte << 1) | bit);
  }
  return byte;
}

void DHT11_Init(void) {
  RCC_APB2PeriphClockCmd(DHT11_RCC, ENABLE);
  DHT11_Mode_Output();
  GPIO_SetBits(DHT11_PORT, DHT11_PIN);           // 空闲高电平
}

/*
 * 读取一次数据：0=成功，非 0=失败。
 *   返回码（便于调试定位）：
 *     1 = 起始信号后无应答（拉低后总线一直高，传感器没接/上拉缺失）
 *     2 = 应答后数据位读超时
 *     3 = 校验和错误
 *     4 = 全 0 无效数据
 * 注意：调用方需保证两次调用间隔 >= 2s（说明书要求），main 里用延时实现。
 */
uint8_t DHT11_Read(DHT11_Data *data) {
  uint8_t d[5], i, sum;
  uint16_t cnt = 0;

  // 起始信号：主机拉低 20ms（Tbe 18~30ms）
  DHT11_Mode_Output();
  GPIO_ResetBits(DHT11_PORT, DHT11_PIN);
  delay_ms(20);
  GPIO_SetBits(DHT11_PORT, DHT11_PIN);
  delay_us(13);                                  // Tgo 10~35us
  DHT11_Mode_Input();                            // 释放总线

  // 应答信号：传感器拉低约 83us，再拉高约 87us
  while (GPIO_ReadInputDataBit(DHT11_PORT, DHT11_PIN) == 1) {
    if (++cnt > DHT_WAIT_TIMEOUT_US) return 1;
    delay_us(1);
  }
  cnt = 0;
  while (GPIO_ReadInputDataBit(DHT11_PORT, DHT11_PIN) == 0) {
    if (++cnt > DHT_WAIT_TIMEOUT_US) return 1;
    delay_us(1);
  }

  // 接收 40bit = 5 字节
  for (i = 0; i < 5; i++) {
    d[i] = DHT11_Read_Byte();
    if (d[i] == 0xFF) return 2;
  }

  // 校验：前 4 字节之和 = 校验字节
  sum = (uint8_t)(d[0] + d[1] + d[2] + d[3]);
  if (sum != d[4]) return 3;

  // 健壮性：全 0 数据会因 0+0+0+0=0 恰好通过校验，需显式拦截
  if (d[0] == 0 && d[1] == 0 && d[2] == 0 && d[3] == 0) return 4;

  data->hum_int  = d[0];
  data->hum_dec  = d[1];
  data->temp_int = d[2];
  data->temp_dec = d[3] & 0x7F;
  data->negative = (d[3] & 0x80) ? 1 : 0;
  data->humidity    = (float)d[0] + (float)d[1] / 10.0f;
  data->temperature = (float)d[2] + (float)data->temp_dec / 100.0f;
  if (data->negative) data->temperature = -data->temperature;

  return 0;
}
