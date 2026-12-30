const {Board,Stream}=require('../../protocol.js')
const initial={status:'未连接',connected:false,waiting:false,working:false,valid:false,
  sensorIndex:0,sensorList:['暂不读取',...Array.from({length:32},(_,i)=>'采集项 '+(i+1))],sensor:null,
  ip:'',updated:'',sample:{},inputs:[],outputs:[],values:[],command:'',notice:''}
function pins(word,list) {
  return list.map(([label,bit])=>({label,on:!!(word&(1<<bit))}))
}
function display(value,unit='') {
  return value===null?'—':String(value)+unit
}
Page({
  data: initial,
  onLoad() {
    this.setData({ip:wx.getStorageSync('lastIP')||''})
    this.key=''
  },
  onHide(){this.close('已暂停，返回后请重新连接')},
  onUnload(){this.close('已断开')},
  ipInput(e){this.setData({ip:e.detail.value.trim()})},
  sensorChange(e){this.setData({sensorIndex:Number(e.detail.value),sensor:null})},
  keyInput(e){this.key=e.detail.value.trim().toLowerCase()},
  commandInput(e){this.setData({command:e.detail.value})},
  close(message='已断开') {
    clearTimeout(this.timer)
    clearTimeout(this.timeout)
    const socket=this.socket
    this.socket=null
    this.board=null
    if(socket) {try{socket.close()}catch(_){} }
    if(this.pending) this.pending.reject(new Error(message))
    this.pending=null
    this.setData({valid:false,waiting:false,connected:false,working:false,status:message})
  },
  toggle() {
    if(this.socket){this.close();return}
    const ip=this.data.ip
    if(!/^\d{1,3}(\.\d{1,3}){3}$/.test(ip)||ip.split('.').some(n=>Number(n)>255)){
      wx.showToast({title:'请填写板卡无线 IP',icon:'none'});return
    }
    if(!wx.createTCPSocket){ this.close('当前微信版本不支持 TCP');return }
    this.setData({status:'连接中',waiting:true,notice:''})
    let socket
    try{socket=this.socket=wx.createTCPSocket()}catch(_){this.close('无法创建 TCP 连接');return}
    const stream=new Stream()
    const stop=msg=>{if(socket===this.socket)this.close(msg)}
    this.timeout=setTimeout(()=>stop('连接超时，请检查局域网和设备 IP'),5000)
    socket.onError(()=>stop('连接失败，请检查局域网权限和 IP'))
    socket.onClose(()=>stop('连接已断开'))
    socket.onMessage(({message})=>{
      if(this.socket!==socket) return
      try {
        for(const packet of stream.push(new Uint8Array(message))){
          if(!this.pending) throw Error('收到非预期响应')
          clearTimeout(this.timeout)
          const p=this.pending; this.pending=null; p.resolve(packet)
        }
      } catch(e) {stop(e.message)}
    })
    socket.onConnect(()=>{
      if(this.socket!==socket) return
      clearTimeout(this.timeout)
      this.board=new Board(data=>new Promise((resolve,reject)=>{
        if(socket!==this.socket){reject(new Error('连接已断开'));return}
        this.pending={resolve,reject}
        this.timeout=setTimeout(()=>stop('响应超时，请核对板卡状态'),3000)
        try{socket.write(data)}catch(e){stop('发送失败')}
      }))
      this.setData({connected:true,waiting:false,status:'正在读取主控'})
      this.refresh()
    })
    try{socket.connect({address:ip,port:5000})}catch(e){stop('连接参数无效')}
  },
  async refresh(){
    clearTimeout(this.timer)
    const board=this.board
    if(!board) return
    try {
      const item=this.data.sensorIndex
      const s=await board.sample(item)
      if(board!==this.board)return
      if(!this.data.valid) wx.setStorageSync('lastIP',this.data.ip)
      const sensor=item===this.data.sensorIndex&&s.sensor?
        {...s.sensor,values:s.sensor.values.map((value,offset)=>({value,offset}))}:null
      this.setData({status:'正在采集',valid:true,sample:s,sensor,
        updated:new Date().toTimeString().slice(0,8),
        controller:['已停止','运行中','已执行完毕'][s.run]||'未知',
        inputs:pins(s.di,Array.from({length:8},(_,i)=>['X'+(i+1),i])),
        outputs:pins(s.outputs,[['R1',0],['R2',1],['T1',4],['T2',5]]),
        values:s.current_mA.map((v,i)=>({name:'电流 I'+(i+1),v:display(v,' mA')}))
          .concat(s.rf_raw.map((v,i)=>({name:'RF'+(i+1)+' 原始码',v:display(v)})))})
    }catch(e){
      if(board!==this.board)return
      this.setData({valid:false,status:e.message})
    }
    if(board===this.board)this.timer=setTimeout(()=>this.refresh(),this.data.valid?500:1500)
  },
  send(e){
    if(!this.board||this.data.working||!this.data.valid)return
    const act=e.currentTarget.dataset.action
    const key=this.key
    if(!/^[a-f0-9]{32}$/.test(key)){wx.showToast({title:'请填写控制密钥',icon:'none'});return}
    const num=this.data.command
    if(act==='command'&&(!/^\d{1,5}$/.test(num)||Number(num)>65535)){
      wx.showToast({title:'请输入 0 到 65535',icon:'none'});return
    }
    const board=this.board
    const content=act==='start'?'将运行板上已下载的程序，可能改变现场输出。':act==='stop'?
      '将停止板上 IO 程序并关闭该程序的输出。':'将命令字写入 0x0005，数值为 '+num+'。'
    wx.showModal({title:'确认发送至 '+this.data.ip,content,confirmText:'发送',success:async r=>{
      if(!r.confirm||this.board!==board||this.data.working||!this.data.valid)return
      this.setData({working:true,notice:'正在发送…'})
      try{
        await board.control(act,key,Number(num))
        if(board===this.board)this.setData({notice:'主控已应答，请核对回读状态'})
      }catch(e){if(board===this.board)this.setData({notice:e.message+'，请先核对板卡状态'})}
      finally{if(board===this.board)this.setData({working:false})}
    }})
  }
})
