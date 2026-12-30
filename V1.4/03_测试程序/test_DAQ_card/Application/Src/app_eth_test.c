/**
 * @file    app_eth_test.c
 * @brief   以太网功能测试应用（TCP Server echo，测试工程）
 *
 * 测试流程：
 *   1. 初始化 W5500（SPI + 软复位 + 网络参数 + PHY 链接等待）；
 *   2. Socket0 配置为 TCP Server，监听端口 5000；
 *   3. 接受客户端接入，打印接入事件与对端地址；
 *   4. 收到数据后原样回显，并按帧打印收发 HEX 日志；
 *   5. 客户端断开时打印断开事件，Socket 回到监听态。
 *
 * 网络参数（测试固定值）：
 *   IP=192.168.1.10，子网=255.255.255.0，网关=192.168.1.1，
 *   MAC=02:00:00:00:00:10（本地管理地址，避免与真实网卡冲突）。
 */

#include "app_eth_test.h"

#include <stdio.h>
#include <string.h>

#include "main.h"
#include "bsp_w5500.h"

/* ---- 测试参数 ---- */
#define ETH_TEST_PORT         5000U   /* TCP 监听端口 */
#define ETH_TEST_RX_MAX       512U    /* 单帧最大接收长度 */
#define ETH_TEST_LINK_TIMEOUT 500U    /* PHY 链接等待轮询次数（每次约 10ms） */

/* ---- 网络参数 ---- */
static const bsp_w5500_netinfo_t eth_netinfo =
{
  { 192U, 168U, 1U, 1U },        /* 网关     */
  { 255U, 255U, 255U, 0U },      /* 子网掩码 */
  { 0x02U, 0x00U, 0x00U, 0x00U, 0x00U, 0x10U }, /* MAC */
  { 192U, 168U, 1U, 10U }        /* 本机 IP  */
};

/* ---- 接收缓冲 ---- */
static uint8_t eth_rx_buf[ETH_TEST_RX_MAX];

/* ---- 状态标志 ---- */
static uint8_t eth_initialized = 0U;
static uint8_t eth_link_state = 0U;

/* 打印 IPv4 地址 */
static void eth_print_ip(const uint8_t *ip)
{
  if (ip != 0)
  {
    printf("%u.%u.%u.%u", (unsigned int)ip[0], (unsigned int)ip[1],
           (unsigned int)ip[2], (unsigned int)ip[3]);
  }
}

/* 打印一帧数据 HEX（最多 64 字节/行，超长截断提示） */
static void eth_print_hex(const uint8_t *data, uint16_t len)
{
  uint16_t i;
  uint16_t show = (len > 64U) ? 64U : len;

  for (i = 0U; i < show; i++)
  {
    printf("%02X ", (unsigned int)data[i]);
  }
  if (show < len)
  {
    printf("... (+%u bytes) ", (unsigned int)(len - show));
  }
}

uint8_t ETH_Test_Init(void)
{
  uint32_t guard = 0U;
  uint8_t version;

  /* 1. 芯片初始化与版本检查 */
  version = BSP_W5500_Init();
  if (version != BSP_W5500_EXPECT_VERSION)
  {
    printf("[ETH] W5500 init failed: VERSIONR=0x%02X\r\n", (unsigned int)version);
    return 0U;
  }
  printf("[ETH] W5500 init OK: VERSIONR=0x%02X\r\n", (unsigned int)version);

  /* 2. BSP 已完成软复位，写入固定测试网络参数。 */
  BSP_W5500_SetNetInfo(&eth_netinfo);

  /* 写后读回验证（诊断）：确认网络参数真正写入 W5500 */
  {
    uint8_t i;
    uint8_t ip_back[4];

    for (i = 0U; i < 4U; i++)
    {
      ip_back[i] = BSP_W5500_RegRead((uint16_t)(BSP_W5500_SIPR + i));
    }
    printf("[ETH] network: IP=");
    eth_print_ip(eth_netinfo.ip);
    printf(" readback=");
    eth_print_ip(ip_back);
    printf("\r\n");

    if (memcmp(ip_back, eth_netinfo.ip, sizeof(ip_back)) != 0)
    {
      printf("[ETH] network register readback failed\r\n");
      return 0U;
    }
  }
  printf("[ETH] MAC=%02X:%02X:%02X:%02X:%02X:%02X GW=",
         (unsigned int)eth_netinfo.mac[0], (unsigned int)eth_netinfo.mac[1],
         (unsigned int)eth_netinfo.mac[2], (unsigned int)eth_netinfo.mac[3],
         (unsigned int)eth_netinfo.mac[4], (unsigned int)eth_netinfo.mac[5]);
  eth_print_ip(eth_netinfo.gateway);
  printf("\r\n");

  /* 3. 等待 PHY 链接（网线插入） */
  while (BSP_W5500_GetLinkState() == 0U)
  {
    if (++guard >= ETH_TEST_LINK_TIMEOUT)
    {
      printf("[ETH] PHY link down: PHYCFGR=0x%02X\r\n", (unsigned int)BSP_W5500_ReadPhyCfg());
      eth_initialized = 1U;
      return 1U; /* 网线未插也允许继续，链接后自动恢复监听 */
    }
    HAL_Delay(10U);
  }
  printf("[ETH] PHY link up: PHYCFGR=0x%02X\r\n", (unsigned int)BSP_W5500_ReadPhyCfg());
  eth_link_state = 1U;
  eth_initialized = 1U;
  return 1U;
}

