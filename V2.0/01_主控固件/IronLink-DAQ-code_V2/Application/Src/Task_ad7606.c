#include "sys.h"
#include "bsp_current_input.h"

void AppTask_Ad7606(void *argument)
{
  (void)argument;
  BSP_CURRENT_INPUT_Process();
  AD7606_SERVICE_Init();

  for (;;)
  {
    BSP_CURRENT_INPUT_Process();
    AD7606_SERVICE_Process();
    vTaskDelay(pdMS_TO_TICKS(1U));
  }
}
