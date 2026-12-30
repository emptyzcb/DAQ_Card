#ifndef BSP_MOTION_H
#define BSP_MOTION_H
#include <stdint.h>

/* Single local owner. No remote command or automatic movement at boot. */
int BSP_MOTION_Init(void);
int BSP_MOTION_IsReady(void);
void BSP_MOTION_AllOff(void);
/* Motor 1..2, -1000..1000 permille, zero = coast. */
int BSP_MOTION_SetMotor(uint8_t motor, int16_t permille);
/* Servo 1..4, 1000..2000 us at 50 Hz, zero = no pulses. */
int BSP_MOTION_SetServo(uint8_t servo, uint16_t us);
/* Timer command readback only. Inactive, invalid or uninitialized = 0. */
uint16_t BSP_MOTION_GetServoUs(uint8_t servo);
int16_t BSP_MOTION_GetMotorPermille(uint8_t motor);
/* U64/U23 (MOTER_A/B) pin levels only. No assumed encoder protocol. */
uint8_t BSP_MOTION_ReadAB(void);
#endif
