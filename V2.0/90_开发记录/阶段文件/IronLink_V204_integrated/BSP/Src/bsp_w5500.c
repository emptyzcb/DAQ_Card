/**
 * @file    bsp_w5500.c
 * @brief   W5500 以太网控制器板级驱动（寄存器级 + Socket 级，测试工程）
 *
 * 本模块自管理 SPI4 外设时钟与引脚配置，不修改 CubeMX 生成文件
 * （spi.c / gpio.c），避免重生成工程时丢失配置。
 *
 * SPI4 时钟源选用 D2PCLK2（APB2 派生，不依赖 PLL2 是否使能）；
 * 引脚复用 AF5，CS 与 INT 使用 GPIOE 普通 IO。
 *
 * SPI 帧遵循 W5500 数据手册：3 字节地址（偏移 16 位 + 控制 8 位）
 * + N 字节数据。控制字节：bit7~3=BSB，bit2=RWB，bit1~0=OM。
 */

#include "bsp_w5500.h"

#include "main.h"
#include <string.h>

/* SPI4 句柄（W5500 专用，不与其他外设共享） */
static SPI_HandleTypeDef bsp_w5500_spi;
volatile W5500SocketDiag g_w5500_diag[8];
/* Only a completion check, never used to address the ring. UDP discovery
 * can be pending at the same time as a TCP reply. */
static uint16_t tx_end[8];

static uint8_t socket_fault(uint8_t sn, W5500Fault fault, uint16_t expected, uint16_t observed)
{
  volatile W5500SocketDiag *d = &g_w5500_diag[sn];
  d->last_tick = HAL_GetTick();
  d->last_fault = fault;
  d->expected = expected;
  d->observed = observed;
  ++d->failures;
  return 0U;
}

#define BSP_W5500_COMMAND_TIMEOUT_MS  100U
#define BSP_W5500_SEND_TIMEOUT_MS    3000U

/* ---------------- 私有函数 ---------------- */

/* 配置 SPI4 时钟（SPI45 组）与 PE11~PE15 引脚。 */
static uint8_t bsp_w5500_pin_clock_init(void)
{
  RCC_PeriphCLKInitTypeDef periph_clk = {0};
  GPIO_InitTypeDef gpio = {0};

  /* SPI4/SPI5 共用 SPI45 时钟组；本 HAL 库无 PLL 直选，用 APB2 派生最稳。 */
  periph_clk.PeriphClockSelection = RCC_PERIPHCLK_SPI45;
  periph_clk.Spi45ClockSelection = RCC_SPI45CLKSOURCE_D2PCLK2;
  if (HAL_RCCEx_PeriphCLKConfig(&periph_clk) != HAL_OK)
  {
    return 0U;
  }

  __HAL_RCC_SPI4_CLK_ENABLE();
  __HAL_RCC_GPIOE_CLK_ENABLE();

  /* PE12=SCK / PE13=MISO / PE14=MOSI：复用推挽，高速，AF5(SPI4)。 */
  gpio.Pin = BSP_W5500_SCK_PIN | BSP_W5500_MISO_PIN | BSP_W5500_MOSI_PIN;
  gpio.Mode = GPIO_MODE_AF_PP;
  gpio.Pull = GPIO_NOPULL;
  gpio.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
  gpio.Alternate = GPIO_AF5_SPI4;
  HAL_GPIO_Init(BSP_W5500_PORT, &gpio);

  /* PE11=CS：推挽输出，空闲高电平（低有效片选）。 */
  gpio.Pin = BSP_W5500_CS_PIN;
  gpio.Mode = GPIO_MODE_OUTPUT_PP;
  gpio.Pull = GPIO_NOPULL;
  gpio.Speed = GPIO_SPEED_FREQ_HIGH;
  HAL_GPIO_Init(BSP_W5500_PORT, &gpio);
  HAL_GPIO_WritePin(BSP_W5500_PORT, BSP_W5500_CS_PIN, GPIO_PIN_SET);

  /* PE15=INT：低有效开漏输出，输入端使用上拉，避免未驱动时误触发。 */
  gpio.Pin = BSP_W5500_INT_PIN;
  gpio.Mode = GPIO_MODE_INPUT;
  gpio.Pull = GPIO_PULLUP;
  HAL_GPIO_Init(BSP_W5500_PORT, &gpio);

  return 1U;
}

