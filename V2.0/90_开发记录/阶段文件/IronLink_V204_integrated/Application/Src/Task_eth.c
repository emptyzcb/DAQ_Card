#include "sys.h"
#include "Task_eth.h"
#if BOARD_V2_ENABLE_CELLULAR
#include "cellular.h"
#endif
#include "wifi_link.h"
#include <stdarg.h>
#include "network_mirror.h"
#include "udp_reply_scheduler.h"

/*
 * 以太网服务任务（承载原 RS485 业务）
 * ----------------------------------
 * W5500 TCP Server：监听 5000 端口，按标准 Modbus TCP 的 MBAP 长度字段
 * 从 TCP 字节流中组帧，再复用现有 Modbus RTU/IOCF 业务处理器。
 *
 * 这样原 RS485 从机上跑的全部业务——0x03/0x06/0x10 寄存器读写、
 * 以及 IOCF 规则下载（自定义功能码）——零改动迁移到以太网。
 *
 * 网络配置从双槽读取，空白时使用下方默认地址。MAC 由芯片 UID 生成。
 * 仅本任务操作 SPI4。发送跨周期确认，避免等 TCP 时拖住 WiFi 和发现报文。
 */

#define APP_ETH_TCP_PORT        5000U
#define APP_ETH_RX_BUF_SIZE     (MODBUS_TCP_MAX_ADU_SIZE * 2U)
#define APP_ETH_LINK_GUARD      500U   /* PHY 链接等待轮询上限（x10 ms） */

#define APP_ETH_PARTIAL_MS      2000U  /* no progress while assembling an ADU */
#define APP_ETH_TX_LIMIT_MS     3000U
#define APP_ETH_SPI_CHECK_MS    1000U
#define APP_ETH_LED_FAST_MS     125U   /* 4 complete flashes/sec */
#define APP_ETH_LED_SLOW_MS     500U   /* 1 complete flash/sec */

static bsp_w5500_netinfo_t g_eth_netinfo =
{
  { 192U, 168U, 1U, 1U },
  { 255U, 255U, 255U, 0U },
  { 0x02U, 0x00U, 0x00U, 0x00U, 0x00U, 0x10U },
  { 192U, 168U, 1U, 10U }
};

/* Network slots: bank 2 sectors 4/5. Sectors 6/7 belong to IO control. */
#define NET_SLOT_A 0x08180000UL
#define NET_SLOT_B 0x081A0000UL
#define NET_DISCOVERY_PORT 39590U
#define NET_RESPONSE_PORT 39591U
static uint16_t g_eth_port = APP_ETH_TCP_PORT;
static uint8_t g_network_uid[12];
static uint8_t g_network_reset_pending;
/* Until checked or written, no redundant flash-backed configuration is guaranteed. */
static uint8_t g_network_backup_degraded=1U;
static uint32_t g_network_reset_tick;
static UdpReplyScheduler g_udp_reply;

static int net_udp_begin(const uint8_t *ip,uint16_t port,const uint8_t *data,uint16_t len,void *context)
{
  (void)context;
  return BSP_W5500_SocketSetDestination(1U,ip,port) && BSP_W5500_SocketSendBegin(1U,data,len);
}
static unsigned net_udp_poll(void *context) { (void)context; return BSP_W5500_SocketSendPoll(1U); }
static void net_udp_abort(void *context) { (void)context; BSP_W5500_SocketClose(1U); }

static void net_copy_uid_word(uint8_t *out, uint32_t value)
{
  out[0]=(uint8_t)(value>>24); out[1]=(uint8_t)(value>>16);
  out[2]=(uint8_t)(value>>8); out[3]=(uint8_t)value;
}

static void net_init_identity(void)
{
  uint32_t hash = 2166136261UL; unsigned i;
  net_copy_uid_word(g_network_uid, HAL_GetUIDw0());
  net_copy_uid_word(g_network_uid+4, HAL_GetUIDw1());
  net_copy_uid_word(g_network_uid+8, HAL_GetUIDw2());
  for (i=0U; i<12U; ++i) hash = (hash ^ g_network_uid[i]) * 16777619UL;
  /* Locally administered unicast MAC, deterministically derived from the UID. */
  g_eth_netinfo.mac[0]=0x02U; g_eth_netinfo.mac[1]=g_network_uid[0] ^ g_network_uid[8];
  g_eth_netinfo.mac[2]=(uint8_t)(hash>>24); g_eth_netinfo.mac[3]=(uint8_t)(hash>>16);
  g_eth_netinfo.mac[4]=(uint8_t)(hash>>8); g_eth_netinfo.mac[5]=(uint8_t)hash;
}

