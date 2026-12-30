#include "modbus_register_map.h"
#include "board_v2.h"
#if BOARD_V2_ENABLE_CELLULAR
#include "cellular.h"
#endif

#include "datahub.h"
#include "bsp_current_input.h"
#include "bsp_motion.h"
#include "digital_io_service.h"
#include "ad7606_service.h"
#include "rs485_uart.h"
#include "io_logic_engine.h"
#include "modbus_master.h"

#define MODBUS_RS485_DATA_BASE             0x0080U
#define MODBUS_RS485_DATA_END              0x027FU
#define MODBUS_RS485_ACTIVE_COUNT_REG      0x0280U
#define MODBUS_RS485_CAPACITY_REG          0x0281U
#define MODBUS_RS485_GENERATION_HIGH_REG   0x0282U
#define MODBUS_RS485_GENERATION_LOW_REG    0x0283U
#define MODBUS_RS485_STAGED_COUNT_REG      0x0284U
#define MODBUS_RS485_APPLY_REG             0x0285U
#define MODBUS_RS485_APPLY_MAGIC           0xA55AU
#define MODBUS_RS485_METADATA_BASE         0x0300U
#define MODBUS_RS485_METADATA_END          0x03FFU
#define MODBUS_RS485_METADATA_REGS         8U
#define MODBUS_RS485_STAGING_BASE          0x0400U
#define MODBUS_RS485_STAGING_END           0x04BFU
#define MODBUS_RS485_STAGING_REGS          6U
#define MODBUS_RS485_ACTIVE_BASE           0x0500U
#define MODBUS_RS485_ACTIVE_END            0x05BFU

static uint16_t modbus_as_u16(int16_t value)
{
  return (uint16_t)value;
}

static uint16_t modbus_u32_high(uint32_t value)
{
  return (uint16_t)(value >> 16);
}

static uint16_t modbus_u32_low(uint32_t value)
{
  return (uint16_t)value;
}

static uint16_t modbus_u64_word(uint64_t value, uint8_t word_index)
{
  return (uint16_t)(value >> ((3U - word_index) * 16U));
}

/* One FC03 request owns its copies. Contiguous reads visit each sensor
 * or configuration row only once, so one row of scratch space suffices. */
typedef struct
{
  DataHubAd7606Data ad7606;
  DataHubDigitalIoData digital_io;
  BSP_CurrentReading current[2];
  RS485_UART_Stats stats;
  DataHubRs485SensorData sensor;
  ModbusMasterPollEntry entry;
  uint32_t generation;
  uint16_t entry_key;
  uint8_t sensor_index;
  uint8_t current_ok;
} ReadSnapshot;

static void prepare_snapshot(ReadSnapshot *s, uint16_t first, uint16_t last)
{
  s->sensor_index = UINT8_MAX;
  s->entry_key = UINT16_MAX;
  if (first == 0U || (first <= 10U && last >= 10U) ||
      (first <= 0x15U && last >= 0x12U))
    DataHub_GetAd7606(&s->ad7606);
  if ((first <= 1U && last >= 1U) || (first <= 0x58U && last >= 0x40U) ||
      (first <= 0x7BU && last >= 0x70U))
    DataHub_GetDigitalIo(&s->digital_io);
  if ((first <= 10U && last >= 10U) || (first <= 0x11U && last >= 0x10U) ||
      (first <= 0x1BU && last >= 0x18U))
    s->current_ok = (uint8_t)BSP_CURRENT_INPUT_GetPair(s->current);
  if (first <= 0x63U && last >= 0x60U) RS485_UART_GetStats(&s->stats);
  if (first <= MODBUS_RS485_GENERATION_LOW_REG && last >= MODBUS_RS485_GENERATION_HIGH_REG)
    s->generation = MODBUS_MASTER_GetConfigGeneration();
}

static void read_sensor(ReadSnapshot *s, uint8_t index)
{
  if (s->sensor_index == index) return;
  DataHub_GetRs485Sensor(index, &s->sensor);
  s->sensor_index = index;
}

