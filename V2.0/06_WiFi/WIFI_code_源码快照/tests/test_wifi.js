'use strict'
// In-memory fixture; TCP tests bind only to the IPv4 loopback interface.
const assert = require('node:assert/strict')
const crypto = require('node:crypto')
const net = require('node:net')
const {Board,Stream}=require('../miniprogram/protocol')
const {connect}=require('../tools/ironlink')
const key='0123456789abcdef'.repeat(2)
const nonce=Array.from({length:16},(_,i)=>i)
const u16=v=>[v>>8&255,v&255]
const word=(a,i)=>256*a[i]+a[i+1]
const frame=(p,pdu)=>[...p.slice(0,2),0,0,...u16(pdu.length+1),1,...pdu]
function mac(dir,b) {
  return Array.from(crypto.createHmac('sha256',key).update(Buffer.from([dir,...nonce,...b])).digest())
}
function simulator(opts={}) {
  let challenged=false
  let writes=0
  const regs={1:0x81,2:0x33,4:2,5:5,7:0x200,10:63,18:65535,19:0x8000,20:2,21:32767,
    26:4123,27:19999,119:0x10f,123:12345,0x308:2,0x309:3,0x30a:2,0x30b:7,0x90:0x7e7d,0x91:520,...opts.regs}
  function reply(packet){
    const p=Array.from(new Uint8Array(packet))
    assert.equal(word(p,4)+6,p.length)
    assert.deepEqual(p.slice(2,4),[0,0])
    assert.equal(p[6],1)
    if(p[7]===3){
      const base=word(p,8),count=word(p,10)
      const values=Array.from({length:count},(_,i)=>regs[base+i]||0)
      if(opts.changed&&base===0x308)regs[0x30f]=123
      return frame(p,[3,count*2,...values.flatMap(u16)])
    }
    assert.equal(p[7],68)
    if(p[8]===0){challenged=true;return frame(p,[68,0,...nonce])}
    assert(challenged)
    challenged=false
    if(!Buffer.from(mac(0,p.slice(0,-32))).equals(Buffer.from(p.slice(-32))))return frame(p,[0xc4,3])
    const inner=p.slice(9,-32)
    assert([[65,9],[65,10],[6,0,5,126,125]].some(a=>a.toString()===inner.toString()))
    writes++
    let ack=inner.length===5?inner:[...inner,0]
    if(opts.denied)ack=[0xc1,6]
    const out=frame(p,[68,1,...ack,...Array(32).fill(0)]).slice(0,-32)
    const tag=mac(1,out)
    if(opts.damage)tag[31]^=1
    return [...out,...tag]
  }
  return {reply,writes:()=>writes}
}

