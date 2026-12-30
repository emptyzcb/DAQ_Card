#include "sys.h"

/**
 * @brief 数字 IO 采集任务：10ms 扫描，50ms 周期发布 DataHub 快照。
 */
void Task_digital_io(void *arg)
{
  uint32_t last_publish_tick;

  (void)arg;

  DIGITAL_IO_SERVICE_Init();
  DIGITAL_IO_SERVICE_AllOutputsOff();

  last_publish_tick = HAL_GetTick();

  for (;;)
  {
    DIGITAL_IO_SERVICE_ReadInputs();

    if ((HAL_GetTick() - last_publish_tick) >= 50U)
    {
      DIGITAL_IO_SERVICE_Snapshot snapshot;
      DataHubDigitalIoData hub;

      DIGITAL_IO_SERVICE_GetSnapshot(&snapshot);
      memset(&hub, 0, sizeof(hub));
      hub.seq = snapshot.seq;
      hub.timestamp_ms = snapshot.timestamp_ms;
      hub.input_mask = snapshot.input_mask;
      hub.raw_input_mask = snapshot.raw_input_mask;
      hub.output_mask = snapshot.output_mask;
      hub.di78_stable = snapshot.di78_stable;
      hub.pulse_count[0] = snapshot.pulse_count[0];
      hub.pulse_count[1] = snapshot.pulse_count[1];
      hub.pulse_frequency_hz[0] = snapshot.pulse_frequency_hz[0];
      hub.pulse_frequency_hz[1] = snapshot.pulse_frequency_hz[1];
      hub.last_pulse_age_ms[0] = snapshot.last_pulse_age_ms[0];
      hub.last_pulse_age_ms[1] = snapshot.last_pulse_age_ms[1];
      hub.ext_mode = snapshot.ext_mode;
      hub.current_mode = IO_LOGIC_ENGINE_GetCurrentMode();
      hub.run_state = IO_LOGIC_ENGINE_GetRunState();
      hub.status_flags = snapshot.status_flags;
      DataHub_PublishDigitalIo(&hub);

      last_publish_tick = HAL_GetTick();
    }

    vTaskDelay(pdMS_TO_TICKS(10U));
  }
}