static void net_load(void)
{
  const NetworkRecord *a=(const NetworkRecord *)NET_SLOT_A, *b=(const NetworkRecord *)NET_SLOT_B;
  int selected=network_record_select(a,b); const NetworkRecord *r=selected==1 ? a : b;
  if (selected != 0) {
    memcpy(g_eth_netinfo.ip,r->ip,4); memcpy(g_eth_netinfo.subnet,r->mask,4);
    memcpy(g_eth_netinfo.gateway,r->gateway,4); g_eth_port=r->port;
  }
}

static int net_write_slot(unsigned slot, const NetworkRecord *r, void *context)
{
  uint32_t address=slot==1U ? NET_SLOT_A : NET_SLOT_B;
  uint32_t sector=slot==1U ? FLASH_SECTOR_4 : FLASH_SECTOR_5, error=0U;
  FLASH_EraseInitTypeDef erase={0}; static NetworkRecord word __ALIGNED(32);
  (void)context;
  erase.TypeErase=FLASH_TYPEERASE_SECTORS; erase.Banks=FLASH_BANK_2;
  erase.Sector=sector; erase.NbSectors=1U; erase.VoltageRange=FLASH_VOLTAGE_RANGE_3;
  word=*r;
  if (HAL_FLASH_Unlock()!=HAL_OK) return 0U;
  if (HAL_FLASHEx_Erase(&erase,&error)!=HAL_OK ||
      HAL_FLASH_Program(FLASH_TYPEPROGRAM_FLASHWORD,address,(uint32_t)&word)!=HAL_OK) {
    HAL_FLASH_Lock(); return 0U;
  }
  HAL_FLASH_Lock();
  SCB_InvalidateDCache_by_Addr((uint32_t *)address,32);
  return network_record_valid((const NetworkRecord *)address) &&
         memcmp((const void *)address,r,sizeof(*r))==0 ? 1U : 0U;
}

static unsigned net_save(NetworkRecord *r)
{
  unsigned result;
  if (g_network_reset_pending) return NETWORK_MIRROR_FAILED;
  result=network_mirror_commit(r,(const NetworkRecord *)NET_SLOT_A,(const NetworkRecord *)NET_SLOT_B,net_write_slot,0);
  g_network_backup_degraded=(result==NETWORK_MIRROR_COMPLETE) ? 0U : 1U;
  return result;
}

/* Private Modbus TCP function 0x42: read or save the selected board's settings. */
static uint16_t net_handle_tcp(const uint8_t *req, uint16_t len, uint8_t *out)
{
  NetworkRecord next; uint16_t n=10U; uint8_t status=0U;
  if (len<9U || req[6]!=1U) return 0U;
  if (req[8]==1U && len==9U) {
    memcpy(out+10,g_network_uid,12); memcpy(out+22,g_eth_netinfo.ip,4);
    memcpy(out+26,g_eth_netinfo.subnet,4); memcpy(out+30,g_eth_netinfo.gateway,4);
    out[34]=(uint8_t)(g_eth_port>>8); out[35]=(uint8_t)g_eth_port; n=36U;
  } else if (req[8]==3U && len==9U) {
    status=g_network_backup_degraded ? 3U : 0U;
  } else if (req[8]==2U && len==23U) {
    memset(&next,0,sizeof(next)); memcpy(next.ip,req+9,4); memcpy(next.mask,req+13,4);
    memcpy(next.gateway,req+17,4); next.port=(uint16_t)(((uint16_t)req[21]<<8)|req[22]);
    unsigned save=net_save(&next);
    if (save==NETWORK_MIRROR_FAILED) status=1U;
    else { if (save==NETWORK_MIRROR_DEGRADED) status=3U; g_network_reset_pending=1U; g_network_reset_tick=HAL_GetTick(); }
  } else status=2U;
  memcpy(out,req,4); out[4]=0U; out[5]=(uint8_t)(n-6U);
  out[6]=req[6]; out[7]=0x42U; out[8]=req[8]; out[9]=status;
  return n;
}

/* Discovery/configuration uses broadcast replies, so the PC need not share the IP subnet.
 * Request: DQNC, version, command, reserved(2), nonce(4), [UID(12), IP/mask/gateway/port].
 * Response: same header, status at byte 6, UID at 12 and active/new network at 24. */
