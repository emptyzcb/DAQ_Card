#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "datahub.h"


static int expect_true(int condition, const char *message)
{
  if (!condition)
  {
    fprintf(stderr, "FAIL: %s\n", message);
    return 0;
  }
  return 1;
}

int main(void)
{
  DataHubRs485SensorData published;
  DataHubRs485SensorData snapshot;

  memset(&published, 0, sizeof(published));
  published.configured = 1U;
  published.enabled = 1U;
  published.slave_addr = 7U;
  published.function = 0x04U;
  published.quantity = 2U;
  published.values[0] = 0x1234U;
  published.values[1] = 0x5678U;

  DataHub_Init();
  DataHub_PublishRs485Sensor(3U, &published);
  DataHub_GetRs485Sensor(3U, &snapshot);
  if (!expect_true(snapshot.seq == 1U, "first RS485 publication must set sequence 1")) return 1;
  if (!expect_true(snapshot.slave_addr == 7U && snapshot.values[1] == 0x5678U,
                   "RS485 snapshot contents mismatch")) return 1;

  published.values[1] = 0x9ABCU;
  DataHub_PublishRs485Sensor(3U, &published);
  DataHub_GetRs485Sensor(3U, &snapshot);
  if (!expect_true(snapshot.seq == 2U && snapshot.values[1] == 0x9ABCU,
                   "RS485 sequence must increase while replacing the whole snapshot")) return 1;

  if (DataHub_GetRs485OnlineMask()) return 1;
  published.last_ok = 1U;
  DataHub_PublishRs485Sensor(3U, &published);
  DataHub_PublishRs485Sensor(15U, &published);
  DataHub_PublishRs485Sensor(16U, &published);
  published.configured = 0U;
  DataHub_PublishRs485Sensor(0U, &published);
  if (DataHub_GetRs485OnlineMask() != 0x8008U) return 1;
  DataHub_ClearRs485Sensors();
  if (DataHub_GetRs485OnlineMask()) return 1;
  DataHub_GetRs485Sensor(3U, &snapshot);
  if (!expect_true(snapshot.configured == 0U && snapshot.seq == 0U,
                   "clearing RS485 snapshots must remove stale configuration")) return 1;

  memset(&snapshot, 0xA5, sizeof(snapshot));
  DataHub_GetRs485Sensor(DATAHUB_RS485_MAX_ITEMS, &snapshot);
  if (!expect_true(snapshot.configured == 0U && snapshot.seq == 0U,
                   "out-of-range RS485 reads must return a zero snapshot")) return 1;

  puts("PASS: DataHub RS485 snapshot tests");
  return 0;
}
