#ifndef __HOOCH_MT3502_DRIVER_H__
#define __HOOCH_MT3502_DRIVER_H__

void kk_mt3502_init(void);
void mt3502_sensor_Read_Byte(unsigned char addr,unsigned char reg,unsigned char *data);
void mt3502_sensor_Wirte_Byte(unsigned char addr,unsigned char reg,unsigned char data);
#define MT3502_address 0x79
enum MT3502_Register_address
{
    Product_ID1 = 0x00,
    Product_ID2 = 0x01,
    Motion_Status = 0x02,
    Delta_X_Lo = 0x03,
    Delta_Y_Lo = 0x04,
    Operation_Mode = 0x05,
    Configuration = 0x06,
    Write_Protect = 0x09,
    Sleep1 = 0x0a,
    Sleep2 = 0x0b,
    Sleep3 = 0x0c,
    RES_X_Lo = 0x0d,
    RES_Y_Lo = 0x0e,
    RES_XY_Hi = 0x0f,
    Delta_XY_Hi = 0x12,
    FrameAvg = 0x1a,
    KEY_WP = 0x7f,
    KEY_DET_CFG = 0x28,
    KEY_INT_FLAG = 0x29,
    KEY_STATUS = 0x2a,
};
void MT3502_Init(void);
void MT3502_Reset(void);
void MT3502_Check_id(void);
int get_mt3502_step(void);
int get_mt3502_step_move(void);
int get_mt3502_dir_move(void);
void hooch_mt3502_reboot_gate_unlock(void);
void hooch_mt3502_reboot_gate_lock(void);
#endif







