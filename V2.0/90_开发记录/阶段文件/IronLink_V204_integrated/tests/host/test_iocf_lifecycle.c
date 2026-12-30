/* Load flash-format records from RAM. No hardware or absolute flash accesses. */
#include <assert.h>
#include <stdio.h>
#include "io_logic_protocol.h"
#include "../../Services/Src/io_config_storage.c"

static unsigned stops, unlocks;

void IO_LOGIC_ENGINE_Stop(void)
{
  assert(!IO_CONFIG_IsRunning());
  ++stops;
}
int HAL_FLASH_Unlock(void)
{
  ++unlocks;
  assert(!IO_CONFIG_IsRunning());
  return 1; /* Force the erase failure path. */
}
void HAL_FLASH_Lock(void) { assert(0); }
int HAL_FLASHEx_Erase(FLASH_EraseInitTypeDef *e, uint32_t *err)
{
  (void)e; (void)err; assert(0); return 1;
}
int HAL_FLASH_Program(uint32_t mode, uint32_t addr, uint32_t data)
{
  (void)mode; (void)addr; (void)data; assert(0); return 1;
}

static uint8_t control(uint8_t op)
{
  uint8_t reply[4];
  assert(IO_LOGIC_PROTOCOL_Handle(1,&op,1,reply,sizeof reply)==4);
  assert(reply[0]==1 && reply[1]==0x41 && reply[2]==op);
  return reply[3];
}

int main(void)
{
  uint8_t image[128]={0}, response[32];
  const uint32_t length=IO_CONFIG_BODY_OFFSET+1;
  uint32_t n;
  io_config_write_u32(image, IO_CONFIG_MAGIC);
  image[5]=IO_CONFIG_FORMAT_VERSION;
  image[7]=IO_CONFIG_HEADER_LENGTH;
  image[11]=1;
  image[13]=10;
  image[19]=1;
  image[IO_CONFIG_BODY_OFFSET]=0xff;
  io_config_write_u32(image+20, IO_CONFIG_Crc32(image+IO_CONFIG_BODY_OFFSET,1));
  io_config_write_u32(image+28, IO_CONFIG_Crc32(image,28));
  io_config_write_u32(image+io_config_marker_offset(length),IO_CONFIG_VALID_MARKER);
  assert(io_config_load_slot(image,1,0));
  assert(stops==0);
  assert(control(9)==0 && IO_CONFIG_IsRunning());
  assert(control(10)==0 && !IO_CONFIG_IsRunning() && stops==1);
  assert(IO_CONFIG_Begin(2,2,length,IO_CONFIG_Crc32(image,length))==0);
  assert(!IO_CONFIG_IsRunning());
  assert(IO_CONFIG_WriteChunk(2,0,image,8)==0);
  assert(IO_CONFIG_Verify(2,NULL,NULL)==IO_CONFIG_STATUS_CRC);
  assert(IO_CONFIG_Abort(2)==0 && !IO_CONFIG_IsRunning());
  assert(control(9)==0);
  assert(IO_CONFIG_Begin(3,2,length,IO_CONFIG_Crc32(image,length))==0);
  assert(IO_CONFIG_WriteChunk(3,0,image,(uint8_t)length)==0);
  assert(IO_CONFIG_Verify(3,NULL,NULL)==0 && IO_CONFIG_IsRunning());
  assert(IO_CONFIG_Abort(3)==0 && IO_CONFIG_IsRunning());
  /* A failed replacement must leave the active image and VM untouched. */
  image[28]^=1;
  assert(!io_config_load_slot(image,2,1));
  assert(IO_CONFIG_IsRunning() && stops==1);
  assert(IO_CONFIG_GetActiveImage(&n)[28]!=image[28] && n==length);
  image[28]^=1;
  assert(io_config_load_slot(image,2,1));
  assert(!IO_CONFIG_IsRunning() && stops==2);
  /* A valid replacement with a reused generation still restarts cleanly. */
  assert(control(9)==0);
  assert(control(8)==IO_CONFIG_STATUS_FLASH);
  assert(unlocks==1 && stops==3 && !IO_CONFIG_IsRunning());
  uint8_t info[]={1};
  assert(!IO_LOGIC_PROTOCOL_Handle(1,info,1,response,25));
  assert(IO_LOGIC_PROTOCOL_Handle(1,info,1,response,26)==26);
  uint8_t read[]={6,0,0,0,IO_CONFIG_BODY_OFFSET,1};
  assert(IO_LOGIC_PROTOCOL_Handle(1,read,sizeof read,response,sizeof response)==10);
  assert(response[9]==0xff);
  ++read[4];
  assert(IO_LOGIC_PROTOCOL_Handle(1,read,sizeof read,response,sizeof response)==4);
  assert(response[3]==IO_CONFIG_STATUS_OFFSET);
  puts("PASS IOCF: STOP, partial/aborted download, slot validation, replacement, failed CLEAR");
  return 0;
}
