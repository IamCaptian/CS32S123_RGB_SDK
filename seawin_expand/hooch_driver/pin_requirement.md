硬件IO:
QSPI
RGB（SPI）
蜂鸣器（SPI） PB5
振动（PWM）
离线语音（UART）

暂定 SPI:
PG5   ← 不可用：它是 SPI0/XIP Flash 的 DO（代码取指用），SPI0/SPI2-G1 都映射到 PG4/PG5，用它会死机
PE10  ← SPI2_DO_G4 可以用，但 SPI2 属于 GPU 电源域（gpu_init 才会开 PWRCON4.BIT2 和 SPI2 时钟），GPU 一关 SPI2 就没了




QSPI 时钟 SCL PA4 QSPI 片选 CS PA5 QSPI 数据 D0 PA2 QSPI 数据 D1 PA3 QSPI 数据 D2 PA1 QSPI 数据 D3 PA0 复位 RST PA7 TE（撕裂同步中断） PA6（INT2）

IC SCL PB9 IIC SDA PB8 中断 INT PB10（INT3，内部上拉、下降沿唤醒） 复位 RST PA11