/* SPI4 外设参数：主机、全双工、8 位、SPI Mode 0、MSB 先行。 */
static uint8_t bsp_w5500_spi_config(void)
{
  bsp_w5500_spi.Instance = SPI4;
  bsp_w5500_spi.Init.Mode = SPI_MODE_MASTER;
  bsp_w5500_spi.Init.Direction = SPI_DIRECTION_2LINES;
  bsp_w5500_spi.Init.DataSize = SPI_DATASIZE_8BIT;
  bsp_w5500_spi.Init.CLKPolarity = SPI_POLARITY_LOW;
  bsp_w5500_spi.Init.CLKPhase = SPI_PHASE_1EDGE;
  bsp_w5500_spi.Init.NSS = SPI_NSS_SOFT;
  bsp_w5500_spi.Init.BaudRatePrescaler = SPI_BAUDRATEPRESCALER_64;
  bsp_w5500_spi.Init.FirstBit = SPI_FIRSTBIT_MSB;
  bsp_w5500_spi.Init.TIMode = SPI_TIMODE_DISABLE;
  bsp_w5500_spi.Init.CRCCalculation = SPI_CRCCALCULATION_DISABLE;
  bsp_w5500_spi.Init.CRCPolynomial = 0x0;
  bsp_w5500_spi.Init.NSSPMode = SPI_NSS_PULSE_ENABLE;
  bsp_w5500_spi.Init.NSSPolarity = SPI_NSS_POLARITY_LOW;
  bsp_w5500_spi.Init.FifoThreshold = SPI_FIFO_THRESHOLD_01DATA;
  bsp_w5500_spi.Init.TxCRCInitializationPattern = SPI_CRC_INITIALIZATION_ALL_ZERO_PATTERN;
  bsp_w5500_spi.Init.RxCRCInitializationPattern = SPI_CRC_INITIALIZATION_ALL_ZERO_PATTERN;
  bsp_w5500_spi.Init.MasterSSIdleness = SPI_MASTER_SS_IDLENESS_00CYCLE;
  bsp_w5500_spi.Init.MasterInterDataIdleness = SPI_MASTER_INTERDATA_IDLENESS_00CYCLE;
  bsp_w5500_spi.Init.MasterReceiverAutoSusp = SPI_MASTER_RX_AUTOSUSP_DISABLE;
  /* HAL disables SPI after each call. Keep SCK driven between buffer chunks. */
  bsp_w5500_spi.Init.MasterKeepIOState = SPI_MASTER_KEEP_IO_STATE_ENABLE;
  bsp_w5500_spi.Init.IOSwap = SPI_IO_SWAP_DISABLE;
  return (HAL_SPI_Init(&bsp_w5500_spi) == HAL_OK) ? 1U : 0U;
}

/*
 * 构造 24 位地址选择字：高 16 位为寄存器偏移（或 TX/RX 缓冲指针），
 * 低 8 位为控制字节（BSB<<3 | RWB<<2 | OM）。
 */
static uint32_t bsp_w5500_addrsel(uint16_t offset, uint8_t bsb, uint8_t rwb)
{
  return ((uint32_t)offset << 8U)
       | ((uint32_t)bsb << 3U)
       | ((uint32_t)rwb << BSP_W5500_RWB_SHIFT)
       | (uint32_t)BSP_W5500_OM_VDM;
}

/* Keep CS low for the whole VDM frame. The caller always deasserts CS,
 * including after a failed header so no orphan payload is clocked out. */
static uint8_t bsp_w5500_frame_start(uint32_t addrsel)
{
  uint8_t header[3] = {(uint8_t)(addrsel >> 16U), (uint8_t)(addrsel >> 8U), (uint8_t)addrsel};
  uint8_t rx[3];

  HAL_GPIO_WritePin(BSP_W5500_PORT, BSP_W5500_CS_PIN, GPIO_PIN_RESET);
  return HAL_SPI_TransmitReceive(&bsp_w5500_spi, header, rx, 3U, 100U) == HAL_OK;
}

/* 帧结束：拉高 CS。 */
static void bsp_w5500_frame_end(void)
{
  HAL_GPIO_WritePin(BSP_W5500_PORT, BSP_W5500_CS_PIN, GPIO_PIN_SET);
}

/* ---------------- 对外接口 ---------------- */

