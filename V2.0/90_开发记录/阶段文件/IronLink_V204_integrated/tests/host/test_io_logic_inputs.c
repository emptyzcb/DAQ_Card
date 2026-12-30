#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "datahub.h"
#include "io_config_storage.h"
#include "io_logic_engine.h"
#include "bsp_current_input.h"
#include "bsp_motion.h"
static unsigned motion_off;
static uint8_t running = 1U;
void BSP_MOTION_AllOff(void) { ++motion_off; }

static uint8_t current_ok;
int BSP_CURRENT_INPUT_Get(uint8_t index, BSP_CurrentReading *out)
{
  *out = BSP_CURRENT_INPUT_Convert(index ? 12313U : 36938U);
  return current_ok;
}

static uint8_t image[128];
static uint32_t image_length;
static uint16_t output_mask;
static uint16_t current_breath_lo;
static uint16_t current_breath_hi;
static uint16_t current_breath_period;
static uint32_t analog_process_count;
static uint16_t voltage_output_mv;
static uint32_t voltage_breath_start_ms;
static uint8_t voltage_breath_active;
static DataHubAd7606Data analog;
static DataHubRs485SensorData sensors[DATAHUB_RS485_MAX_ITEMS];

static void build_test(uint8_t opcode, uint8_t channel, uint8_t offset,
                       uint8_t comparison, uint16_t value, uint8_t expected_valid)
{
  uint8_t *body = image + IO_LOGIC_BODY_OFFSET;
  uint8_t size = 0U;
  memset(image, 0, sizeof(image));
  image[9] = 1U;
  body[size++] = opcode;
  body[size++] = channel;
  if (opcode == 0x19U || opcode == 0x1CU)
  {
    body[size++] = expected_valid;
  }
  else
  {
    if (opcode == 0x1DU) body[size++] = offset;
    body[size++] = comparison;
    body[size++] = (uint8_t)(value >> 8);
    body[size++] = (uint8_t)value;
  }
  body[size++] = 0U;
  body[size++] = 3U;
  body[size++] = 0x20U;
  body[size++] = 0U;
  body[size++] = 1U;
  body[size++] = 0xFFU;
  image_length = IO_LOGIC_BODY_OFFSET + size;
  IO_LOGIC_ENGINE_Init();
}

static void expect_output(uint16_t expected, uint32_t now_ms)
{
  IO_LOGIC_ENGINE_Step(0U, now_ms);
  assert(IO_LOGIC_ENGINE_GetOutputMask() == expected);
  assert(output_mask == expected);
}

static void test_pulse_timing(void)
{
  /* R1 latches, T1 pulses for 20 ms, R2 pulses after a 100 ms wait. */
  const uint8_t program[] = {
    0x20,0,1, 0x21,4,0,20, 0x30,0,100, 0x21,1,0,30, 0xff
  };
  const uint32_t start[] = { 2000U, UINT32_MAX-19U, UINT32_MAX-99U };
  memcpy(image+IO_LOGIC_BODY_OFFSET,program,sizeof program);
  image_length = IO_LOGIC_BODY_OFFSET + sizeof program;
  for (unsigned i=0; i<sizeof start/sizeof *start; ++i) {
    uint32_t t=start[i];
    IO_LOGIC_ENGINE_Init();
    expect_output(0x11U, t);
    expect_output(0x11U, t+10U);
    expect_output(1U, t+20U);
    expect_output(1U, t+90U);
    expect_output(3U, t+100U);
    assert(IO_LOGIC_ENGINE_GetRunState()==IO_LOGIC_RUN_STATE_ENDED);
    expect_output(3U, t+120U);
    expect_output(1U, t+130U);
    expect_output(1U, t+250U);
  }
  /* A SET on the same channel cancels its pending pulse. */
  const uint8_t override[] = {0x21,5,0,10, 0x20,5,1, 0x21,0,0,0, 0xff};
  memcpy(image+IO_LOGIC_BODY_OFFSET,override,sizeof override);
  image_length = IO_LOGIC_BODY_OFFSET + sizeof override;
  IO_LOGIC_ENGINE_Init();
  expect_output(0x20U,0U);
  expect_output(0x20U,10U);
}

