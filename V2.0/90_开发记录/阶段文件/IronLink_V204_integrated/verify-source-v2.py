from pathlib import Path
from hashlib import sha256
root=Path(__file__).resolve().parents[3] / "01_主控固件" / "IronLink-DAQ-code_V2"
changed={}
def edit(f,*edits):
 p=root/f
 b=changed.get(f,p.read_bytes())
 crlf=b.count(b'\r\n') > b.count(b'\n')/2
 text=b.decode("utf-8").replace('\r\n','\n')
 for e in edits:
  a,r=e[:2]
  count=1 if len(e)==2 else e[2]
  assert text.count(a)==count,(f,a,text.count(a))
  text=text.replace(a,r)
 changed[f]=(text.replace('\n','\r\n') if crlf else text).encode("utf-8")

edit('tests/host/run_v2.py',
 ("'register_map_stubs', 'Services/Src/modbus_register_map.c'","'register_map_stubs', 'Services/Src/modbus_register_map.c '\n                                   'Services/Src/modbus_rtu.c Services/Src/modbus_tcp.c'"),
 ("            print('PASS', name, flush=True)", """            print('PASS', name, flush=True)
        # Include the real socket-driver fixture in the standard V2 suite.
        exe = Path(tmp) / 'w5500.exe'
        subprocess.run([os.environ.get('CC', 'gcc'), '-std=c11', '-Wall', '-Wextra',
                        '-Itests/w5500', '-IBSP/Inc', 'tests/w5500/test_socket.c',
                        'BSP/Src/bsp_w5500.c', '-o', str(exe.relative_to(ROOT))],
                       cwd=ROOT, check=True, timeout=90)
        subprocess.run([str(exe)], cwd=ROOT, check=True, timeout=20)
        print('PASS w5500', flush=True)"""))
edit('tests/host/test_modbus_register_map_rs485.c',
 ('#include "cellular.h"', '''#include "board_v2.h"
#include "modbus_tcp.h"
#include "io_logic_protocol.h"
#include "wifi_frame.h"

uint16_t IO_LOGIC_PROTOCOL_Handle(uint8_t address, const uint8_t *p, uint16_t n,
                                  uint8_t *response, uint16_t capacity)
{
  (void)address; (void)p; (void)n; (void)response; (void)capacity;
  assert(0); /* No logic download during a read-only poll. */
  return 0;
}

uint16_t BSP_MOTION_GetServoUs(uint8_t channel) { return 1300U + channel; }
int16_t BSP_MOTION_GetMotorPermille(uint8_t channel) { return channel == 1U ? -250 : 600; }
#if BOARD_V2_ENABLE_CELLULAR
#include "cellular.h"'''),
 ('int BSP_MOTION_IsReady(void)', '#endif\nint BSP_MOTION_IsReady(void)'),
 ('  expect_read(0x0290U, 0x4C01U);\n  expect_read(0x029FU, 99U);','''#if BOARD_V2_ENABLE_CELLULAR
  expect_read(0x0290U, 0x4C01U);
  expect_read(0x029FU, 99U);
#else
  for (unsigned a = 0x0290U; a <= 0x029FU; ++a)
    assert(!MODBUS_REGISTER_ReadHolding(a, &value));
#endif'''),
 ('int main(void)\n{','''static void test_integrated_read(void)
{
  uint8_t req[] = {0x12,0x34,0,0,0,6,1,3,0,0,0,32};
  uint8_t res[MODBUS_TCP_MAX_ADU_SIZE];
  assert(il_read(req, sizeof req));
  assert(MODBUS_TCP_HandleAdu(req,sizeof req,res,sizeof res) == 73U);
  assert(il_get16(res)==0x1234 && il_get16(res+4)==67 && res[7]==3 && res[8]==64);
  for (unsigned i=0; i<4; ++i)
    assert(il_get16(res+9+2*(12+i))==1301U+i);
  assert(il_get16(res+9+2*28)==(uint16_t)-250 && il_get16(res+9+2*29)==600);
  assert(il_get16(res+9+2*30)==0x0200U && il_get16(res+9+2*31)==BOARD_FW_PATCH);
  req[7]=6;
  for (unsigned i=0; i<32; ++i) {
    if (i==5) continue;
    req[9]=(uint8_t)i;
    assert(!il_control(req, sizeof req));
    assert(MODBUS_TCP_HandleAdu(req,sizeof req,res,sizeof res)==9U);
    assert(res[7]==0x86 && res[8]==2);
  }
#if !BOARD_V2_ENABLE_CELLULAR
  req[7]=3; req[8]=2; req[9]=0x90; req[11]=16;
  assert(MODBUS_TCP_HandleAdu(req,sizeof req,res,sizeof res)==9U);
  assert(res[7]==0x83 && res[8]==2);
  req[7]=0x43;
  assert(MODBUS_TCP_HandleAdu(req,sizeof req,res,sizeof res)==9U);
  assert(res[7]==0xc3 && res[8]==1);
#endif
}

int main(void)
{
  test_integrated_read();'''))