int BSP_W5500_SpiTransfer(const uint8_t *tx_data, uint8_t *rx_data, uint16_t length)
{
  static const uint8_t dummy_tx[16] =
  {
    0xFFU, 0xFFU, 0xFFU, 0xFFU, 0xFFU, 0xFFU, 0xFFU, 0xFFU,
    0xFFU, 0xFFU, 0xFFU, 0xFFU, 0xFFU, 0xFFU, 0xFFU, 0xFFU
  };
  uint8_t dummy_rx[16];
  uint16_t offset = 0U;

  if ((length == 0U) || (bsp_w5500_spi.Instance == 0))
  {
    return 0;
  }

  while (offset < length)
  {
    uint16_t remaining = (uint16_t)(length - offset);
    uint16_t chunk = remaining > 16U ? 16U : remaining;
    uint8_t *tx = (uint8_t *)((tx_data != 0) ? (tx_data + offset) : dummy_tx);
    uint8_t *rx = (rx_data != 0) ? (rx_data + offset) : dummy_rx;

    if (HAL_SPI_TransmitReceive(&bsp_w5500_spi, tx, rx, chunk, 100U) != HAL_OK)
    {
      return 0;
    }
    offset = (uint16_t)(offset + chunk);
  }

  return 1;
}

uint8_t BSP_W5500_RegRead(uint16_t offset)
{
  uint8_t rx = 0x00U;

  (void)BSP_W5500_RegReadChecked(offset, &rx);
  return rx;
}

uint8_t BSP_W5500_RegReadChecked(uint16_t offset, uint8_t *value)
{
  uint32_t addrsel;
  uint8_t header[3];
  uint8_t ignored[3];
  uint8_t dummy = 0xFFU;
  uint8_t rx;
  HAL_StatusTypeDef status;

  if (value == 0)
  {
    return 0U;
  }

  addrsel = bsp_w5500_addrsel(offset, BSP_W5500_BSB_COMMON, BSP_W5500_RWB_READ);
  header[0] = (uint8_t)(addrsel >> 16U);
  header[1] = (uint8_t)(addrsel >> 8U);
  header[2] = (uint8_t)addrsel;

  HAL_GPIO_WritePin(BSP_W5500_PORT, BSP_W5500_CS_PIN, GPIO_PIN_RESET);
  status = HAL_SPI_TransmitReceive(&bsp_w5500_spi, header, ignored, 3U, 100U);
  if (status == HAL_OK)
  {
    status = HAL_SPI_TransmitReceive(&bsp_w5500_spi, &dummy, &rx, 1U, 100U);
  }
  bsp_w5500_frame_end();
  if (status != HAL_OK)
  {
    return 0U;
  }

  *value = rx;
  return 1U;
}

void BSP_W5500_RegWrite(uint16_t offset, uint8_t value)
{
  uint8_t frame[4];
  uint8_t rx[4];

  /* 帧：地址 2 字节 + 控制字节 + 数据 1 字节，一次全双工交换完成写入 */
  frame[0] = (uint8_t)(offset >> 8U);
  frame[1] = (uint8_t)(offset & 0xFFU);
  frame[2] = (uint8_t)(((uint32_t)BSP_W5500_BSB_COMMON << 3U)
                     | ((uint32_t)BSP_W5500_RWB_WRITE << BSP_W5500_RWB_SHIFT)
                     | (uint32_t)BSP_W5500_OM_VDM);
  frame[3] = value;

  HAL_GPIO_WritePin(BSP_W5500_PORT, BSP_W5500_CS_PIN, GPIO_PIN_RESET);
  (void)HAL_SPI_TransmitReceive(&bsp_w5500_spi, frame, rx, 4U, 100U);
  HAL_GPIO_WritePin(BSP_W5500_PORT, BSP_W5500_CS_PIN, GPIO_PIN_SET);
}

uint8_t BSP_W5500_ReadVersion(void)
{
  return BSP_W5500_RegRead(BSP_W5500_VERSIONR_ADDR);
}

void BSP_W5500_SoftReset(void)
{
  uint32_t guard = 0U;

  BSP_W5500_RegWrite(BSP_W5500_MR, 0x80U); /* MR.RST=1 触发软复位 */

  /*
   * 等待复位完成：MR.RST 由硬件自动清零。
   * 复位期间 W5500 不接受寄存器访问，配置若落在窗口内会被丢弃，
   * 必须等 RST 位清零后再继续。
   */
  while ((BSP_W5500_RegRead(BSP_W5500_MR) & 0x80U) != 0U)
  {
    if (++guard > 100000U)
    {
      break; /* 异常保护，避免死循环 */
    }
  }

  /* 复位后 PHY 重新启动自动协商，等待其稳定再配置网络参数。 */
  HAL_Delay(100U);
}