static void net_process_udp(void)
{
  static const uint8_t broadcast[4]={255U,255U,255U,255U};
  uint8_t peer[4], request[64], response[38]; uint16_t length, peer_port; unsigned i; uint8_t same_subnet=1U; NetworkRecord next;
  uint8_t status;
  if (!BSP_W5500_SocketStatusChecked(1U,&status)) return;
  if (status!=BSP_W5500_SOCK_UDP) {
    memset(&g_udp_reply,0,sizeof(g_udp_reply));
    if (g_network_reset_pending) return;
    (void)BSP_W5500_SocketOpen(1U,BSP_W5500_SN_MR_UDP,NET_DISCOVERY_PORT); return;
  }
  udp_reply_tick(&g_udp_reply,HAL_GetTick(),net_udp_begin,net_udp_poll,net_udp_abort,0);
  if (udp_reply_busy(&g_udp_reply) || g_network_reset_pending) return;
  length=BSP_W5500_SocketRecvUdp(1U,request,sizeof(request),peer,&peer_port);
  if (length==0U || peer_port==0U) return;
  if ((length!=12U && length!=38U) || memcmp(request,"DQNC",4)!=0 || request[4]!=1U ||
      (request[5]!=1U && request[5]!=2U)) return;
  if ((request[5]==1U && length!=12U) || (request[5]==2U && length!=38U)) return;
  if (request[5]==2U && memcmp(request+12,g_network_uid,12)!=0) return;
  memset(response,0,sizeof(response)); memcpy(response,request,12); response[6]=0U;
  memcpy(response+12,g_network_uid,12);
  if (request[5]==2U) {
    memset(&next,0,sizeof(next)); memcpy(next.ip,request+24,4); memcpy(next.mask,request+28,4);
    memcpy(next.gateway,request+32,4); next.port=(uint16_t)(((uint16_t)request[36]<<8)|request[37]);
    unsigned save=net_save(&next);
    if (save==NETWORK_MIRROR_FAILED) response[6]=1U;
    else { if (save==NETWORK_MIRROR_DEGRADED) response[6]=3U; g_network_reset_pending=1U; g_network_reset_tick=HAL_GetTick(); }
    memcpy(response+24,request+24,14);
  } else {
    memcpy(response+24,g_eth_netinfo.ip,4); memcpy(response+28,g_eth_netinfo.subnet,4);
    memcpy(response+32,g_eth_netinfo.gateway,4); response[36]=(uint8_t)(g_eth_port>>8); response[37]=(uint8_t)g_eth_port;
  }
  for (i=0U; i<4U; ++i) if ((peer[i]&g_eth_netinfo.subnet[i]) != (g_eth_netinfo.ip[i]&g_eth_netinfo.subnet[i])) same_subnet=0U;
  /* Queue both replies; send completion is checked on later task iterations. */
  if (udp_reply_queue(&g_udp_reply,response,same_subnet ? peer : broadcast,peer_port,NET_RESPONSE_PORT))
    udp_reply_tick(&g_udp_reply,HAL_GetTick(),net_udp_begin,net_udp_poll,net_udp_abort,0);
}

static uint8_t  g_eth_rx_buf[APP_ETH_RX_BUF_SIZE];
static uint8_t  g_eth_tx_buf[MODBUS_TCP_MAX_ADU_SIZE];
static uint16_t g_eth_rx_length;
static uint16_t g_eth_rx_offset;
static uint32_t g_eth_last_rx;
static uint32_t g_eth_tx_start;
static uint8_t  g_eth_tx_pending;
static uint8_t  g_eth_close_pending;
static uint8_t  g_eth_initialized = 0U;
static uint8_t  g_eth_link_state  = 0U;
static uint8_t  g_eth_client_connected = 0U;
static uint8_t  g_eth_spi_read_failed = 0U;

static int eth_printf(const char *format, ...)
{
  char line[160];
  va_list args;
  int length;

  va_start(args, format);
  length = vsnprintf(line, sizeof(line), format, args);
  va_end(args);
  if (length > 0)
  {
    uint16_t send_length = (length >= (int)sizeof(line))
                         ? (uint16_t)(sizeof(line) - 1U) : (uint16_t)length;
    (void)BSP_CONSOLE_Write((const uint8_t *)line, send_length);
  }
  return length;
}

#define printf eth_printf

