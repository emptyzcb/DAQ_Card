#ifndef TEST_W5500_HAL_H
#define TEST_W5500_HAL_H
#include <stdint.h>
typedef enum { HAL_OK, HAL_ERROR } HAL_StatusTypeDef;
typedef struct { int PeriphClockSelection, Spi45ClockSelection; } RCC_PeriphCLKInitTypeDef;
typedef struct { int Pin, Mode, Pull, Speed, Alternate; } GPIO_InitTypeDef;
typedef struct {
    void *Instance;
    struct {
        int Mode, Direction, DataSize, CLKPolarity, CLKPhase, NSS, BaudRatePrescaler;
        int FirstBit, TIMode, CRCCalculation, CRCPolynomial, NSSPMode, NSSPolarity;
        int FifoThreshold, TxCRCInitializationPattern, RxCRCInitializationPattern;
        int MasterSSIdleness, MasterInterDataIdleness, MasterReceiverAutoSusp;
        int MasterKeepIOState, IOSwap;
    } Init;
} SPI_HandleTypeDef;
enum {
    RCC_PERIPHCLK_SPI45, RCC_SPI45CLKSOURCE_D2PCLK2,
    GPIO_PIN_RESET=0, GPIO_PIN_SET=1, GPIO_PIN_11=2048, GPIO_PIN_12=4096,
    GPIO_PIN_13=8192, GPIO_PIN_14=16384, GPIO_PIN_15=32768, GPIOE,
    GPIO_MODE_AF_PP, GPIO_NOPULL, GPIO_SPEED_FREQ_VERY_HIGH, GPIO_AF5_SPI4,
    GPIO_MODE_OUTPUT_PP, GPIO_SPEED_FREQ_HIGH, GPIO_MODE_INPUT, GPIO_PULLUP,
    SPI_MODE_MASTER, SPI_DIRECTION_2LINES, SPI_DATASIZE_8BIT, SPI_POLARITY_LOW,
    SPI_PHASE_1EDGE, SPI_NSS_SOFT, SPI_BAUDRATEPRESCALER_64, SPI_FIRSTBIT_MSB,
    SPI_TIMODE_DISABLE, SPI_CRCCALCULATION_DISABLE, SPI_NSS_PULSE_ENABLE,
    SPI_NSS_POLARITY_LOW, SPI_FIFO_THRESHOLD_01DATA, SPI_CRC_INITIALIZATION_ALL_ZERO_PATTERN,
    SPI_MASTER_SS_IDLENESS_00CYCLE, SPI_MASTER_INTERDATA_IDLENESS_00CYCLE,
    SPI_MASTER_RX_AUTOSUSP_DISABLE, SPI_MASTER_KEEP_IO_STATE_DISABLE, SPI_MASTER_KEEP_IO_STATE_ENABLE, SPI_IO_SWAP_DISABLE
};
#define SPI4 ((void *)1)
#define __HAL_RCC_SPI4_CLK_ENABLE() ((void)0)
#define __HAL_RCC_GPIOE_CLK_ENABLE() ((void)0)
#define HAL_RCCEx_PeriphCLKConfig(p) ((void)(p), HAL_OK)
#define HAL_GPIO_Init(port,p) ((void)(p))
#define HAL_SPI_Init(p) ((void)(p), HAL_OK)
void HAL_GPIO_WritePin(int port,int pin,int high);
HAL_StatusTypeDef HAL_SPI_TransmitReceive(SPI_HandleTypeDef *,uint8_t *,uint8_t *,uint16_t,uint32_t);
uint32_t HAL_GetTick(void);
void HAL_Delay(uint32_t ms);
#endif