static int read_word(ReadSnapshot *s, uint16_t address, uint16_t *value)
{
#if BOARD_V2_ENABLE_CELLULAR
  if (address >= 0x0290U && address <= 0x029FU) return Cell_Read(address,value);
#endif
  /* 0x0000..0x001F can be polled in one FC03 request on either transport.
   * These are commanded timer values, not position/speed feedback. */
  if (address >= 0x000CU && address <= 0x000FU)
  {
    *value = BSP_MOTION_GetServoUs((uint8_t)(address - 0x000CU + 1U));
    return 1;
  }
  if (address == 0x001CU || address == 0x001DU)
  {
    *value = modbus_as_u16(BSP_MOTION_GetMotorPermille((uint8_t)(address - 0x001CU + 1U)));
    return 1;
  }
  switch (address)
  {
    case 0x0000U:
      *value = (uint16_t)((s->ad7606.ad7606_ready ? 0x0002U : 0U) |
                          (s->ad7606.last_read_ok ? 0x0008U : 0U));
      return 1;

    case 0x0001U:
      *value = s->digital_io.input_mask;
      return 1;

    case 0x0002U:
      /*
       * 输出掩码只读回读：板卡 4 路物理输出完全由 IO 规则引擎驱动，
       * 上位机写本寄存器不再直接拉继电器/晶体管。要影响输出请下载
       * IOCF 规则或写 0x0005 远程命令字。
       */
      *value = IO_LOGIC_ENGINE_GetOutputMask();
      return 1;

    case 0x0003U:
      {
        AD7606_SERVICE_Diagnostics diagnostics;
        AD7606_SERVICE_GetDiagnostics(&diagnostics);
        *value = (uint16_t)diagnostics.health;
      }
      return 1;

    case 0x0004U:
      *value = DataHub_GetRs485OnlineMask();
      return 1;

    case 0x0005U: *value = IO_LOGIC_ENGINE_GetRemoteCommand(); return 1;
    case 0x0006U:
      /* bit0: snapshot inputs; bit1: current-breath opcode. */
      *value = 0x0003U;
      return 1;

    case 0x0007U: *value = BOARD_V2_ID; return 1;
    case 0x001EU: *value = (BOARD_FW_MAJOR << 8) | BOARD_FW_MINOR; return 1;
    case 0x001FU: *value = BOARD_FW_PATCH; return 1;
    case 0x0008U: *value = BOARD_V2_OUTPUT_MASK; return 1;
    case 0x0009U: *value = BOARD_V2_ANALOG_MASK; return 1;
    case 0x000BU:
      *value = (uint16_t)((BSP_MOTION_IsReady() ? 0x0100U : 0U) | BSP_MOTION_ReadAB());
      return 1;
    case 0x000AU:
      {
        *value = s->current_ok ? 0x03U : 0U;
        if (s->ad7606.ad7606_ready && s->ad7606.last_read_ok) *value |= 0x3CU;
      }
      return 1;
    default:
      break;
  }

  /* Logical AI1/AI2 for the existing loopback view, plus native ADC3 and uA. */
  if ((address == 0x0010U) || (address == 0x0011U) ||
      ((address >= 0x0018U) && (address <= 0x001BU)))
  {
    const BSP_CurrentReading *current = &s->current[address & 1U];
    *value = address < 0x0018U ? current->legacy_code :
             (address < 0x001AU ? current->raw : current->ua);
    return 1;
  }
  if ((address >= 0x0012U) && (address < 0x0018U))
  {
    /* RF1..RF4 use AD7606 V1..V4. The remaining two slots are reserved. */
    *value = address <= 0x0015U ? modbus_as_u16(s->ad7606.raw[address - 0x0012U]) : 0U;
    return 1;
  }

  if ((address >= 0x0040U) && (address <= 0x0058U))
  {
    uint32_t encoded_value;

    switch (address)
    {
      case 0x0040U: *value = modbus_u64_word(s->digital_io.pulse_count[0], 0U); break;
      case 0x0041U: *value = modbus_u64_word(s->digital_io.pulse_count[0], 1U); break;
      case 0x0042U: *value = modbus_u64_word(s->digital_io.pulse_count[0], 2U); break;
      case 0x0043U: *value = modbus_u64_word(s->digital_io.pulse_count[0], 3U); break;
      case 0x0044U: *value = modbus_u64_word(s->digital_io.pulse_count[1], 0U); break;
      case 0x0045U: *value = modbus_u64_word(s->digital_io.pulse_count[1], 1U); break;
      case 0x0046U: *value = modbus_u64_word(s->digital_io.pulse_count[1], 2U); break;
      case 0x0047U: *value = modbus_u64_word(s->digital_io.pulse_count[1], 3U); break;
      case 0x0048U: *value = modbus_u32_high(s->digital_io.pulse_frequency_hz[0]); break;
      case 0x0049U: *value = modbus_u32_low(s->digital_io.pulse_frequency_hz[0]); break;
      case 0x004AU: *value = modbus_u32_high(s->digital_io.pulse_frequency_hz[1]); break;
      case 0x004BU: *value = modbus_u32_low(s->digital_io.pulse_frequency_hz[1]); break;
      case 0x004CU:
        encoded_value = (uint32_t)s->digital_io.encoder_position;
        *value = modbus_u32_high(encoded_value);
        break;
      case 0x004DU:
        encoded_value = (uint32_t)s->digital_io.encoder_position;
        *value = modbus_u32_low(encoded_value);
        break;
      case 0x004EU:
        encoded_value = (uint32_t)s->digital_io.encoder_speed_cps;
        *value = modbus_u32_high(encoded_value);
        break;
      case 0x004FU:
        encoded_value = (uint32_t)s->digital_io.encoder_speed_cps;
        *value = modbus_u32_low(encoded_value);
        break;
      case 0x0050U:
        encoded_value = (uint32_t)s->digital_io.encoder_index_position;
        *value = modbus_u32_high(encoded_value);
        break;
      case 0x0051U:
        encoded_value = (uint32_t)s->digital_io.encoder_index_position;
        *value = modbus_u32_low(encoded_value);
        break;
      case 0x0052U: *value = modbus_u32_high(s->digital_io.encoder_index_count); break;
      case 0x0053U: *value = modbus_u32_low(s->digital_io.encoder_index_count); break;
      case 0x0054U: *value = modbus_u32_high(s->digital_io.encoder_error_count); break;
      case 0x0055U: *value = modbus_u32_low(s->digital_io.encoder_error_count); break;
      case 0x0056U: *value = s->digital_io.status_flags; break;
      case 0x0057U: *value = s->digital_io.normal_input_mask; break;
      default:
        *value = (uint16_t)(s->digital_io.encoder_ab_state & 0x03U);
        if (s->digital_io.encoder_direction > 0) *value |= 0x0100U;
        if (s->digital_io.encoder_direction < 0) *value |= 0x0200U;
        break;
    }
    return 1;
  }

  /*
   * RS485 link statistics (read-only), 0x0060..0x0063.
   * Cumulative counters maintained by the RS485 service since startup.
   * This block is independent of the digital IO counters at 0x0040..0x0058
   * and reports the physical Modbus link health to the host.
   */
  if ((address >= 0x0060U) && (address < 0x0064U))
  {
    switch (address - 0x0060U)
    {
      case 0U: *value = (uint16_t)(s->stats.rx_frames & 0xFFFFU); break;
      case 1U: *value = (uint16_t)(s->stats.bad_frames & 0xFFFFU); break;
      case 2U: *value = (uint16_t)(s->stats.dropped & 0xFFFFU); break;
      default: *value = (uint16_t)(s->stats.tx_frames & 0xFFFFU); break;
    }
    return 1;
  }

  /*
   * 联合控制器实时数据 (read-only), 0x0070..0x007B.
   * 由字节码虚拟机与数字IO服务联合提供，上位机联合控制器观测页面读取。
   *  0x0070/0x0071 : DI1 累计脉冲数（低/高 16 位）
   *  0x0072/0x0073 : DI2 累计脉冲数（低/高 16 位）
   *  0x0074        : DI1 实时频率（Hz）
   *  0x0075        : DI2 实时频率（Hz）
   *  0x0076        : 鉴频档位（高 8 位=DI2，低 8 位=DI1）
   *  0x0077        : 运行状态(高8) | 外部模式(bit4~7) | 当前模式(低4位)
   *  0x0078        : 输入掩码
   *  0x0079        : 状态标志（VM 故障 | 数字IO 状态）
   *  0x007A        : V2 未装电压输出，固定为零
   *  0x007B        : 模拟量输出电流（uA）
   */
  if ((address >= 0x0070U) && (address <= 0x007BU))
  {
    switch (address)
    {
      case 0x0070U: *value = (uint16_t)(s->digital_io.pulse_count[0] & 0xFFFFU); break;
      case 0x0071U: *value = (uint16_t)((s->digital_io.pulse_count[0] >> 16) & 0xFFFFU); break;
      case 0x0072U: *value = (uint16_t)(s->digital_io.pulse_count[1] & 0xFFFFU); break;
      case 0x0073U: *value = (uint16_t)((s->digital_io.pulse_count[1] >> 16) & 0xFFFFU); break;
      case 0x0074U: *value = (uint16_t)s->digital_io.pulse_frequency_hz[0]; break;
      case 0x0075U: *value = (uint16_t)s->digital_io.pulse_frequency_hz[1]; break;
      case 0x0076U:
        *value = (uint16_t)((IO_LOGIC_ENGINE_GetFreqClass(1U) << 8) |
                            IO_LOGIC_ENGINE_GetFreqClass(0U));
        break;
      case 0x0077U:
        *value = (uint16_t)((IO_LOGIC_ENGINE_GetRunState() << 8) |
                            (DIGITAL_IO_SERVICE_GetExternalMode() << 4) |
                            IO_LOGIC_ENGINE_GetCurrentMode());
        break;
      case 0x0078U: *value = s->digital_io.input_mask; break;
      case 0x0079U: *value = (uint16_t)(IO_LOGIC_ENGINE_GetStatusFlags() | s->digital_io.status_flags); break;
      case 0x007AU: *value = IO_LOGIC_ENGINE_GetAoVoltageMv(); break;
      default:      *value = IO_LOGIC_ENGINE_GetAoCurrentUa(); break;
    }
    return 1;
  }

  /* 32 个 RS485 采集项的最新数据，每项 16 个寄存器。 */
  if ((address >= MODBUS_RS485_DATA_BASE) &&
      (address <= MODBUS_RS485_DATA_END))
  {
    uint16_t item_index = (uint16_t)((address - MODBUS_RS485_DATA_BASE) /
                                     MODBUS_MASTER_REGS_PER_ITEM);
    uint16_t value_index = (uint16_t)((address - MODBUS_RS485_DATA_BASE) %
                                      MODBUS_MASTER_REGS_PER_ITEM);

    if (item_index >= MODBUS_MASTER_MAX_ITEMS)
    {
      return 0;
    }
    read_sensor(s, (uint8_t)item_index);
    *value = s->sensor.values[value_index];
    return 1;
  }

  if ((address >= MODBUS_RS485_ACTIVE_COUNT_REG) &&
      (address <= MODBUS_RS485_APPLY_REG))
  {
    switch (address)
    {
      case MODBUS_RS485_ACTIVE_COUNT_REG:
        *value = MODBUS_MASTER_GetActiveCount();
        break;
      case MODBUS_RS485_CAPACITY_REG:
        *value = MODBUS_MASTER_MAX_ITEMS;
        break;
      case MODBUS_RS485_GENERATION_HIGH_REG:
        *value = modbus_u32_high(s->generation);
        break;
      case MODBUS_RS485_GENERATION_LOW_REG:
        *value = modbus_u32_low(s->generation);
        break;
      case MODBUS_RS485_STAGED_COUNT_REG:
        *value = MODBUS_MASTER_GetStagedCount();
        break;
      case MODBUS_RS485_APPLY_REG:
        *value = MODBUS_MASTER_StorageStatus();
        break;
      default:
        *value = 0U;
        break;
    }
    return 1;
  }

  /* 每个采集项 8 个状态寄存器：身份、数量、状态、错误数和时间戳。 */
  if ((address >= MODBUS_RS485_METADATA_BASE) &&
      (address <= MODBUS_RS485_METADATA_END))
  {
    uint16_t item_index = (uint16_t)((address - MODBUS_RS485_METADATA_BASE) /
                                     MODBUS_RS485_METADATA_REGS);
    uint16_t field = (uint16_t)((address - MODBUS_RS485_METADATA_BASE) %
                                MODBUS_RS485_METADATA_REGS);

    if (item_index >= MODBUS_MASTER_MAX_ITEMS)
    {
      return 0;
    }
    read_sensor(s, (uint8_t)item_index);
    switch (field)
    {
      case 0U: *value = s->sensor.slave_addr; break;
      case 1U: *value = s->sensor.function; break;
      case 2U: *value = s->sensor.quantity; break;
      case 3U:
        *value = (uint16_t)((s->sensor.configured ? 0x0001U : 0U) |
                            (s->sensor.enabled ? 0x0002U : 0U) |
                            (s->sensor.last_ok ? 0x0004U : 0U));
        break;
      case 4U: *value = modbus_u32_high(s->sensor.error_count); break;
      case 5U: *value = modbus_u32_low(s->sensor.error_count); break;
      case 6U: *value = modbus_u32_high(s->sensor.timestamp_ms); break;
      default: *value = modbus_u32_low(s->sensor.timestamp_ms); break;
    }
    return 1;
  }

  /* Both tables have the same encoding. Only staging is writable. */
  if ((address >= MODBUS_RS485_STAGING_BASE && address <= MODBUS_RS485_STAGING_END) ||
      (address >= MODBUS_RS485_ACTIVE_BASE && address <= MODBUS_RS485_ACTIVE_END))
  {
    int active = address >= MODBUS_RS485_ACTIVE_BASE;
    uint16_t base = active ? MODBUS_RS485_ACTIVE_BASE : MODBUS_RS485_STAGING_BASE;
    uint8_t index = (uint8_t)((address - base) / MODBUS_RS485_STAGING_REGS);
    uint16_t field = (uint16_t)((address - base) % MODBUS_RS485_STAGING_REGS);
    if (s->entry_key != (uint16_t)(address - field))
    {
      if (!(active ? MODBUS_MASTER_GetActiveEntry(index, &s->entry) :
                     MODBUS_MASTER_GetStagedEntry(index, &s->entry))) return 0;
      s->entry_key = (uint16_t)(address - field);
    }
    switch (field)
    {
      case 0U: *value = s->entry.enabled; break;
      case 1U:
        *value = (uint16_t)(((uint16_t)s->entry.function << 8) |
                            s->entry.slave_addr);
        break;
      case 2U: *value = s->entry.reg_start; break;
      case 3U: *value = s->entry.quantity; break;
      case 4U: *value = s->entry.interval_ms; break;
      default: *value = s->entry.reserved; break;
    }
    return 1;
  }

  return 0;
}

