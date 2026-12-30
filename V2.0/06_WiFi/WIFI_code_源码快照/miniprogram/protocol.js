// CommonJS, shared by WeChat and the desktop CLI. One transaction at a time.
const sha = require('./vendor/sha256.js')
function word(bytes,i) { return bytes[i]*256+bytes[i+1] }
function u16(v) { return [(v>>8)&255, v&255] }
function frame(tid,pdu) {
  return [...u16(tid),0,0,...u16(1+pdu.length),1,...pdu]
}
function fail(s){throw new Error(s)}
function check(p) {
  if(p.length<8 || word(p,2)!==0 || word(p,4)+6!==p.length || p[6]!==1) fail('响应帧无效')
  const pd=p.slice(7)
  if(pd[0]&128) {
    const errors={1:'指令未开放',2:'地址无效',3:'密钥不匹配或签名已过期',4:'主控处理失败',6:'无可用控制程序或正在下载',11:'主控无应答，请检查串口和固件'}
    fail(errors[pd[1]] || '板卡异常 '+pd[1])
  }
  return pd
}
function tag(key,dir,nonce,signed) {
  return sha.hmac.array(key,[dir,...nonce,...signed])
}
class Board {
  constructor(exchange) {
    this.exchange=exchange
    this.tid=0
    this.queue=Promise.resolve()
  }
  ordered(fn) {
    const job=this.queue.then(fn)
    this.queue=job.catch(()=>{})
    return job
  }
  async raw(f) {
    const resp=Array.from(await this.exchange(new Uint8Array(f).buffer))
    if(word(f,0)!==word(resp,0)) fail('事务号不匹配')
    const pdu=check(resp)
    if(pdu[0]!==f[7]) fail('功能码不匹配')
    return resp
  }
  async readBlock(base,count) {
    const resp=await this.raw(frame(++this.tid,[3,...u16(base),...u16(count)]))
    if(resp[8]!==count*2 || resp.length!==9+count*2) fail('寄存器数量不匹配')
    return Array.from({length:count},(_,i)=>word(resp,9+2*i))
  }
  // 1-based item number in the active RS485 table. Read only the selected row.
  async readSensor(item) {
    const idx=item-1, addr=0x300+idx*8
    if(!Number.isInteger(idx)||idx<0||idx>=32) fail('采集项序号应为 1 至 32')
    const meta=await this.readBlock(addr,8)
    const sensor={item,slave:meta[0],fc:meta[1],errors:meta[4]*65536+meta[5],values:[]}
    if(!(meta[3]&1)) return {...sensor,status:'未配置'}
    if(!(meta[3]&2)) return {...sensor,status:'已禁用'}
    if(!(meta[3]&4)) return {...sensor,status:'最近一次未成功'}
    if(meta[2]<1||meta[2]>16) return {...sensor,status:'寄存器数量异常'}
    const values=await this.readBlock(0x80+idx*16,meta[2])
    const after=await this.readBlock(addr,8)
    if(after.some((v,i)=>v!==meta[i]))return {...sensor,status:'采集项更新中'}
    return {...sensor,status:'最近一次成功',values}
  }
  sample(item=0) {
    return this.ordered(async()=>{
      const io=await this.readBlock(0,12)
      if(io[7]!==0x0200) fail('请确认已下载 V2 无线版固件')
      const ai=await this.readBlock(0x10,12)
      const run=await this.readBlock(0x77,5)
      const volts=ai.slice(2,6).map((code,i)=>(io[10]&(4<<i))?((code<<16)>>16):null)
      const sensor=item?await this.readSensor(item):null
      return {sensor,di:io[1],outputs:io[2],remote:io[5],rs485:io[4],run:run[0]>>8,
        mode:run[0]&15,flags:run[2],output_mA:run[4]/1000,
        current_mA:[0,1].map(i=>(io[10]&(1<<i))?ai[10+i]/1000:null),rf_raw:volts}
    })
  }
  control(action,key,value) {
    return this.ordered(async()=>{
      if(!/^[a-f0-9]{32}$/.test(key)) fail('请输入控制密钥，32 位小写十六进制')
      let inner
      if(action==='start') inner=[65,9]
      else if(action==='stop') inner=[65,10]
      else if(action==='command' && Number.isInteger(value) && value>=0 && value<=65535) inner=[6,0,5,...u16(value)]
      else fail('控制参数无效')
      const chal=await this.raw(frame(++this.tid,[68,0]))
      if(chal.length!==25 || chal[8]!==0) fail('设备未提供有效挑战码')
      const nonce=chal.slice(9)
      const request=frame(++this.tid,[68,1,...inner,...Array(32).fill(0)]).slice(0,-32)
      const reply=await this.raw([...request,...tag(key,0,nonce,request)])
      if(reply.length<43 || reply[8]!==1) fail('控制回执不完整，请核实状态')
      const expect=tag(key,1,nonce,reply.slice(0,-32))
      if(expect.some((b,i)=>b!==reply[reply.length-32+i])) fail('控制回执验签失败，请核实状态')
      const ack=check(frame(0,reply.slice(9,-32)))
      if(inner.some((b,i)=>ack[i]!==b) ||
         (action==='command'?ack.length!==5:(ack.length!==3 || ack[2]!==0))) fail('主控拒绝指令')
      return true
    })
  }
}
class Stream {
  constructor() { this.buf=[] }
  push(bytes) {
    this.buf=this.buf.concat(Array.from(bytes))
    const out=[]
    while(this.buf.length>=6) {
      const n=word(this.buf,4)
      if(word(this.buf,2)!==0 || n<2 || n>254) fail('无效的 Modbus TCP 报头')
      if(this.buf.length<n+6) break
      out.push(this.buf.splice(0,n+6))
    }
    return out
  }
}
module.exports={Board,Stream}
