'use strict'
// Node.js client for the LAN gateway. No dependencies. No automatic writes.
const net = require('node:net')
const fs = require('node:fs')
const path = require('node:path')
const {Board, Stream} = require('../miniprogram/protocol')

function localKey() {
  const header=fs.readFileSync(path.join(__dirname,'../main/control.local.h'),'utf8')
  const m=header.match(/^\s*#define\s+IRONLINK_KEY\s+"([0-9a-f]{32})"/m)
  if(!m)throw Error('请检查 main/control.local.h 的 IRONLINK_KEY')
  return m[1]
}
function connect(ip,port=5000) {
  return new Promise((resolve,reject)=>{
    const sock=net.createConnection({host:ip,port})
    const stream=new Stream()
    let pending=null
    let timeout=setTimeout(()=>closed(Error('连接超时')),5000)
    let closedError=null
    function closed(err) {
      if(closedError) return
      closedError=err
      clearTimeout(timeout)
      sock.destroy()
      reject(err)
      if(pending)pending.reject(err)
      pending=null
    }
    sock.on('error',closed)
    sock.on('close',()=>closed(Error('连接已断开')))
    sock.on('data',buf=>{
      try{
        for(const adu of stream.push(buf)) {
          if(!pending)throw Error('收到非预期响应')
          clearTimeout(timeout)
          pending.resolve(adu)
          pending=null
        }
      }catch(e){closed(e)}
    })
    sock.on('connect',()=>{
      clearTimeout(timeout)
      sock.setNoDelay(true)
      const board=new Board(buffer=>new Promise((ok,fail)=>{
        if(closedError)return fail(closedError)
        if(pending)return fail(Error('请求冲突'))
        pending={resolve:ok,reject:fail}
        timeout=setTimeout(()=>closed(Error('响应超时，请核实设备状态')),3000)
        sock.write(Buffer.from(buffer))
      }))
      resolve({board,close:()=>closed(Error('已关闭'))})
    })
  })
}
async function main(args) {
  const [ip,action='read',arg]=args
  const sensor=action==='sensor' && args.length===3 && /^\d{1,2}$/.test(arg) && +arg>=1 && +arg<=32
  const read=action==='read'||action==='watch'
  const control=(['start','stop'].includes(action)&&args.length===3)||
    (action==='command'&&args.length===4&&/^\d{1,5}$/.test(arg)&&Number(arg)<=65535)
  if(!net.isIPv4(ip)||!(sensor|| (read?args.length<=2:control&&args[args.length-1]==='--confirm')))
    throw Error('用法：node tools/ironlink.js IP [read | watch | sensor 1到32 | start --confirm | stop --confirm | command 0到65535 --confirm]')
  const session=await connect(ip)
  try {
    const board=session.board
    let sample=await board.sample(sensor?Number(arg):0)
    if(!read&&!sensor) {
      await board.control(action,localKey(),Number(arg))
      console.log('主控已应答，以下为回读状态')
      await new Promise(r=>setTimeout(r,150))
      sample=await board.sample()
    }
    console.log(JSON.stringify(sample))
    while(action==='watch') {
      await new Promise(r=>setTimeout(r,500))
      console.log(JSON.stringify(await board.sample()))
    }
  } finally {session.close()}
}
if(require.main===module)main(process.argv.slice(2)).catch(e=>{
  console.error(e.message)
  process.exitCode=1
})
module.exports={connect}