int MODBUS_REGISTER_ReadHolding(uint16_t address, uint16_t *value)
{
  ReadSnapshot snapshot;
  if (!value) return 0;
  prepare_snapshot(&snapshot, address, address);
  return read_word(&snapshot, address, value);
}

int MODBUS_REGISTER_ReadBlock(uint16_t start, uint16_t count, uint8_t *out, uint16_t capacity)
{
  ReadSnapshot snapshot;
  uint16_t word;
  if (!out || count == 0U || count > 125U || capacity < 2U * count ||
      (uint32_t)start + count > 0x10000UL) return 0;
  prepare_snapshot(&snapshot, start, (uint16_t)(start + count - 1U));
  for (uint16_t i = 0U; i < count; ++i)
  {
    if (!read_word(&snapshot, (uint16_t)(start + i), &word)) return 0;
    out[2U * i] = (uint8_t)(word >> 8);
    out[2U * i + 1U] = (uint8_t)word;
  }
  return 1;
}

int MODBUS_REGISTER_IsWritable(uint16_t address)
{
  /*
   * 0x0002 数字输出掩码改为只读（物理输出完全由 IO 规则引擎驱动）。
   * 0x0005 远程命令字：上位机写值后由引擎字节码决定如何响应，
   *        本寄存器本身不直接动任何硬件输出。
   */
  if ((address == 0x0005U) ||
      (address == MODBUS_RS485_STAGED_COUNT_REG) ||
      (address == MODBUS_RS485_APPLY_REG))
  {
    return 1;
  }

  return ((address >= MODBUS_RS485_STAGING_BASE) &&
          (address <= MODBUS_RS485_STAGING_END)) ? 1 : 0;
}

