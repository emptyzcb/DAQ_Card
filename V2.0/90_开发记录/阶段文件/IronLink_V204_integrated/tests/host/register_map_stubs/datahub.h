#ifndef DATAHUB_H
#define DATAHUB_H

#include <stdint.h>

#define BSP_AD7606_CHANNEL_COUNT       8U
#define DATAHUB_RS485_MAX_ITEMS       32U
#define DATAHUB_RS485_REGS_PER_ITEM   16U

typedef struct
{
  int ad7606_ready;
  int last_read_ok;
  int16_t raw[BSP_AD7606_CHANNEL_COUNT];
} DataHubAd7606Data;

typedef struct
{
  uint16_t input_mask;
  uint16_t normal_input_mask;
  uint16_t status_flags;
  uint64_t pulse_count[2];
  uint32_t pulse_frequency_hz[2];
  int32_t encoder_position;
  int32_t encoder_speed_cps;
  int32_t encoder_index_position;
  uint32_t encoder_index_count;
  uint32_t encoder_error_count;
  int8_t encoder_direction;
  uint8_t encoder_ab_state;
} DataHubDigitalIoData;

typedef struct
{
  uint32_t seq;
  uint32_t timestamp_ms;
  uint32_t error_count;
  uint16_t values[DATAHUB_RS485_REGS_PER_ITEM];
  uint16_t reg_start;
  uint16_t interval_ms;
  uint8_t configured;
  uint8_t enabled;
  uint8_t slave_addr;
  uint8_t function;
  uint8_t quantity;
  uint8_t last_ok;
} DataHubRs485SensorData;

void DataHub_GetAd7606(DataHubAd7606Data *ad7606);
void DataHub_GetDigitalIo(DataHubDigitalIoData *digital_io);
uint16_t DataHub_GetRs485OnlineMask(void);
void DataHub_GetRs485Sensor(uint8_t index, DataHubRs485SensorData *sensor);

#endif