static void eth_log_link_down(uint8_t phy)
{
  uint8_t version = 0U;

  if (BSP_W5500_RegReadChecked(BSP_W5500_VERSIONR_ADDR, &version) == 0U)
  {
    printf("[ETH] PHY=0x%02X; VERSIONR SPI read failed\r\n", (unsigned int)phy);
  }
  else
  {
    printf("[ETH] PHY link down: PHYCFGR=0x%02X VERSIONR=0x%02X\r\n",
           (unsigned int)phy, (unsigned int)version);
  }
}

/* Only the Ethernet task accesses SPI4. A disconnected cable is not a
 * failed SPI check. Check HAL status even for expected zero IP octets. */
static uint32_t g_eth_last_spi_check;

static uint8_t eth_check_spi_led(void)
{
  uint8_t value;
  uint8_t i;
  uint8_t ok = BSP_W5500_RegReadChecked(BSP_W5500_VERSIONR_ADDR, &value) &&
               (value == BSP_W5500_EXPECT_VERSION);

  for (i = 0U; ok && i < 4U; ++i)
  {
    ok = BSP_W5500_RegReadChecked((uint16_t)(BSP_W5500_SIPR + i), &value) &&
         (value == g_eth_netinfo.ip[i]);
  }
  LED_BLINK_SetInterval(ok ? APP_ETH_LED_FAST_MS : APP_ETH_LED_SLOW_MS);
  g_eth_last_spi_check = HAL_GetTick();
  return ok;
}

static void eth_poll_spi_led(void)
{
  if ((uint32_t)(HAL_GetTick() - g_eth_last_spi_check) >= APP_ETH_SPI_CHECK_MS)
  {
    (void)eth_check_spi_led();
  }
}

static uint8_t eth_init(void)
{
  uint32_t guard = 0U;
  uint8_t version;
  uint8_t phy = 0U;

  version = BSP_W5500_Init();
  if (version != BSP_W5500_EXPECT_VERSION)
  {
    printf("[ETH] W5500 init failed: VERSIONR=0x%02X\r\n",
           (unsigned int)version);
    return 0U;
  }

  net_init_identity();
  net_load();
  BSP_W5500_SetNetInfo(&g_eth_netinfo);
  if (!eth_check_spi_led())
  {
    printf("[ETH] W5500 SPI register readback failed\r\n");
    return 0U;
  }

  /* Only repair Flash once, after the initial SPI check passes. */
  g_network_backup_degraded=(network_mirror_repair((const NetworkRecord *)NET_SLOT_A,(const NetworkRecord *)NET_SLOT_B,net_write_slot,0)==NETWORK_MIRROR_COMPLETE) ? 0U : 1U;
  printf("[ETH] W5500 SPI OK: VERSIONR=0x%02X SIPR verified FW=%s\r\n",
         (unsigned int)version, APP_FIRMWARE_VERSION);
  printf("[ETH] IP=%u.%u.%u.%u:%u (Modbus TCP)\r\n",
         (unsigned int)g_eth_netinfo.ip[0], (unsigned int)g_eth_netinfo.ip[1],
         (unsigned int)g_eth_netinfo.ip[2], (unsigned int)g_eth_netinfo.ip[3],
         (unsigned int)g_eth_port);

  for (;;)
  {
    if ((BSP_W5500_RegReadChecked(BSP_W5500_PHYCFGR, &phy) != 0U) &&
        ((phy & BSP_W5500_PHYCFGR_LNK) != 0U))
    {
      break;
    }
    /* WiFi can already have DHCP while waiting for the RJ45 cable. */
    WifiLink_Poll();
    eth_poll_spi_led();
    if (++guard >= APP_ETH_LINK_GUARD)
    {
      if (BSP_W5500_RegReadChecked(BSP_W5500_PHYCFGR, &phy) == 0U)
      {
        printf("[ETH] PHY SPI read failed; check SPI4 and W5500 power\r\n");
        g_eth_spi_read_failed = 1U;
      }
      else
      {
        eth_log_link_down(phy);
      }
      g_eth_initialized = 1U;
      return 1U;
    }
    vTaskDelay(pdMS_TO_TICKS(10U));
  }
  printf("[ETH] PHY link up: PHYCFGR=0x%02X\r\n", (unsigned int)phy);
  g_eth_link_state = 1U;
  g_eth_initialized = 1U;
  return 1U;
}

static void eth_reset_stream(void)
{
  g_eth_rx_length = 0U;
  g_eth_rx_offset = 0U;
  g_eth_tx_pending = 0U;
}

static void eth_close_client(void)
{
  g_eth_client_connected = 0U;
  eth_reset_stream();
  /* Do not accept a leftover ESTABLISHED session if CLOSE failed. */
  g_eth_close_pending = 1U;
  BSP_W5500_SocketClose(0U);
}

