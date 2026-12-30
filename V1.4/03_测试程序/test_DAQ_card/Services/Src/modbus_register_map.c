#include "modbus_register_map.h"

#include "main.h"
#include "datahub.h"
#include "digital_io_service.h"
#include "io_logic_engine.h"
#include "ad7606_service.h"
#include "rs485_uart.h"

#if MODBUS_REGISTER_TEST_MODE
static uint16_t modbus_test_output_mask;

static uint16_t modbus_test_counter(void)
{
  return (uint16_t)((HAL_GetTick() / 100U) & 0x00FFU);
}
#endif

#if !MODBUS_REGISTER_TEST_MODE
static int16_t modbus_scale_angle(float degrees)
{
  float scaled = degrees * 100.0f;

  if (scaled > 32767.0f)
  {
    return 32767;
  }

  if (scaled < -32768.0f)
  {
    return -32768;
  }

  if (scaled >= 0.0f)
  {
    scaled += 0.5f;
  }
  else
  {
    scaled -= 0.5f;
  }

  return (int16_t)scaled;
}
#endif

static uint16_t modbus_as_u16(int16_t value)
{
  return (uint16_t)value;
}

int MODBUS_REGISTER_ReadHolding(uint16_t address, uint16_t *value)
{
#if !MODBUS_REGISTER_TEST_MODE
  DataHubImuData imu;
  DataHubAd7606Data ad7606;
#endif
#if MODBUS_REGISTER_TEST_MODE
  uint16_t counter = modbus_test_counter();
#endif

  if (value == 0)
  {
    return 0;
  }

  switch (address)
  {
    case 0x0000U:
#if MODBUS_REGISTER_TEST_MODE
      *value = 0x000FU;
#else
      DataHub_GetImu(&imu);
      DataHub_GetAd7606(&ad7606);
      *value = (uint16_t)((imu.imu_ready ? 0x0001U : 0U) |
                          (ad7606.ad7606_ready ? 0x0002U : 0U) |
                          ((imu.imu_ready && (imu.last_read_rslt == 0)) ? 0x0004U : 0U) |
                          (ad7606.last_read_ok ? 0x0008U : 0U));
#endif
      return 1;

    case 0x0001U:
#if MODBUS_REGISTER_TEST_MODE
      *value = (uint16_t)(0x005AU ^ ((counter & 0x01U) != 0U ? 0x00A5U : 0U));
#else
      *value = DIGITAL_IO_SERVICE_ReadInputs();
#endif
      return 1;

    case 0x0002U:
#if MODBUS_REGISTER_TEST_MODE
      *value = modbus_test_output_mask;
#else
      *value = DIGITAL_IO_SERVICE_GetOutputMask();
#endif
      return 1;

    case 0x0003U:
#if MODBUS_REGISTER_TEST_MODE
      *value = (uint16_t)BSP_AD7606_TEST_PASS;
#else
      {
        AD7606_SERVICE_Diagnostics diagnostics;
        AD7606_SERVICE_GetDiagnostics(&diagnostics);
        *value = (uint16_t)diagnostics.self_test;
      }
#endif
      return 1;

    default:
      break;
  }

  if ((address >= 0x0010U) && (address < 0x0018U))
  {
#if MODBUS_REGISTER_TEST_MODE
    *value = (uint16_t)(1000U + ((address - 0x0010U) * 10U) + counter);
#else
    DataHub_GetAd7606(&ad7606);
    *value = modbus_as_u16(ad7606.raw[address - 0x0010U]);
#endif
    return 1;
  }

  if ((address >= 0x0020U) && (address < 0x0026U))
  {
#if MODBUS_REGISTER_TEST_MODE
    *value = (uint16_t)(200U + ((address - 0x0020U) * 20U) + counter);
#else
    DataHub_GetImu(&imu);
    switch (address - 0x0020U)
    {
      case 0U: *value = modbus_as_u16(imu.accel_raw_x); break;
      case 1U: *value = modbus_as_u16(imu.accel_raw_y); break;
      case 2U: *value = modbus_as_u16(imu.accel_raw_z); break;
      case 3U: *value = modbus_as_u16(imu.gyro_raw_x); break;
      case 4U: *value = modbus_as_u16(imu.gyro_raw_y); break;
      default: *value = modbus_as_u16(imu.gyro_raw_z); break;
    }
#endif
    return 1;
  }

  if ((address >= 0x0030U) && (address < 0x0033U))
  {
#if MODBUS_REGISTER_TEST_MODE
    switch (address - 0x0030U)
    {
      case 0U: *value = modbus_as_u16((int16_t)(1200 + counter)); break;
      case 1U: *value = modbus_as_u16((int16_t)(-450 + counter)); break;
      default: *value = modbus_as_u16((int16_t)(890 + counter)); break;
    }
#else
    DataHub_GetImu(&imu);
    switch (address - 0x0030U)
    {
      case 0U: *value = modbus_as_u16(modbus_scale_angle(imu.euler.roll)); break;
      case 1U: *value = modbus_as_u16(modbus_scale_angle(imu.euler.pitch)); break;
      default: *value = modbus_as_u16(modbus_scale_angle(imu.euler.yaw)); break;
    }
#endif
    return 1;
  }

  if ((address >= 0x0040U) && (address < 0x0044U))
  {
    /* RS485 链路统计：真实计数，不受 MODBUS_REGISTER_TEST_MODE 影响。 */
    RS485_UART_Stats stats;

    RS485_UART_GetStats(&stats);
    switch (address - 0x0040U)
    {
      case 0U: *value = (uint16_t)(stats.rx_frames & 0xFFFFU); break;
      case 1U: *value = (uint16_t)(stats.bad_frames & 0xFFFFU); break;
      case 2U: *value = (uint16_t)(stats.dropped & 0xFFFFU); break;
      default: *value = (uint16_t)(stats.tx_frames & 0xFFFFU); break;
    }
    return 1;
  }

  /*
   * 0x0050 ~ 0x005B：联合控制器（数字 IO + IO 逻辑虚拟机）实时数据。
   * 真实数据，不受 MODBUS_REGISTER_TEST_MODE 影响。
   */
  if ((address >= 0x0050U) && (address <= 0x005BU))
  {
    DataHubDigitalIoData dio;

    DataHub_GetDigitalIo(&dio);
    switch (address)
    {
      case 0x0050U: *value = (uint16_t)(dio.pulse_count[0] & 0xFFFFU); break;
      case 0x0051U: *value = (uint16_t)((dio.pulse_count[0] >> 16) & 0xFFFFU); break;
      case 0x0052U: *value = (uint16_t)(dio.pulse_count[1] & 0xFFFFU); break;
      case 0x0053U: *value = (uint16_t)((dio.pulse_count[1] >> 16) & 0xFFFFU); break;
      case 0x0054U: *value = (uint16_t)dio.pulse_frequency_hz[0]; break;
      case 0x0055U: *value = (uint16_t)dio.pulse_frequency_hz[1]; break;
      case 0x0056U:
        *value = (uint16_t)((IO_LOGIC_ENGINE_GetFreqClass(1U) << 8) |
                            IO_LOGIC_ENGINE_GetFreqClass(0U));
        break;
      case 0x0057U:
        *value = (uint16_t)((IO_LOGIC_ENGINE_GetRunState() << 8) |
                            (dio.ext_mode << 4) |
                            IO_LOGIC_ENGINE_GetCurrentMode());
        break;
      case 0x0058U: *value = dio.input_mask; break;
      case 0x0059U: *value = (uint16_t)(IO_LOGIC_ENGINE_GetStatusFlags() | dio.status_flags); break;
      case 0x005AU: *value = IO_LOGIC_ENGINE_GetAoVoltageMv(); break;
      default:      *value = IO_LOGIC_ENGINE_GetAoCurrentUa(); break;
    }
    return 1;
  }

  return 0;
}

int MODBUS_REGISTER_IsWritable(uint16_t address)
{
  return (address == 0x0002U) ? 1 : 0;
}

int MODBUS_REGISTER_IsValueValid(uint16_t address, uint16_t value)
{
  const uint16_t valid_output_mask = 0x03FFU;

  return MODBUS_REGISTER_IsWritable(address) &&
         ((value & (uint16_t)~valid_output_mask) == 0U);
}

int MODBUS_REGISTER_WriteHolding(uint16_t address, uint16_t value)
{
  if (!MODBUS_REGISTER_IsValueValid(address, value))
  {
    return 0;
  }

#if MODBUS_REGISTER_TEST_MODE
  modbus_test_output_mask = value;
#endif
  /* 测试模式同样驱动真实 GPIO，便于上位机/串口助手逐通道硬件自检（写 0x0002）。 */
  DIGITAL_IO_SERVICE_SetOutputMask(value);
  return 1;
}