void BSP_W5500_SetNetInfo(const bsp_w5500_netinfo_t *info)
{
  uint8_t i;

  if (info == 0)
  {
    return;
  }

  /* 网关 GAR（4 字节） */
  for (i = 0U; i < 4U; i++)
  {
    BSP_W5500_RegWrite(BSP_W5500_GAR + i, info->gateway[i]);
  }
  /* 子网掩码 SUBNR（4 字节） */
  for (i = 0U; i < 4U; i++)
  {
    BSP_W5500_RegWrite(BSP_W5500_SUBNR + i, info->subnet[i]);
  }
  /* 本机 MAC SHAR（6 字节） */
  for (i = 0U; i < 6U; i++)
  {
    BSP_W5500_RegWrite(BSP_W5500_SHAR + i, info->mac[i]);
  }
  /* 本机 IP SIPR（4 字节） */
  for (i = 0U; i < 4U; i++)
  {
    BSP_W5500_RegWrite(BSP_W5500_SIPR + i, info->ip[i]);
  }
}

uint8_t BSP_W5500_GetLinkState(void)
{
  uint8_t phy = BSP_W5500_RegRead(BSP_W5500_PHYCFGR);

  return ((phy & BSP_W5500_PHYCFGR_LNK) != 0U) ? 1U : 0U;
}

uint8_t BSP_W5500_ReadPhyCfg(void)
{
  return BSP_W5500_RegRead(BSP_W5500_PHYCFGR);
}

/* One complete four-byte frame per socket register byte. No HAL stop/start
 * with CS low between the address and the value of a control register. */
static uint8_t bsp_w5500_sn_transfer(uint8_t sn, uint16_t offset, uint8_t write,
                                     uint8_t *value)
{
  uint32_t addr = bsp_w5500_addrsel(offset, BSP_W5500_BSB_SOCKET(sn), write);
  uint8_t tx[4] = {(uint8_t)(addr >> 16U), (uint8_t)(addr >> 8U),
                   (uint8_t)addr, write ? *value : 0xFFU};
  uint8_t rx[4];
  HAL_StatusTypeDef status;
  HAL_GPIO_WritePin(BSP_W5500_PORT, BSP_W5500_CS_PIN, GPIO_PIN_RESET);
  status = HAL_SPI_TransmitReceive(&bsp_w5500_spi, tx, rx, 4U, 100U);
  bsp_w5500_frame_end();
  if (status != HAL_OK) return 0U;
  if (!write) *value = rx[3];
  return 1U;
}

static uint8_t bsp_w5500_sn_read(uint8_t sn, uint16_t offset)
{
  uint8_t value = 0U;
  return bsp_w5500_sn_transfer(sn, offset, BSP_W5500_RWB_READ, &value) ? value : 0U;
}

static uint8_t bsp_w5500_sn_write(uint8_t sn, uint16_t offset, uint8_t value)
{
  return bsp_w5500_sn_transfer(sn, offset, BSP_W5500_RWB_WRITE, &value);
}

/* Read high then low as in WIZnet ioLibrary. Dynamic pairs are sampled twice. */
static uint8_t bsp_w5500_sn_read16(uint8_t sn, uint16_t offset, uint16_t *value)
{
  uint8_t bytes[2];
  if (!bsp_w5500_sn_transfer(sn, offset, BSP_W5500_RWB_READ, &bytes[0]) ||
      !bsp_w5500_sn_transfer(sn, (uint16_t)(offset + 1U), BSP_W5500_RWB_READ, &bytes[1])) return 0U;
  *value = (uint16_t)(((uint16_t)bytes[0] << 8U) | bytes[1]);
  return 1U;
}

/* Do not use a torn size or an unstable buffer pointer. */
static uint8_t bsp_w5500_sn_read16_stable(uint8_t sn, uint16_t offset, uint16_t *value)
{
  uint16_t previous, current;
  unsigned i;
  if (!bsp_w5500_sn_read16(sn, offset, &previous)) return 0U;
  for (i = 0U; i < 8U; ++i)
  {
    if (!bsp_w5500_sn_read16(sn, offset, &current)) return 0U;
    if (current == previous)
    {
      *value = current;
      return 1U;
    }
    previous = current;
  }
  return 0U;
}

