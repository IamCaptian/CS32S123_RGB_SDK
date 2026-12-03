#ifndef __HOOCH_BUZZER_SPI_DRIVER_H__
#define __HOOCH_BUZZER_SPI_DRIVER_H__

#include "include.h"

/*
 * SPI 蜂鸣器（只用 MOSI 输出方波数据）
 *
 * 注意：PG4/PG5 是 SPI0/XIP 的 Flash CLK/DO（代码就是从这片 Flash 取指的），
 *       SPI0 和 SPI2-G1 都映射到这两个脚，不能拿来当普通 SPI 用，否则直接死机。
 * 这里改用 SPI1-G2：CLK(PB6)、MOSI/D0(PB5)
 * （PB5/PB6 同时是 SD0-G2 和 SPI1 外挂 Flash 的脚，本工程都没有使用）
 */
#define BUZZER_SPI_TYPE         SPI_TYPE_1      // SPI1
#define BUZZER_SPI_MAP          SPI1MAP_G2      // CLK(PB6), MOSI/D0(PB5), DI/D1(PB1), D2(PB0), D3(PB7)
#define BUZZER_SPI_MOSI_IO      IO_PB5          // MOSI 引脚(仅作记录，实际由 MAP 决定)
#define BUZZER_SPI_CS_IO        IO_NONE         // 无片选，需要时填 IO_Pxx
#define BUZZER_SPI_FREQ         1000000         // SPI 时钟 1MHz -> 1bit = 1us

/* “哒”一声的方波参数（与 BK7258 版本默认值一致：5000Hz / 70% / 3ms） */
#define BUZZER_DING_FREQ_HZ     5000            // 方波频率
#define BUZZER_DING_DUTY        70              // 占空比(0~100)
#define BUZZER_DING_TIME_US     3000            // 持续时间(us)

/**
 * @brief 初始化蜂鸣器 SPI（DMA 发送）
 * @return ERR_SPI_SUCCESS 成功，其他为失败原因
 **/
Err_Spi hooch_buzzer_spi_init(void);

/**
 * @brief 用 SPI DMA 阻塞发送一段数据
 * @param[in] buf 发送缓冲区，建议 4 字节对齐
 * @param[in] len 发送长度(字节)
 * @return ERR_SPI_SUCCESS 成功，其他为失败原因
 **/
Err_Spi hooch_buzzer_spi_send(const u8 *buf, u32 len);

/**
 * @brief 发送“哒”一声（按 BUZZER_DING_xxx 参数生成方波，内部 DMA 阻塞发送）
 * @return ERR_SPI_SUCCESS 成功，其他为失败原因
 **/
Err_Spi hooch_buzzer_spi_ding(void);

#endif /* __HOOCH_BUZZER_SPI_DRIVER_H__ */