async function run(){
  const {reply,writes}=simulator()
  const board=new Board(reply)
  const s=await board.sample(2)
  assert.deepEqual(s.rf_raw,[-1,-32768,2,32767])
  assert.deepEqual(s.current_mA,[4.123,19.999])
  assert.deepEqual(s.sensor.values,[0x7e7d,520])
  assert.equal(s.run,1)
  assert.equal(s.mode,15)
  assert.equal(s.output_mA,12.345)
  const bad=await new Board(simulator({regs:{10:0,0x30b:3}}).reply).sample(2)
  assert.deepEqual(bad.current_mA,[null,null])
  assert.deepEqual(bad.rf_raw,[null,null,null,null])
  assert.deepEqual(bad.sensor.values,[])
  assert.deepEqual((await new Board(simulator({changed:true}).reply).sample(2)).sensor.values,[])
  await assert.rejects(board.sample(33),/采集项/)
  await assert.rejects(new Board(simulator({regs:{7:0}}).reply).sample(),/V2/)
  await assert.rejects(board.control('start','f'.repeat(32)),/密钥/)
  assert.equal(writes(),0)
  await Promise.all([board.control('start',key),board.sample(),board.control('stop',key),board.control('command',key,0x7e7d)])
  assert.equal(writes(),3)
  await assert.rejects(board.control('command',key,65536),/参数/)
  assert.equal(writes(),3)
  const tamper=simulator({damage:true})
  await assert.rejects(new Board(tamper.reply).control('stop',key),/验签/)
  assert.equal(tamper.writes(),1)
  await assert.rejects(new Board(simulator({denied:true}).reply).control('start',key),/无可用/)
  await assert.rejects(new Board(p=>{const a=reply(p);a[1]^=1;return a}).sample(),/事务号/)
  await assert.rejects(new Board(p=>frame(Array.from(new Uint8Array(p)),[0x83,11])).sample(),/无应答/)
  const stream=new Stream(),one=frame([2,1],[3,2,0,1])
  assert.deepEqual(stream.push(one.slice(0,5)),[])
  assert.deepEqual(stream.push([...one.slice(5),...one]),[one,one])
  assert.throws(()=>stream.push([0,1,0,0,0,255]),/报头/)
  console.log('PASS signed commands, reply tamper, bad key, invalid samples, RS485, TCP fragments, TID')
  if(process.argv[2]){
    for(const action of ['start','stop','command']){
      const test=new Board(packet=>{
        const ans=reply(packet)
        const p=Buffer.from(packet)
        if(p[7]===68&&p[8]===1){
          require('node:child_process').execFileSync(process.argv[2],[p.toString('hex'),Buffer.from(ans).toString('hex')],{timeout:5000})
        }
        return ans
      })
      await test.control(action,key,0x7e7d)
    }
    console.log('PASS WeChat requests vs C session + Windows HMAC, expiry, replay, unsigned writes')
  }
  // Simulate WeChat socket callbacks, including close and a stale close on the old socket.
  let page, socket, lastIP
  global.Page=api=>{page=api}
  global.wx={
    getStorageSync:()=>'', setStorageSync:(k,v)=>{lastIP=v}, showModal:opts=>opts.success({confirm:true}),
    createTCPSocket:()=>{
      const events={}
      socket={
        onConnect:f=>{events.connect=f},onError:f=>{events.error=f},onClose:f=>{events.close=f},
        onMessage:f=>{events.message=f},connect:()=>events.connect(),close:()=>events.close(),
        write:packet=>{
          const data=new Uint8Array(reply(packet))
          events.message({message:data.slice(0,4).buffer})
          events.message({message:data.slice(4).buffer})
        }
      }
      return socket
    }
  }
  require('../miniprogram/pages/home/index.js')
  page.setData=p=>Object.assign(page.data,p)
  try {
    page.onLoad()
    page.ipInput({detail:{value:'127.0.0.1'}})
    page.sensorChange({detail:{value:2}})
    page.toggle()
    await page.board.queue
    await new Promise(r=>setImmediate(r))
    assert.equal(lastIP,'127.0.0.1')
    assert.equal(page.data.valid,true)
    assert.equal(page.data.sensor.values[0].value,0x7e7d)
    assert.equal(page.data.values[0].v,'4.123 mA')
    page.keyInput({detail:{value:key}})
    page.send({currentTarget:{dataset:{action:'stop'}}})
    await page.board.queue
    await new Promise(r=>setImmediate(r))
    assert.match(page.data.notice,/主控已应答/)
    const old=socket
    socket.close()
    assert(!page.data.connected && !page.data.valid)
    page.toggle()
    old.close()
    await page.board.queue
    await new Promise(r=>setImmediate(r))
    assert(page.data.valid)
  }finally{page.onHide()}
  assert(!page.data.connected&& !page.data.valid)
  console.log('PASS mini program page, preview values, confirmation, closing and new socket ownership')
  let cut=false
  const server=net.createServer(sock=>{
    const rx=new Stream()
    sock.on('data',data=>{
      for(const packet of rx.push(data)){
        if(cut){sock.destroy();return}
        const ans=Buffer.from(reply(packet))
        sock.write(ans.subarray(0,4))
        setTimeout(()=>sock.write(ans.subarray(4)),2)
      }
    })
  })
  await new Promise(r=>server.listen(0,'127.0.0.1',r))
  const client=()=>connect('127.0.0.1',server.address().port)
  try {
    const a=await client()
    try {
      assert.deepEqual(await a.board.sample(2),s)
      await a.board.control('stop',key)
      cut=true
      await assert.rejects(a.board.sample())
    } finally {a.close()}
    cut=false
    const b=await client()
    try {assert.deepEqual(await b.board.sample(2),s)}finally{b.close()}
  }finally{server.close()}
  console.log('PASS localhost TCP read, control, abrupt disconnect, reconnect')
}
run().catch(e=>{console.error(e);process.exitCode=1})