static uint8_t bsp_w5500_sn_write16(uint8_t sn, uint16_t offset, uint16_t value)
{
  return bsp_w5500_sn_write(sn, offset, (uint8_t)(value >> 8U)) &&
         bsp_w5500_sn_write(sn, (uint16_t)(offset + 1U), (uint8_t)value);
}

/* Only the readback is retried. Do not repeat a RECV, SEND or user command. */
static uint8_t bsp_w5500_check_pointer(uint8_t sn, uint16_t offset, uint16_t expected)
{
  uint16_t actual = 0U;
  unsigned i;
  uint8_t rx = offset == BSP_W5500_SN_RX_RD;
  for (i = 0U; i < 4U; ++i)
  {
    if (!bsp_w5500_sn_read16(sn, offset, &actual))
      return socket_fault(sn, rx ? W5500_RX_READBACK : W5500_TX_READBACK, expected, actual);
    if (actual == expected) return 1U;
  }
  return socket_fault(sn, rx ? W5500_RX_MISMATCH : W5500_TX_MISMATCH, expected, actual);
}

/* Socket 命令执行：写 Sn_CR 后轮询至清零。 */
static uint8_t bsp_w5500_cmd(uint8_t sn, uint8_t cmd)
{
  uint32_t start_tick = HAL_GetTick();

  uint8_t command;
  if (!bsp_w5500_sn_write(sn, BSP_W5500_SN_CR, cmd)) return 0U;
  for (;;)
  {
    if (!bsp_w5500_sn_transfer(sn, BSP_W5500_SN_CR, BSP_W5500_RWB_READ, &command)) return 0U;
    if (command == 0U) return 1U;
    if ((uint32_t)(HAL_GetTick() - start_tick) >= BSP_W5500_COMMAND_TIMEOUT_MS)
    {
      return 0U;
    }
    HAL_Delay(1U);
  }
}

/* Sn_CR 清零只表示命令已被接收，必须继续确认目标状态已经到达。 */
static uint8_t bsp_w5500_wait_status(uint8_t sn,
                                    uint8_t expected_status,
                                    uint32_t timeout_ms)
{
  uint32_t start_tick = HAL_GetTick();

  do
  {
    uint8_t status;
    if (!bsp_w5500_sn_transfer(sn, BSP_W5500_SN_SR, BSP_W5500_RWB_READ, &status)) return 0U;
    /* A peer can complete part or all of the handshake before this poll. */
    if (status == expected_status ||
        (expected_status == BSP_W5500_SOCK_LISTEN &&
         (status == BSP_W5500_SOCK_SYNRECV || status == BSP_W5500_SOCK_ESTABLISHED)))
    {
      return 1U;
    }
    HAL_Delay(1U);
  } while ((uint32_t)(HAL_GetTick() - start_tick) < timeout_ms);

  return 0U;
}

uint8_t BSP_W5500_SocketIrq(uint8_t sn)
{
  uint8_t irq;

  if (sn > 7U)
  {
    return 0U;
  }

  irq = bsp_w5500_sn_read(sn, BSP_W5500_SN_IR);

  if (irq != 0x00U)
  {
    bsp_w5500_sn_write(sn, BSP_W5500_SN_IR, irq); /* 写 1 清零 */
  }
  return irq;
}

uint8_t BSP_W5500_SocketStatusChecked(uint8_t sn, uint8_t *status)
{
  if (sn > 7U || !status) return 0U;
  return bsp_w5500_sn_transfer(sn, BSP_W5500_SN_SR, BSP_W5500_RWB_READ, status);
}

uint8_t BSP_W5500_SocketStatus(uint8_t sn)
{
  uint8_t status;
  return BSP_W5500_SocketStatusChecked(sn, &status) ? status : BSP_W5500_SOCK_CLOSED;
}

void BSP_W5500_SocketGetRemote(uint8_t sn, uint8_t *dip, uint16_t *dport)
{
  uint8_t i;

  if (sn > 7U)
  {
    return;
  }

  if (dip != 0)
  {
    for (i = 0U; i < 4U; i++)
    {
      dip[i] = bsp_w5500_sn_read(sn, (uint16_t)(BSP_W5500_SN_DIPR + i));
    }
  }
  if (dport != 0)
  {
    if (!bsp_w5500_sn_read16(sn, BSP_W5500_SN_DPORT, dport)) *dport = 0U;
  }
}