void ETH_Test_Process(void)
{
  uint8_t sock_state;
  uint8_t irq;
  uint8_t link_state;
  uint16_t rx_size;

  if (eth_initialized == 0U)
  {
    return;
  }

  link_state = BSP_W5500_GetLinkState();
  if (link_state != eth_link_state)
  {
    eth_link_state = link_state;
    printf("[ETH] PHY link %s: PHYCFGR=0x%02X\r\n",
           (link_state != 0U) ? "up" : "down",
           (unsigned int)BSP_W5500_ReadPhyCfg());
  }
  if (link_state == 0U)
  {
    return;
  }

  sock_state = BSP_W5500_SocketStatus(0U);

  switch (sock_state)
  {
    case BSP_W5500_SOCK_CLOSED:
      /* 关闭态：打开 TCP Server 并监听 */
      if (BSP_W5500_SocketOpen(0U, BSP_W5500_SN_MR_TCP, ETH_TEST_PORT) == 0U)
      {
        printf("[ETH] socket open failed\r\n");
        return;
      }
      /* 诊断：Open 命令后的 Socket 状态，应为 INIT(0x13) */
      printf("[ETH] socket opened: Sn_SR=0x%02X\r\n", (unsigned int)BSP_W5500_SocketStatus(0U));
      if (BSP_W5500_SocketListen(0U) == 0U)
      {
        printf("[ETH] listen failed; rebuilding socket\r\n");
        BSP_W5500_SocketClose(0U);
        return;
      }
      printf("[ETH] TCP server listening: ");
      eth_print_ip(eth_netinfo.ip);
      printf(":%u\r\n", (unsigned int)ETH_TEST_PORT);
      break;

    case BSP_W5500_SOCK_LISTEN:
      /* 监听态：等待客户端接入（状态自动迁移到 ESTABLISHED） */
      break;

    case BSP_W5500_SOCK_ESTABLISHED:
      /* 建立态：处理数据收发与断开事件 */
      irq = BSP_W5500_SocketIrq(0U);
      if ((irq & (BSP_W5500_IR_DISCON | BSP_W5500_IR_TIMEOUT)) != 0U)
      {
        printf("[ETH] client disconnected\r\n");
        BSP_W5500_SocketClose(0U);
        break;
      }

      rx_size = BSP_W5500_SocketRxSize(0U);
      if (rx_size > 0U)
      {
        uint16_t requested_len = (rx_size > ETH_TEST_RX_MAX) ? ETH_TEST_RX_MAX : rx_size;
        uint16_t recv_len;

        recv_len = BSP_W5500_SocketRecv(0U, eth_rx_buf, requested_len);
        if (recv_len != requested_len)
        {
          printf("[ETH] RX SPI transfer failed\r\n");
          BSP_W5500_SocketClose(0U);
          break;
        }
        printf("[ETH] RX %u bytes: ", (unsigned int)recv_len);
        eth_print_hex(eth_rx_buf, recv_len);
        printf("\r\n");

        /* Echo the received payload unchanged. */
        if (BSP_W5500_SocketSend(0U, eth_rx_buf, recv_len) != 0U)
        {
          printf("[ETH] TX echo %u bytes OK\r\n", (unsigned int)recv_len);
        }
        else
        {
          printf("[ETH] TX echo failed\r\n");
        }
      }
      break;

    case BSP_W5500_SOCK_CLOSE_WAIT:
      /* 对端发起关闭：本地关闭回到监听态 */
      printf("[ETH] client closed connection\r\n");
      BSP_W5500_SocketClose(0U);
      break;

    default:
      /* 其他异常状态：关闭重建 */
      BSP_W5500_SocketClose(0U);
      break;
  }
}

void ETH_Test_Run(void)
{
  printf("\r\n[ETH] standalone W5500 TCP echo test\r\n");
  printf("[ETH] pins: CS=PE11 SCLK=PE12 MISO=PE13 MOSI=PE14 INT=PE15\r\n");

  if (ETH_Test_Init() == 0U)
  {
    printf("[ETH] fatal: verify power, SPI wiring and W5500 soldering\r\n");
    for (;;)
    {
      HAL_Delay(1000U);
    }
  }

  for (;;)
  {
    ETH_Test_Process();
    HAL_Delay(10U);
  }
}