edit("tests/host/test_v2_bsp.c",
 ("  fail_timer = 0;", """  assert(BSP_MOTION_GetMotorPermille(1)==0 && BSP_MOTION_GetServoUs(4)==0);
  fail_timer = 0;"""),
 ("  BSP_MOTION_AllOff();", """  assert(BSP_MOTION_GetMotorPermille(1)==-250 && BSP_MOTION_GetMotorPermille(2)==1000);
  assert(BSP_MOTION_GetMotorPermille(0)==0 && BSP_MOTION_GetMotorPermille(3)==0);
  assert(!BSP_MOTION_SetServo(1, 20000));
  for (int j=1; j<=4; ++j) assert(BSP_MOTION_GetServoUs(j)==1300+j);
  assert(BSP_MOTION_GetServoUs(0)==0 && BSP_MOTION_GetServoUs(5)==0);
  assert(BSP_MOTION_SetServo(2,0) && BSP_MOTION_GetServoUs(2)==0);
  BSP_MOTION_AllOff();"""))
edit("tests/host/test_io_logic_inputs.c",
 ('#include "bsp_current_input.h"','#include "bsp_current_input.h"\n#include "bsp_motion.h"\nstatic unsigned motion_off;\nvoid BSP_MOTION_AllOff(void) { ++motion_off; }'),
 ('  IO_LOGIC_ENGINE_Stop();\n  assert(IO_LOGIC_ENGINE_GetOutputMask() == 0U);','''  motion_off = 0U;
  IO_LOGIC_ENGINE_Stop();
  assert(motion_off == 1U);
  assert(IO_LOGIC_ENGINE_GetOutputMask() == 0U);'''),
 ('  puts("IO logic input runtime tests passed");','''  /* A malformed replacement program cannot leave motion enabled. */
  image[9]++;
  image[IO_LOGIC_BODY_OFFSET] = 0xFE;
  motion_off = 0;
  IO_LOGIC_ENGINE_Step(0U, 4020U);
  assert(IO_LOGIC_ENGINE_GetStatusFlags() & IO_LOGIC_STATUS_VM_FAULT);
  assert(motion_off >= 2U);
  puts("IO logic input runtime tests passed");'''))


edit('tests/host/test_io_logic_inputs.c',
 ('static unsigned motion_off;', 'static unsigned motion_off;\nstatic uint8_t running = 1U;'),
 ('uint8_t IO_CONFIG_IsRunning(void) { return 1U; }','uint8_t IO_CONFIG_IsRunning(void) { return running; }'),
 ('  assert(motion_off >= 2U);','''  assert(motion_off == 2U);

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
  assert(motion_off == 4U);'''))


edit('BSP/Inc/board_v2.h',
 ('/* Public wire format.', '''/* A single build switch keeps the modem, its settings and UART4 dormant. */
#ifndef BOARD_V2_ENABLE_CELLULAR
#define BOARD_V2_ENABLE_CELLULAR 0U
#endif

#define BOARD_FW_MAJOR 2
#define BOARD_FW_MINOR 0
#define BOARD_FW_PATCH 4
#define BOARD_FW_STRING_INNER(x) #x
#define BOARD_FW_STRING(x) BOARD_FW_STRING_INNER(x)
#define BOARD_FW_VERSION "V" BOARD_FW_STRING(BOARD_FW_MAJOR) "." \\
                         BOARD_FW_STRING(BOARD_FW_MINOR) "." BOARD_FW_STRING(BOARD_FW_PATCH)

/* Public wire format.'''))
edit("Core/Inc/main.h",('#include "board_pins.h"','#include "board_pins.h"\n#include "board_v2.h"'),
 ('#define APP_FIRMWARE_VERSION   "V2.0.3"','#define APP_FIRMWARE_VERSION   BOARD_FW_VERSION'))