uint16_t AppTask_HandleTcpAdu(const uint8_t *request, uint16_t length,
                              uint8_t *reply, uint16_t capacity)
{
  if (length < 8U || capacity < MODBUS_TCP_MAX_ADU_SIZE) return 0U;
  if (request[7] == 0x42U)
    return g_eth_initialized ? net_handle_tcp(request, length, reply) : 0U;
#if BOARD_V2_ENABLE_CELLULAR
  if (request[7] == 0x43U && !g_network_reset_pending)
    return Cell_HandleSettings(request, length, reply);
#endif
  return MODBUS_TCP_HandleAdu(request, length, reply, capacity);
}

/* Consume in order. While SEND is pending, leave the remaining ADUs in place.
 * Only a split tail needs a copy before the next receive. */
static uint8_t eth_process_stream(void)
{
  while (g_eth_rx_offset < g_eth_rx_length)
  {
    const uint8_t *frame = g_eth_rx_buf + g_eth_rx_offset;
    uint16_t available = (uint16_t)(g_eth_rx_length - g_eth_rx_offset);
    uint16_t adu_length, reply_length;
    ModbusTcpParseResult result = MODBUS_TCP_PeekAduLength(frame, available, &adu_length);
    if (result == MODBUS_TCP_INVALID_ADU)
    {
      printf("[ETH] invalid Modbus TCP MBAP, closing client\r\n");
      return 0U;
    }
    if (result == MODBUS_TCP_NEED_MORE)
    {
      if (g_eth_rx_offset)
      {
        /* Time spent waiting for the previous reply is not an RX stall. */
        memmove(g_eth_rx_buf, frame, available);
        g_eth_last_rx = HAL_GetTick();
      }
      g_eth_rx_offset = 0U;
      g_eth_rx_length = available;
      return 1U;
    }

    reply_length = AppTask_HandleTcpAdu(frame, adu_length, g_eth_tx_buf, sizeof(g_eth_tx_buf));
    g_eth_rx_offset = (uint16_t)(g_eth_rx_offset + adu_length);
    if (reply_length == 0U) continue;
    if (!BSP_W5500_SocketSendBegin(0U, g_eth_tx_buf, reply_length))
    {
      printf("[ETH] TX %u bytes failed\r\n", (unsigned)reply_length);
      return 0U;
    }
    g_eth_tx_start = HAL_GetTick();
    g_eth_tx_pending = 1U;
    return 1U;
  }
  eth_reset_stream();
  return 1U;
}

static uint8_t eth_service_client(void)
{
  uint8_t irq;
  uint16_t rx_size, space;
  /* SocketIrq clears all bits, including SEND_OK. Poll the send first. */
  if (g_eth_tx_pending)
  {
    uint8_t result = BSP_W5500_SocketSendPoll(0U);
    if (result == 0U && (uint32_t)(HAL_GetTick() - g_eth_tx_start) < APP_ETH_TX_LIMIT_MS)
      return 1U;
    if (result != 1U)
    {
      printf("[ETH] TCP send failed or timed out\r\n");
      return 0U;
    }
    g_eth_tx_pending = 0U;
  }

  irq = BSP_W5500_SocketIrq(0U);
  if (irq & (BSP_W5500_IR_DISCON | BSP_W5500_IR_TIMEOUT)) return 0U;
  if (!g_eth_client_connected || (irq & BSP_W5500_IR_CON))
  {
    g_eth_client_connected = 1U;
    eth_reset_stream();
    printf("[ETH] Modbus TCP client connected\r\n");
  }

  if (g_eth_rx_offset)
  {
    /* Never re-execute a write while its reply is being acknowledged. */
    if (!eth_process_stream()) return 0U;
    if (g_eth_tx_pending) return 1U;
  }
  if (g_eth_rx_length && (uint32_t)(HAL_GetTick() - g_eth_last_rx) >= APP_ETH_PARTIAL_MS)
  {
    printf("[ETH] incomplete Modbus TCP frame timed out\r\n");
    return 0U;
  }

  rx_size = BSP_W5500_SocketRxSize(0U);
  if (!rx_size) return 1U;  /* No idle timeout for a clean stream. */
  space = (uint16_t)(sizeof(g_eth_rx_buf) - g_eth_rx_length);
  if (!space) return 0U;
  if (rx_size > space) rx_size = space;
  if (BSP_W5500_SocketRecv(0U, g_eth_rx_buf + g_eth_rx_length, rx_size) != rx_size)
    return 0U;
  g_eth_rx_length = (uint16_t)(g_eth_rx_length + rx_size);
  g_eth_last_rx = HAL_GetTick();
  return eth_process_stream();
}

