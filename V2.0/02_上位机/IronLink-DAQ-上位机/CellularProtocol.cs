using System.Buffers.Binary;

namespace IndustrialFieldDataAcquisitionTerminal;

internal readonly record struct CellularSettings(ushort Mode, ushort Port, ushort Interval)
{
    public byte[] Encode()
    {
        if (Mode > 2 || Port == 0 || Interval is < 1 or > 3600)
            throw new ArgumentException("协议、端口或上传周期超出范围。");
        var data = new byte[8];
        BinaryPrimitives.WriteUInt16BigEndian(data, 0x4C01);
        BinaryPrimitives.WriteUInt16BigEndian(data.AsSpan(2), Mode);
        BinaryPrimitives.WriteUInt16BigEndian(data.AsSpan(4), Port);
        BinaryPrimitives.WriteUInt16BigEndian(data.AsSpan(6), Interval);
        return data;
    }
}

internal sealed record CellularReport(ushort[] Words)
{
    public CellularSettings Settings => new(Words[13], Words[14], Words[15]);
    public bool Has(int flag) => (Words[2] & flag) != 0;
    private static string Name(ushort value, params string[] labels) =>
        value < labels.Length ? labels[value] : $"未知 ({value})";
    public string Stage => Name(Words[1], "启动中", "探测模块", "开机中", "检查 SIM 卡",
        "网络注册中", "激活数据网络", "数据网络就绪", "连接服务器", "服务器已连接", "等待重试");
    public string Sim => Name(Words[3], "未确认", "已就绪", "未就绪或未插卡", "需要 PIN", "需要 PUK");
    public string Network => Words[4] switch
    {
        0 => "未注册", 1 => "已注册（本地）", 2 => "搜索网络", 3 => "注册被拒",
        5 => "已注册（漫游）", 99 => "未确认", _ => $"注册状态 {Words[4]}"
    };
    public string Signal => Words[5] <= 31 ? $"CSQ {Words[5]} / 31" : "未知";
    public string Server => !Has(32) ? "未设置地址，暂停上传" :
        Settings.Mode == 0 ? "仅监测" : Has(16) ? "已连接" : "未连接";
    public string Counts => $"已发送 {((uint)Words[9] << 16) | Words[10]} 批    查询 {Words[11]} 次    重试 {Words[8]} 次    串口错误 {Words[12]} 次";
    public string Diagnostic => Name(Words[6], "无异常", "模块未响应 AT", "未检测到可用 SIM 卡",
        "请先解除 SIM 卡锁定", "等待注册", "网络拒绝注册", "数据网络不可用", "未设置服务器地址",
        "TCP 连接失败", "MQTT 握手或心跳失败", "发送失败", "服务器连接已断开", "串口异常", "AT 指令异常")
        + (Words[7] == 0 ? "" : $"（模块代码 {Words[7]}）");

    public static CellularReport Decode(ushort[] words)
    {
        if (words.Length != 16 || words[0] != 0x4C01 || words[13] > 2 ||
            words[14] == 0 || words[15] is < 1 or > 3600)
            throw new InvalidDataException("未识别到 V2.0.1 及以上版本的 4G 状态。");
        return new CellularReport(words);
    }
}

internal static class CellularProtocol
{
    public static CellularReport Exchange(ModbusTcpClient client, CellularSettings? change)
    {
        if (change is { } cfg)
        {
            var response = client.TransactCustom(0x43, 1, cfg.Encode(), 4, 15000);
            if (response[3] != 0)
                throw new InvalidOperationException(response[3] == 1 ? "板卡保存失败，保留原配置。" : "板卡拒绝了配置。");
        }
        var report = CellularReport.Decode(client.ReadHoldingRegisters(0x0290, 16));
        if (change.HasValue && (change.Value != report.Settings || !report.Has(64)))
            throw new InvalidOperationException("配置回读不一致，请重新读取板卡。");
        return report;
    }
}