uint16_t BSP_W5500_SocketRxSize(uint8_t sn)
{
  uint16_t size;
  if (sn > 7U || !bsp_w5500_sn_read16_stable(sn, BSP_W5500_SN_RX_RSR, &size)) return 0U;
  return size;
}

uint16_t BSP_W5500_SocketTxFree(uint8_t sn)
{
  uint16_t size;
  if (sn > 7U || !bsp_w5500_sn_read16_stable(sn, BSP_W5500_SN_TX_FSR, &size)) return 0U;
  return size;
}

uint8_t BSP_W5500_SocketOpen(uint8_t sn, uint8_t mode, uint16_t port)
{
  uint8_t expected_status;

  if (sn > 7U)
  {
    return 0U;
  }

  /* Do not reopen an active socket on a transient SPI error. */
  if (!BSP_W5500_SocketStatusChecked(sn, &expected_status)) return 0U;
  if (expected_status != BSP_W5500_SOCK_CLOSED)
  {
    (void)bsp_w5500_cmd(sn, BSP_W5500_CR_CLOSE);
    if (bsp_w5500_wait_status(sn,
                              BSP_W5500_SOCK_CLOSED,
                              BSP_W5500_COMMAND_TIMEOUT_MS) == 0U)
    {
      return 0U;
    }
  }

  /* 清除上一次连接遗留的中断状态，再配置并打开 Socket。 */
  if (!bsp_w5500_sn_write(sn, BSP_W5500_SN_IR, 0xFFU) ||
      !bsp_w5500_sn_write(sn, BSP_W5500_SN_MR, mode) ||
      !bsp_w5500_sn_write16(sn, BSP_W5500_SN_PORT, port) ||
      !bsp_w5500_cmd(sn, BSP_W5500_CR_OPEN))
  {
    return 0U;
  }

  expected_status = ((mode & 0x0FU) == BSP_W5500_SN_MR_TCP)
                  ? BSP_W5500_SOCK_INIT
                  : BSP_W5500_SOCK_UDP;
  if (bsp_w5500_wait_status(sn,
                            expected_status,
                            BSP_W5500_COMMAND_TIMEOUT_MS) == 0U)
  {
    return 0U;
  }

  return 1U;
}

void BSP_W5500_SocketClose(uint8_t sn)
{
  if (sn <= 7U)
  {
    bsp_w5500_sn_write(sn, BSP_W5500_SN_IR, 0xFFU);
    (void)bsp_w5500_cmd(sn, BSP_W5500_CR_CLOSE);
    (void)bsp_w5500_wait_status(sn,
                                BSP_W5500_SOCK_CLOSED,
                                BSP_W5500_COMMAND_TIMEOUT_MS);
  }
}

uint8_t BSP_W5500_SocketListen(uint8_t sn)
{
  if ((sn > 7U) ||
      (bsp_w5500_cmd(sn, BSP_W5500_CR_LISTEN) == 0U))
  {
    return 0U;
  }

  return bsp_w5500_wait_status(sn,
                               BSP_W5500_SOCK_LISTEN,
                               BSP_W5500_COMMAND_TIMEOUT_MS);
}

uint8_t BSP_W5500_SocketConnect(uint8_t sn, const uint8_t *dip, uint16_t dport)
{
  uint8_t i;

  if ((sn > 7U) || (dip == 0))
  {
    return 0U;
  }
  for (i = 0U; i < 4U; i++)
  {
    if (!bsp_w5500_sn_write(sn, BSP_W5500_SN_DIPR + i, dip[i])) return 0U;
  }
  if (!bsp_w5500_sn_write16(sn, BSP_W5500_SN_DPORT, dport)) return 0U;
  return bsp_w5500_cmd(sn, BSP_W5500_CR_CONNECT);
}

uint8_t BSP_W5500_SocketSetDestination(uint8_t sn, const uint8_t *ip, uint16_t port)
{
  uint8_t i;
  if (sn > 7U || ip == 0 || port == 0U) return 0U;
  for (i = 0U; i < 4U; ++i)
  {
    if (!bsp_w5500_sn_write(sn, BSP_W5500_SN_DIPR + i, ip[i])) return 0U;
  }
  return bsp_w5500_sn_write16(sn, BSP_W5500_SN_DPORT, port);
}

void BSP_W5500_SocketDisconnect(uint8_t sn)
{
  if (sn <= 7U)
  {
    (void)bsp_w5500_cmd(sn, BSP_W5500_CR_DISCON);
  }
}