int MODBUS_REGISTER_IsValueValid(uint16_t address, uint16_t value)
{
  uint16_t field;

  if (address == 0x0005U)
  {
    return 1;
  }
  if (address == MODBUS_RS485_STAGED_COUNT_REG)
  {
    return (value <= MODBUS_MASTER_MAX_ITEMS) ? 1 : 0;
  }
  if (address == MODBUS_RS485_APPLY_REG)
  {
    return (value == MODBUS_RS485_APPLY_MAGIC) ? 1 : 0;
  }
  if ((address < MODBUS_RS485_STAGING_BASE) ||
      (address > MODBUS_RS485_STAGING_END))
  {
    return 0;
  }

  field = (uint16_t)((address - MODBUS_RS485_STAGING_BASE) %
                     MODBUS_RS485_STAGING_REGS);
  switch (field)
  {
    case 0U:
      return (value <= 1U) ? 1 : 0;
    case 1U:
      return ((((value >> 8) == MODBUS_MASTER_FUNCTION_HOLDING) ||
               ((value >> 8) == MODBUS_MASTER_FUNCTION_INPUT)) &&
              ((value & 0x00FFU) >= 1U) &&
              ((value & 0x00FFU) <= 247U)) ? 1 : 0;
    case 3U:
      return ((value >= 1U) &&
              (value <= MODBUS_MASTER_REGS_PER_ITEM)) ? 1 : 0;
    case 4U:
      return ((value >= MODBUS_MASTER_MIN_INTERVAL_MS) &&
              (value <= MODBUS_MASTER_MAX_INTERVAL_MS)) ? 1 : 0;
    case 5U:
      return ((value <= 0x7FU) && ((value & 0x0FU) <= 7U) &&
              (((value >> 4) & 0x03U) <= 2U)) ? 1 : 0;
    default:
      return 1;
  }
}