edit('Core/Src/main.c',
 ('before waiting for the external crystal.', 'before configuring the system clock.'),
 ('  MX_UART4_Init();', '#if BOARD_V2_ENABLE_CELLULAR\n  MX_UART4_Init();\n#endif'))
edit('Application/Src/ALL_Task.c',
 ('#include "cellular.h"', '#if BOARD_V2_ENABLE_CELLULAR\n#include "cellular.h"\n#endif'),
 ('#define APP_TASK_CELL_STACK_DEPTH          1536U\n#define APP_TASK_CELL_PRIORITY             1U','''#if BOARD_V2_ENABLE_CELLULAR
#define APP_TASK_CELL_STACK_DEPTH          1536U
#define APP_TASK_CELL_PRIORITY             1U
#else
#define APP_TASK_CELL_STACK_DEPTH          0U
#endif'''),
 ('updates the eight outputs.', 'updates the V2 outputs.'),
 ('extends the X1/X2 hardware counters, debounces X3-X5,','samples X1/X2 EXTI counters, debounces X3-X6,'),
 ('Period: 1 ms. Priority 3 guarantees bounded service of 16-bit counters;\n   * pulse edges themselves are counted in hardware and do not depend on it.', 'Period: 1 ms. Edges are counted in the EXTI handlers.'),
 ('  Cell_Init();', '#if BOARD_V2_ENABLE_CELLULAR\n  Cell_Init();'),
 ('  return pdPASS;', '#endif\n  return pdPASS;'))
edit('Application/Src/Task_cell.c',('#include "cell_store.h"','#if BOARD_V2_ENABLE_CELLULAR\n#include "cell_store.h"'),
 ('  for (;;) Cell_Step();\n}', '  for (;;) Cell_Step();\n}\n#endif'))
edit('Application/Src/Task_eth.c',
 ('#include "cellular.h"', '#if BOARD_V2_ENABLE_CELLULAR\n#include "cellular.h"\n#endif'),
 ('  if (request[7] == 0x43U && !g_network_reset_pending)\n    return Cell_HandleSettings(request, length, reply);','''#if BOARD_V2_ENABLE_CELLULAR
  if (request[7] == 0x43U && !g_network_reset_pending)
    return Cell_HandleSettings(request, length, reply);
#endif'''))
edit('Services/Src/modbus_register_map.c',
 ('#include "cellular.h"', '#include "board_v2.h"\n#if BOARD_V2_ENABLE_CELLULAR\n#include "cellular.h"\n#endif'),
 ('  if (address >= 0x0290U && address <= 0x029FU) return Cell_Read(address,value);','''#if BOARD_V2_ENABLE_CELLULAR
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
  }'''),
 ('    case 0x0007U: *value = BOARD_V2_ID; return 1;', '''    case 0x0007U: *value = BOARD_V2_ID; return 1;
    case 0x001EU: *value = (BOARD_FW_MAJOR << 8) | BOARD_FW_MINOR; return 1;
    case 0x001FU: *value = BOARD_FW_PATCH; return 1;'''))


