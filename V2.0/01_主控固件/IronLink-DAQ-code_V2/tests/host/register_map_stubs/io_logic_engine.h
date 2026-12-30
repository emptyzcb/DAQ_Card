#ifndef IO_LOGIC_ENGINE_H
#define IO_LOGIC_ENGINE_H

#include <stdint.h>

uint16_t IO_LOGIC_ENGINE_GetOutputMask(void);
uint8_t IO_LOGIC_ENGINE_GetCurrentMode(void);
uint8_t IO_LOGIC_ENGINE_GetRunState(void);
uint16_t IO_LOGIC_ENGINE_GetStatusFlags(void);
uint8_t IO_LOGIC_ENGINE_GetFreqClass(uint8_t channel);
uint16_t IO_LOGIC_ENGINE_GetAoVoltageMv(void);
uint16_t IO_LOGIC_ENGINE_GetAoCurrentUa(void);
void IO_LOGIC_ENGINE_SetRemoteCommand(uint16_t cmd);
uint16_t IO_LOGIC_ENGINE_GetRemoteCommand(void);

#endif
