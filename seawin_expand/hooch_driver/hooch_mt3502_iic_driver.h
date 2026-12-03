
#ifndef HOOCH_MT3502_IIC_DRIVER_H__
#define HOOCH_MT3502_IIC_DRIVER_H__



void user_i2c_init(void);
void user_i2c_convert(unsigned char mode);
void user_i2c_start(void);
void user_i2c_stop(void);
void user_i2c_write(unsigned char data);
unsigned char user_i2c_read(void);
unsigned char user_i2c_wait_ack(unsigned int wait_time);
void user_i2c_ack(unsigned char ack);
void user_i2c_continue(void);



#endif