edit('BSP/Inc/bsp_motion.h',
 ('/* U64/U23','''/* Timer command readback only. Inactive, invalid or uninitialized = 0. */
uint16_t BSP_MOTION_GetServoUs(uint8_t servo);
int16_t BSP_MOTION_GetMotorPermille(uint8_t motor);
/* U64/U23'''))
edit('BSP/Src/bsp_motion.c',
 ('  ready = 1U;\n  return 1;', '''  ready = 1U;
  /* Align the three servo counters after serial HAL channel setup.
   * No test pulse is generated when the alternate functions are attached. */
  BSP_MOTION_AllOff();
  return 1;'''),
 ('  if (!ready) return;\n  TIM3->CCR1', '''  uint32_t saved;
  if (!ready) return;
  saved = __get_PRIMASK();
  __disable_irq();
  TIM3->CCR1'''),
 ('  TIM3->EGR = TIM5->EGR = TIM13->EGR = TIM14->EGR = TIM_EGR_UG;', '''  /* Latch zero now, including on stopped/aborted control programs. */
  TIM3->EGR = TIM_EGR_UG;
  TIM14->EGR = TIM_EGR_UG;
  TIM13->EGR = TIM_EGR_UG;
  TIM5->EGR = TIM_EGR_UG;
  __set_PRIMASK(saved);'''),
 ('uint8_t BSP_MOTION_ReadAB(void)', '''uint16_t BSP_MOTION_GetServoUs(uint8_t servo)
{
  if (!ready) return 0U;
  switch (servo)
  {
    case 1U: return (uint16_t)TIM14->CCR1;
    case 2U: return (uint16_t)TIM13->CCR1;
    case 3U: return (uint16_t)TIM5->CCR1;
    case 4U: return (uint16_t)TIM5->CCR2;
    default: return 0U;
  }
}

int16_t BSP_MOTION_GetMotorPermille(uint8_t motor)
{
  uint32_t saved;
  int32_t value;
  if (!ready || motor < 1U || motor > 2U) return 0;
  saved = __get_PRIMASK();
  __disable_irq();
  if (motor == 1U) value = (int32_t)TIM3->CCR1 - (int32_t)TIM3->CCR2;
  else             value = (int32_t)TIM3->CCR3 - (int32_t)TIM3->CCR4;
  __set_PRIMASK(saved);
  return (int16_t)value;
}

uint8_t BSP_MOTION_ReadAB(void)'''))
edit("Services/Src/io_logic_engine.c",
 ('#include "bsp_analog_output.h"','#include "bsp_analog_output.h"\n#include "bsp_motion.h"'),
 ('    DIGITAL_IO_SERVICE_AllOutputsOff();\n    BSP_ANALOG_OUTPUT_AllOff();','    io_logic_all_off();'),
 ('  DIGITAL_IO_SERVICE_AllOutputsOff();\n  BSP_ANALOG_OUTPUT_AllOff();','  io_logic_all_off();',3),
 ('  BSP_ANALOG_OUTPUT_AllOff();\n  DIGITAL_IO_SERVICE_AllOutputsOff();','  io_logic_all_off();'),
 ('/* 虚拟机故障：安全停止并关闭全部输出（数字+模拟），状态标志位留存供诊断。 */','''static void io_logic_all_off(void)
{
  BSP_MOTION_AllOff();
  DIGITAL_IO_SERVICE_AllOutputsOff();
  BSP_ANALOG_OUTPUT_AllOff();
}

/* Stop all V2 outputs and retain the VM fault for diagnostics. */'''),
 ('/* 模式切换：规格要求先关闭全部输出（数字+模拟），再启动目标模式。 */','/* Close all outputs before entering the next mode. */'),
 ('    IO_LOGIC_ENGINE_Stop();','''    /* An explicit STOP always shuts down every output. An idle VM must
     * not reset the PWM timebases every 10 ms for a local motion owner. */
    if (!restart_on_start) IO_LOGIC_ENGINE_Stop();'''))