static uint8_t bsp_w5500_commit_rx(uint8_t sn, uint16_t pointer, uint16_t length)
{
  uint16_t next = (uint16_t)(pointer + length);
  /* Update RX_RD and issue RECV in order. Verify after command acceptance,
   * before passing the frame up to a handler that may change outputs. */
  if (!bsp_w5500_sn_write16(sn, BSP_W5500_SN_RX_RD, next))
    return socket_fault(sn, W5500_RX_WRITE, next, pointer);
  if (!bsp_w5500_cmd(sn, BSP_W5500_CR_RECV))
    return socket_fault(sn, W5500_RX_RECV, next, pointer);
  if (!bsp_w5500_check_pointer(sn, BSP_W5500_SN_RX_RD, next)) return 0U;
  ++g_w5500_diag[sn].rx_commits;
  return 1U;
}

uint16_t BSP_W5500_SocketRecv(uint8_t sn, uint8_t *data, uint16_t len)
{
  uint16_t pointer;
  uint32_t addrsel;
  uint8_t ok;
  if (sn > 7U || data == 0 || len == 0U) return 0U;
  if (!bsp_w5500_sn_read16_stable(sn, BSP_W5500_SN_RX_RD, &pointer))
    return socket_fault(sn, W5500_RX_POINTER, len, 0U);

  addrsel = bsp_w5500_addrsel(pointer, BSP_W5500_BSB_RXBUF(sn), BSP_W5500_RWB_READ);
  ok = bsp_w5500_frame_start(addrsel) && BSP_W5500_SpiTransfer(0, data, len);
  bsp_w5500_frame_end();
  if (!ok) return socket_fault(sn, W5500_RX_DATA, len, pointer);
  if (!bsp_w5500_commit_rx(sn, pointer, len)) return 0U;
  return len;
}

uint16_t BSP_W5500_SocketRecvUdp(uint8_t sn, uint8_t *data, uint16_t capacity,
                                 uint8_t peer_ip[4], uint16_t *peer_port)
{
  uint8_t header[8];
  uint16_t length, available, pointer;
  uint32_t addrsel;
  if (sn > 7U || data == 0 || peer_ip == 0 || peer_port == 0) return 0U;
  available = BSP_W5500_SocketRxSize(sn);
  if (available < 8U || !bsp_w5500_sn_read16_stable(sn, BSP_W5500_SN_RX_RD, &pointer)) return 0U;

  addrsel = bsp_w5500_addrsel(pointer, BSP_W5500_BSB_RXBUF(sn), BSP_W5500_RWB_READ);
  if (!bsp_w5500_frame_start(addrsel) || !BSP_W5500_SpiTransfer(0, header, 8U))
  {
    bsp_w5500_frame_end();
    return 0U;
  }
  length = (uint16_t)(((uint16_t)header[6] << 8U) | header[7]);
  if (length > capacity || (uint32_t)length + 8U > available)
  {
    bsp_w5500_frame_end();
    BSP_W5500_SocketClose(sn);
    return 0U;
  }
  if (length && !BSP_W5500_SpiTransfer(0, data, length))
  {
    bsp_w5500_frame_end();
    return 0U;
  }
  bsp_w5500_frame_end();
  if (!bsp_w5500_commit_rx(sn, pointer, (uint16_t)(8U + length)))
  {
    BSP_W5500_SocketClose(sn);
    return 0U;
  }
  memcpy(peer_ip, header, 4);
  *peer_port = (uint16_t)(((uint16_t)header[4] << 8U) | header[5]);
  return length;
}