int main(void)
{
  test_pulse_timing();
  memset(&analog, 0, sizeof(analog));
  memset(sensors, 0, sizeof(sensors));
  analog.seq = 1U;
  analog.timestamp_ms = 1000U;
  analog.ad7606_ready = 1;
  analog.last_read_ok = 1;
  analog.mv[0] = -1500; /* RF1 -> logical AI3 */
  current_ok = 1U;
  sensors[0].seq = 1U;
  sensors[0].timestamp_ms = 1000U;
  sensors[0].configured = 1U;
  sensors[0].enabled = 1U;
  sensors[0].last_ok = 1U;
  sensors[0].quantity = 2U;
  sensors[0].interval_ms = 500U;
  sensors[0].values[1] = 700U;

  build_test(0x1AU, 2U, 0U, 3U, (uint16_t)(int16_t)-1000, 0U);
  expect_output(1U, 1000U);
  build_test(0x1AU, 2U, 0U, 2U, (uint16_t)(int16_t)-1000, 0U);
  expect_output(0U, 1000U);
  build_test(0x1BU, 0U, 0U, 0U, 12000U, 0U);
  expect_output(1U, 1000U);
  build_test(0x1DU, 0U, 1U, 2U, 500U, 0U);
  expect_output(1U, 1000U);
  build_test(0x1DU, 0U, 2U, 1U, 500U, 0U);
  expect_output(0U, 1000U); /* Unconfigured offset must not compare as zero. */

  build_test(0x19U, 2U, 0U, 0U, 0U, 0U);
  expect_output(1U, 1600U);
  build_test(0x1AU, 2U, 0U, 1U, 0U, 0U);
  expect_output(0U, 1600U); /* Stale value never satisfies != either. */
  build_test(0x1CU, 0U, 0U, 0U, 0U, 0U);
  expect_output(1U, 3000U);
  build_test(0x1DU, 0U, 1U, 1U, 0U, 0U);
  expect_output(0U, 3000U);

  analog.timestamp_ms = 1000U;
  analog.last_read_ok = 0;
  build_test(0x1BU, 0U, 0U, 2U, 1U, 0U);
  expect_output(1U, 1000U); /* ADC3 still works when AD7606 is absent. */
  build_test(0x19U, 6U, 0U, 0U, 0U, 1U);
  expect_output(0U, 1000U);
  current_ok = 0U;
  build_test(0x1BU, 0U, 0U, 2U, 1U, 0U);
  expect_output(0U, 1000U);
  sensors[0].last_ok = 0U;
  build_test(0x1DU, 0U, 1U, 2U, 1U, 0U);
  expect_output(0U, 1000U);

  memset(image, 0, sizeof(image));
  image[9] = 1U;
  uint8_t *body = image + IO_LOGIC_BODY_OFFSET;
  const uint8_t current_program[] = {0x25U, 0x0FU, 0xA0U, 0x4EU, 0x20U, 0x0FU, 0xA0U, 0xFFU};
  memcpy(body, current_program, sizeof(current_program));
  image_length = IO_LOGIC_BODY_OFFSET + sizeof(current_program);
  IO_LOGIC_ENGINE_Init();
  IO_LOGIC_ENGINE_Step(0U, 1000U);
  assert(current_breath_lo == 4000U && current_breath_hi == 20000U);
  assert(current_breath_period == 4000U);

  const uint8_t delayed_breath[] = {0x25U, 0x0FU, 0xA0U, 0x4EU, 0x20U,
                                    0x0FU, 0xA0U, 0x30U, 0x01U, 0xF4U, 0xFFU};
  memset(image, 0, sizeof(image));
  image[9] = 1U;
  memcpy(image + IO_LOGIC_BODY_OFFSET, delayed_breath, sizeof(delayed_breath));
  image_length = IO_LOGIC_BODY_OFFSET + sizeof(delayed_breath);
  IO_LOGIC_ENGINE_Init();
  analog_process_count = 0U;
  IO_LOGIC_ENGINE_Step(0U, 2000U);
  assert(analog_process_count == 1U);
  IO_LOGIC_ENGINE_Step(0U, 2010U);
  assert(analog_process_count == 2U);

  const uint8_t voltage_program[] = {0x24U, 0x00U, 0x00U, 0x27U, 0x10U,
                                     0x17U, 0x70U, 0x30U, 0x01U, 0xF4U, 0xFFU};
  memset(image, 0, sizeof(image));
  image[9] = 1U;
  memcpy(image + IO_LOGIC_BODY_OFFSET, voltage_program, sizeof(voltage_program));
  image_length = IO_LOGIC_BODY_OFFSET + sizeof(voltage_program);
  IO_LOGIC_ENGINE_Init();
  IO_LOGIC_ENGINE_Step(0U, 3000U);
  assert(IO_LOGIC_ENGINE_GetAoVoltageMv() == 0U);
  IO_LOGIC_ENGINE_Step(0U, 3010U);
  assert(IO_LOGIC_ENGINE_GetAoVoltageMv() == 0U);
  assert(IO_LOGIC_ENGINE_GetStatusFlags() & IO_LOGIC_STATUS_UNSUPPORTED_OUTPUT);

  const uint8_t outputs[] = {0x20U, 0U, 1U, 0x20U, 1U, 1U,
                             0x20U, 2U, 1U, 0x20U, 3U, 1U,
                             0x20U, 4U, 1U, 0x20U, 5U, 1U,
                             0x20U, 6U, 1U, 0x20U, 7U, 1U, 0xFFU};
  memcpy(image + IO_LOGIC_BODY_OFFSET, outputs, sizeof(outputs));
  image_length = IO_LOGIC_BODY_OFFSET + sizeof(outputs);
  IO_LOGIC_ENGINE_Init();
  expect_output(0x33U, 4000U);
  motion_off = 0U;
  IO_LOGIC_ENGINE_Stop();
  assert(motion_off == 1U);
  assert(IO_LOGIC_ENGINE_GetOutputMask() == 0U);
  expect_output(0x33U, 4010U); /* Same image, new start. */
  assert(IO_LOGIC_ENGINE_GetStatusFlags() & IO_LOGIC_STATUS_UNSUPPORTED_OUTPUT);

  /* A malformed replacement program cannot leave motion enabled. */
  image[9]++;
  image[IO_LOGIC_BODY_OFFSET] = 0xFE;
  motion_off = 0;
  IO_LOGIC_ENGINE_Step(0U, 4020U);
  assert(IO_LOGIC_ENGINE_GetStatusFlags() & IO_LOGIC_STATUS_VM_FAULT);
  assert(motion_off == 2U);

  /* Entering a new mode stops all channels even on a valid program. */
  const uint8_t mode_change[] = {0x31U, 3U, 0xFFU};
  image[9]++;
  memcpy(image+IO_LOGIC_BODY_OFFSET,mode_change,sizeof(mode_change));
  image_length = IO_LOGIC_BODY_OFFSET + sizeof(mode_change);
  motion_off = 0U;
  IO_LOGIC_ENGINE_Step(0U, 4030U);
  assert(IO_LOGIC_ENGINE_GetCurrentMode() == 3U && motion_off == 2U);
  running = 0U;
  IO_LOGIC_ENGINE_Step(0U, 4040U);
  assert(motion_off == 3U);
  IO_LOGIC_ENGINE_Step(0U, 4050U);
  assert(motion_off == 3U);
  IO_LOGIC_ENGINE_Stop();
  assert(motion_off == 4U);
  puts("IO logic input runtime tests passed");
  return 0;
}