edit("Docs/board_pin_map.md",
 ('V2.0.3','V2.0.4',2),
 ('UART4 TX / RX，默认 115200 8N1。PC12 经 Q14 接 PWRKEY，先探测再按需开机','当前构建禁用 UART4 和 4G 任务，PC12 保持低电平，Q14 释放 PWRKEY'),
 ('| 0x0010～0x0011 |', '| 0x000C～0x000F | 舵机 1～4 的 PWM 设定脉宽，单位 µs。0 表示停波 |\n| 0x0010～0x0011 |'),
 ('| 0x0079 |','| 0x001C～0x001D | 电机 1、2 的有符号千分比设定值，按 int16 解读，范围 −1000～1000 |\n| 0x001E～0x001F | 固件版本。第一字的高、低字节分别为主、次版本，第二字为修订号。V2.0.4 读回 0x0200、0x0004 |\n| 0x0079 |'),
 ('## 开发接口与限制','''以太网和 WiFi 均可使用 FC03，从 0x0000 连续读取 32 个寄存器。请求示例为 `00 01 00 00 00 06 01 03 00 00 00 20`。各项由不同任务刷新，请求返回的是各项最近的值。PWM 读数来自定时器比较寄存器，不能代替实测位置、转速或针座电压。0x000B 的 bit8 为 0 时，运动输出不可用。

RS485 活动表由 0x0280 返回条目数，从 0x0500 开始每项 6 个寄存器。0x0285 为 0x52A1 表示掉电保存有效，0x52A0 表示空，0x52A2 表示存储异常。再次上电可直接读回，避免为核对配置执行写入。

## 开发接口与限制'''),
 ('当前未向上位机开放运动控制指令。','联合控制显式停止、清空、故障、切换模式和加载新程序时会关闭 PWM。上位机可读设定值，远程命令字仍由用户程序处理。全占空比呼吸只保留在独立空载测试工程中。'),
 ('4G 已加入自动注册、状态读取、TCP 与 MQTT，服务器地址留空。见 [4G 调试说明](4G.md)。ESP32-C3 只完成串口及引脚适配。','默认 `BSP/Inc/board_v2.h` 中 `BOARD_V2_ENABLE_CELLULAR=0`。4G 源码和保存区保留。读 0x0290～0x029F 返回非法地址，功能码 0x43 返回非法功能。若 PWRKEY 外接了下拉电阻，模块仍可能自行开机。ESP32-C3 经 USART3 转发 Modbus 请求，见 [WiFi 联调](../WIFI联调.md)。'))
edit("PROJECT_STATUS.md",
 ('# DAQ Card 正式工程说明与进度', '''# IronLink-DAQ V2.0.4 整合版

在当前目录用 Keil 打开 `MDK-ARM/F430VI.uvprojx`，选择 F430VI 目标。固件输出在 `MDK-ARM/F430VI/F430VI.hex`。实际 MCU 为 STM32H743VIT6。引脚、寄存器及验收步骤见 [V2 板卡说明](Docs/board_pin_map.md)。

- 内部 HSI 配合 PLL 运行，PC13 指示 W5500 SPI 检查结果。快闪不代表网线已经连接。
- W5500 和 ESP32-C3 共用 Modbus 处理流程。保留 RS485 多设备采集与双槽存储、网络配置恢复及 IOCF 联合控制。
- ADC3 采集两路电流，AD7606 采集四路 RF 电压。八路数字输入，两路继电器，两路晶体管，PA4 电流输出。保留两路电机及四路舵机本机接口，上电停波。
- 4G 功能默认关闭，独立测试工程保持独立。固件下载只擦除应用所需扇区。Bank 2 用于参数和程序，禁止整片擦除以保留配置。
- 复用旧板时请先断开执行器，确认掉电保存的 IOCF 程序及输出极性后再接入负载。使用 FC03 从地址 0 连读 32 个字，最后两个字应为 0x0200 和 0x0004。

---

# 历史版本说明（V1，目录和引脚仅供追溯）'''))


for cell in ['cellular','cell_wire','cell_settings','cell_payload']:
 f='Services/Src/'+cell+'.c'
 src=(root/f).read_text(encoding='utf8')
 head,body=src.split('\n',1)
 edit(f,(src,head+'\n#include "board_v2.h"\n#if BOARD_V2_ENABLE_CELLULAR\n'+body.rstrip()+'\n#endif\n'))
edit('tests/host/run_v2.py',("            command += ['-I' + path for path in includes]", """            if name == 'cellular':
                # Exercise the optional code separately from the default image.
                command.append('-DBOARD_V2_ENABLE_CELLULAR=1')
            command += ['-I' + path for path in includes]"""))

for f,b in changed.items():
 assert b==Path(f).read_bytes(),f
 print(f,sha256((root/f).read_bytes()).hexdigest(),sha256(b).hexdigest())