static void eth_process(void)
{
  uint8_t sock_state;
  uint8_t link_state;
  uint8_t phy;

  if (g_eth_initialized == 0U)
  {
    return;
  }

  if (BSP_W5500_RegReadChecked(BSP_W5500_PHYCFGR, &phy) == 0U)
  {
    if (g_eth_spi_read_failed == 0U)
    {
      printf("[ETH] PHY SPI read failed; check SPI4 and W5500 power\r\n");
      g_eth_spi_read_failed = 1U;
    }
    return;
  }
  g_eth_spi_read_failed = 0U;
  link_state = ((phy & BSP_W5500_PHYCFGR_LNK) != 0U) ? 1U : 0U;
  if (link_state != g_eth_link_state)
  {
    g_eth_link_state = link_state;
    if (link_state != 0U)
    {
      printf("[ETH] PHY link up: PHYCFGR=0x%02X\r\n", (unsigned int)phy);
    }
    else
    {
      eth_close_client();
      memset(&g_udp_reply, 0, sizeof(g_udp_reply));
      BSP_W5500_SocketClose(1U);
      eth_log_link_down(phy);
    }
  }
  if (link_state == 0U)
  {
    return;
  }

  net_process_udp();

  if (!BSP_W5500_SocketStatusChecked(0U, &sock_state)) return;
  if (g_eth_close_pending && sock_state != BSP_W5500_SOCK_CLOSED)
  {
    BSP_W5500_SocketClose(0U);
    return;
  }

  switch (sock_state)
  {
    case BSP_W5500_SOCK_CLOSED:
      g_eth_close_pending = 0U;
      g_eth_client_connected = 0U;
      eth_reset_stream();
      if (BSP_W5500_SocketOpen(0U, BSP_W5500_SN_MR_TCP,
                               g_eth_port) == 0U)
      {
        return;
      }
      if (BSP_W5500_SocketListen(0U) == 0U)
      {
        eth_close_client();
        return;
      }
      printf("[ETH] TCP server listening: %u.%u.%u.%u:%u\r\n",
             (unsigned int)g_eth_netinfo.ip[0], (unsigned int)g_eth_netinfo.ip[1],
             (unsigned int)g_eth_netinfo.ip[2], (unsigned int)g_eth_netinfo.ip[3],
             (unsigned int)g_eth_port);
      break;

    case BSP_W5500_SOCK_LISTEN:
    case BSP_W5500_SOCK_SYNRECV: /* Handshake in progress. Do not close the socket. */
      g_eth_client_connected = 0U;
      eth_reset_stream();
      break;

    case BSP_W5500_SOCK_ESTABLISHED:
      if (!eth_service_client()) eth_close_client();
      break;

    case BSP_W5500_SOCK_CLOSE_WAIT:
    default:
      eth_close_client();
      break;
  }
}

void AppTask_Eth(void *argument)
{
  (void)argument;

  WifiLink_Init();
  /* Allow a late W5500 power-up. Keep servicing WiFi between attempts.
   * Once initialized, diagnostics are read-only and never reset a socket. */
  while (eth_init() == 0U)
  {
    uint32_t failed_at = HAL_GetTick();
    LED_BLINK_SetInterval(APP_ETH_LED_SLOW_MS);
    do
    {
      WifiLink_Poll();
      vTaskDelay(pdMS_TO_TICKS(10U));
    } while ((uint32_t)(HAL_GetTick() - failed_at) < APP_ETH_SPI_CHECK_MS);
  }

  for (;;)
  {
    WifiLink_Poll();
    eth_poll_spi_led();
    eth_process();
    if (g_network_reset_pending && (uint32_t)(HAL_GetTick()-g_network_reset_tick)>=300U &&
        (!udp_reply_busy(&g_udp_reply) || (uint32_t)(HAL_GetTick()-g_network_reset_tick)>=5000U))
      NVIC_SystemReset();
    /* Poll faster only during a transaction or a burst of requests. */
    if (g_eth_client_connected &&
        (g_eth_tx_pending || (uint32_t)(HAL_GetTick() - g_eth_last_rx) < 50U))
      vTaskDelay(pdMS_TO_TICKS(2U));
    else
      vTaskDelay(pdMS_TO_TICKS(10U));
  }
}