const uint8_t *IO_CONFIG_GetActiveImage(uint32_t *length)
{
  *length = image_length;
  return image;
}
uint8_t IO_CONFIG_IsRunning(void) { return running; }
void DataHub_GetAd7606(DataHubAd7606Data *value) { *value = analog; }
void DataHub_GetRs485Sensor(uint8_t index, DataHubRs485SensorData *value)
{
  *value = sensors[index];
}
uint32_t DIGITAL_IO_SERVICE_GetFrequencyHz(uint8_t channel) { (void)channel; return 0U; }
uint32_t DIGITAL_IO_SERVICE_GetLastPulseAgeMs(uint8_t channel, uint32_t now_ms)
{ (void)channel; (void)now_ms; return 0U; }
uint8_t DIGITAL_IO_SERVICE_GetExternalMode(void) { return 0U; }
uint8_t MODBUS_MASTER_GetActiveCount(void) { return 1U; }
void DIGITAL_IO_SERVICE_AllOutputsOff(void) { output_mask = 0U; }
void DIGITAL_IO_SERVICE_SetOutputMask(uint16_t mask) { output_mask = mask; }
void BSP_ANALOG_OUTPUT_Init(void) {}
void BSP_ANALOG_OUTPUT_AllOff(void) { voltage_breath_active = 0U; voltage_output_mv = 0U; }
void BSP_ANALOG_OUTPUT_SetVoltageMv(uint16_t value) { voltage_breath_active = 0U; voltage_output_mv = value; }
void BSP_ANALOG_OUTPUT_SetCurrentUa(uint16_t value) { (void)value; }
void BSP_ANALOG_OUTPUT_StartVoltageBreath(uint16_t lo, uint16_t hi, uint16_t period, uint32_t now)
{ voltage_output_mv = lo; voltage_breath_start_ms = now; voltage_breath_active = 1U;
  (void)hi; (void)period; }
void BSP_ANALOG_OUTPUT_StartCurrentBreath(uint16_t lo, uint16_t hi, uint16_t period, uint32_t now)
{ current_breath_lo = lo; current_breath_hi = hi; current_breath_period = period; (void)now; }
uint16_t BSP_ANALOG_OUTPUT_GetCurrentUa(void) { return current_breath_lo; }
uint16_t BSP_ANALOG_OUTPUT_GetVoltageMv(void) { return voltage_output_mv; }
void BSP_ANALOG_OUTPUT_Process(uint32_t now)
{ analog_process_count++; if (voltage_breath_active) voltage_output_mv = (uint16_t)(now - voltage_breath_start_ms); }