int MODBUS_REGISTER_WriteHolding(uint16_t address, uint16_t value)
{
  ModbusMasterPollEntry entry;
  uint16_t item_index;
  uint16_t field;

  if (!MODBUS_REGISTER_IsValueValid(address, value))
  {
    return 0;
  }

  if (address == 0x0005U)
  {
    IO_LOGIC_ENGINE_SetRemoteCommand(value);
    return 1;
  }

  if (address == MODBUS_RS485_STAGED_COUNT_REG)
  {
    return MODBUS_MASTER_SetStagedCount((uint8_t)value);
  }

  if (address == MODBUS_RS485_APPLY_REG)
  {
    return MODBUS_MASTER_ApplyStaged();
  }

  item_index = (uint16_t)((address - MODBUS_RS485_STAGING_BASE) /
                          MODBUS_RS485_STAGING_REGS);
  field = (uint16_t)((address - MODBUS_RS485_STAGING_BASE) %
                     MODBUS_RS485_STAGING_REGS);
  if ((item_index >= MODBUS_MASTER_MAX_ITEMS) ||
      (MODBUS_MASTER_GetStagedEntry((uint8_t)item_index, &entry) == 0))
  {
    return 0;
  }

  switch (field)
  {
    case 0U:
      entry.enabled = (uint8_t)value;
      break;
    case 1U:
      entry.function = (uint8_t)(value >> 8);
      entry.slave_addr = (uint8_t)value;
      break;
    case 2U:
      entry.reg_start = value;
      break;
    case 3U:
      entry.quantity = value;
      break;
    case 4U:
      entry.interval_ms = value;
      break;
    default:
      entry.reserved = (uint8_t)value;
      break;
  }
  return MODBUS_MASTER_StageEntry((uint8_t)item_index, &entry);

}