uint8_t BSP_W5500_SocketSendBegin(uint8_t sn, const uint8_t *data, uint16_t len)
{
  uint32_t addrsel;
  uint16_t pointer, actual, next;
  uint8_t ok;
  uint16_t free_size;
  if (sn > 7U || data == 0 || len == 0U) return 0U;
  free_size = BSP_W5500_SocketTxFree(sn);
  if (free_size < len) return socket_fault(sn, W5500_TX_SPACE, len, free_size);

  /* TCP reinitializes Sn_TX_WR during the handshake, after OPEN. Always
   * address the ring from the current hardware pointer (W5500 DS 4.2).
   * Only commit the bytes of this frame, even across 16-bit wraparound. */
  if (!bsp_w5500_sn_read16_stable(sn, BSP_W5500_SN_TX_WR, &pointer))
    return socket_fault(sn, W5500_TX_POINTER, len, 0U);
  /* One outstanding send per socket. Never prepend an old unsent range. */
  if (!bsp_w5500_sn_read16_stable(sn, BSP_W5500_SN_TX_RD, &actual))
    return socket_fault(sn, W5500_TX_READBACK, pointer, 0U);
  if (actual != pointer) return socket_fault(sn, W5500_TX_POINTER, pointer, actual);
  next = (uint16_t)(pointer + len);
  addrsel = bsp_w5500_addrsel(pointer, BSP_W5500_BSB_TXBUF(sn), BSP_W5500_RWB_WRITE);
  ok = bsp_w5500_frame_start(addrsel) && BSP_W5500_SpiTransfer(data, 0, len);
  bsp_w5500_frame_end();
  if (!ok) return socket_fault(sn, W5500_TX_DATA, len, pointer);

  if (!bsp_w5500_sn_write(sn, BSP_W5500_SN_IR, BSP_W5500_IR_SEND_OK | BSP_W5500_IR_TIMEOUT))
    return socket_fault(sn, W5500_TX_IRQ, len, pointer);
  if (!bsp_w5500_sn_write16(sn, BSP_W5500_SN_TX_WR, next))
    return socket_fault(sn, W5500_TX_WRITE, next, pointer);
  /* This board can still report the original TX_WR before SEND. Reject
   * unrelated values here, then require the exact end after SEND_OK. */
  if (!bsp_w5500_sn_read16_stable(sn, BSP_W5500_SN_TX_WR, &actual))
    return socket_fault(sn, W5500_TX_READBACK, next, 0U);
  if (actual != pointer && actual != next)
    return socket_fault(sn, W5500_TX_MISMATCH, next, actual);
  if (!bsp_w5500_cmd(sn, BSP_W5500_CR_SEND))
    return socket_fault(sn, W5500_TX_SEND, len, pointer);
  tx_end[sn] = next;
  return 1U;
}

uint8_t BSP_W5500_SocketSendPoll(uint8_t sn)
{
  uint8_t irq;
  if (sn > 7U) return 2U;
  if (!bsp_w5500_sn_transfer(sn, BSP_W5500_SN_IR, BSP_W5500_RWB_READ, &irq))
  {
    socket_fault(sn, W5500_TX_POLL, 0U, 0U);
    return 2U;
  }
  if (irq & BSP_W5500_IR_TIMEOUT)
  {
    (void)bsp_w5500_sn_write(sn, BSP_W5500_SN_IR, BSP_W5500_IR_TIMEOUT);
    socket_fault(sn, W5500_TX_TIMEOUT, 0U, irq);
    return 2U;
  }
  if (irq & BSP_W5500_IR_SEND_OK)
  {
    if (!bsp_w5500_sn_write(sn, BSP_W5500_SN_IR, BSP_W5500_IR_SEND_OK))
    {
      socket_fault(sn, W5500_TX_IRQ, BSP_W5500_IR_SEND_OK, irq);
      return 2U;
    }
    if (!bsp_w5500_check_pointer(sn, BSP_W5500_SN_TX_WR, tx_end[sn]) ||
        !bsp_w5500_check_pointer(sn, BSP_W5500_SN_TX_RD, tx_end[sn])) return 2U;
    ++g_w5500_diag[sn].tx_completions;
    return 1U;
  }
  return 0U;
}

uint8_t BSP_W5500_SocketSend(uint8_t sn, const uint8_t *data, uint16_t len)
{
  uint32_t start_tick; uint8_t result;
  if (BSP_W5500_SocketSendBegin(sn,data,len)==0U) return 0U;

  start_tick = HAL_GetTick();
  do
  {
    result=BSP_W5500_SocketSendPoll(sn);
    if (result!=0U) return result==1U ? 1U : 0U;
    HAL_Delay(1U);
  } while ((uint32_t)(HAL_GetTick() - start_tick) < BSP_W5500_SEND_TIMEOUT_MS);

  return socket_fault(sn, W5500_TX_TIMEOUT, len, 0U);
}

uint8_t BSP_W5500_Init(void)
{
  uint8_t version;

  if ((bsp_w5500_pin_clock_init() == 0U) || (bsp_w5500_spi_config() == 0U))
  {
    return 0U;
  }

  version = BSP_W5500_ReadVersion();
  if (version != BSP_W5500_EXPECT_VERSION)
  {
    return version;
  }

  BSP_W5500_SoftReset();
  return BSP_W5500_ReadVersion();
}
