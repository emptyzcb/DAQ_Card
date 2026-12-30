using System.Globalization;
using System.Text.RegularExpressions;

namespace IndustrialFieldDataAcquisitionTerminal;

// Input endpoints are raw signed AD7606 codes or unsigned 16-bit RS485 register words.
internal sealed record EngineeringChannel(string Source, string Name, string Unit, double RawLow, double RawHigh,
    double ValueLow, double ValueHigh, string Formula = "", bool Signed16 = false)
{
    public double Convert(double raw)
    {
        if (Signed16 && Source.StartsWith("RS:", StringComparison.Ordinal) && raw >= 32768 && raw <= 65535) raw -= 65536;
        if (string.IsNullOrWhiteSpace(Formula)) return ValueLow + (raw - RawLow) * ((ValueHigh - ValueLow) / (RawHigh - RawLow));
        return FormulaExpression.Evaluate(Formula, raw);
    }
    public static void Validate(IEnumerable<EngineeringChannel> items)
    {
        var keys = new HashSet<string>(StringComparer.Ordinal);
        var count = 0;
        foreach (var item in items)
        {
            if (++count > 520 || item is null || string.IsNullOrWhiteSpace(item.Source) || !keys.Add(item.Source) ||
                !Regex.IsMatch(item.Source, @"^(AD:[0-7]|RS:(?:[0-9]|[12][0-9]|3[01]):(?:[1-9]|[1-9][0-9]|1[0-9]{2}|2[0-3][0-9]|24[0-7]):0[34]:[0-9]{1,5}:[0-9]{1,2})$") ||
                string.IsNullOrWhiteSpace(item.Name) || item.Name.Length > 80 || item.Name.Any(char.IsControl) ||
                string.IsNullOrWhiteSpace(item.Unit) || item.Unit.Length > 24 || item.Unit.Any(char.IsControl) ||
                !double.IsFinite(item.RawLow) || !double.IsFinite(item.RawHigh) || !double.IsFinite(item.ValueLow) ||
                !double.IsFinite(item.ValueHigh) || item.RawLow == item.RawHigh ||
                Math.Abs(item.RawLow) > 1e9 || Math.Abs(item.RawHigh) > 1e9 ||
                Math.Abs(item.ValueLow) > 1e12 || Math.Abs(item.ValueHigh) > 1e12 ||
                !double.IsFinite((item.ValueHigh - item.ValueLow) / (item.RawHigh - item.RawLow)))
                throw new InvalidDataException("工程量通道无效：请检查名称、单位、两个不同的原始点及有限的换算值。");
            if (item.Source.StartsWith("RS:", StringComparison.Ordinal))
            {
                var parts = item.Source.Split(':');
                if (!ushort.TryParse(parts[4], out var start) || !int.TryParse(parts[5], out var offset) || offset is < 0 or > 15 || (int)start + offset > ushort.MaxValue)
                    throw new InvalidDataException("RS485 寄存器范围无效。");
            }
            if (!string.IsNullOrWhiteSpace(item.Formula))
            {
                try { FormulaExpression.Validate(item.Formula); }
                catch (FormatException ex) { throw new InvalidDataException($"{item.Name} 的公式无效：{ex.Message}", ex); }
            }
            var limits = item.Source.StartsWith("AD:", StringComparison.Ordinal) ? new[] { -32768d, 32767d } : new[] { 0d, 65535d };
            if (string.IsNullOrWhiteSpace(item.Formula) && limits.Any(raw => !double.IsFinite(item.Convert(raw)))) throw new InvalidDataException("换算系数超出数值范围。");
        }
    }
    public static string RsSource(int index, byte slave, byte function, ushort start, int offset) =>
        $"RS:{index}:{slave}:{function:X2}:{start}:{offset}";
    public static string Format(double value) => value.ToString("0.###", CultureInfo.CurrentCulture);
}

// Arithmetic-only parser: no dynamic compilation, reflection, IO, or user code execution.
internal static class FormulaExpression
{
    private static readonly System.Collections.Concurrent.ConcurrentDictionary<string, Func<double, double>> Cache = new();
    public static void Validate(string formula) => _ = Get(formula);
    public static double Evaluate(string formula, double x)
    {
        var value = Get(formula)(x);
        return double.IsFinite(value) ? value : double.NaN;
    }
    private static Func<double, double> Get(string formula)
    {
        if (formula.Length > 256) throw new FormatException("公式不能超过 256 个字符。");
        if (Cache.TryGetValue(formula, out var result)) return result;
        result = new Parser(formula).Parse();
        if (Cache.Count < 4096) Cache.TryAdd(formula, result);
        return result;
    }
    private sealed class Parser
    {
        private readonly string text; private int pos; private int depth;
        public Parser(string text) => this.text = text;
        private void Space() { while (pos < text.Length && char.IsWhiteSpace(text[pos])) pos++; }
        private bool Take(char c) { Space(); if (pos < text.Length && text[pos] == c) { pos++; return true; } return false; }
        public Func<double,double> Parse() { var result = Expr(); Space(); if (pos != text.Length) throw new FormatException("包含无法识别的字符。"); return result; }
        private Func<double,double> Expr() { var a = Term(); while (true) { if (Take('+')) { var l=a; var r=Term(); a=x=>l(x)+r(x); } else if (Take('-')) { var l=a; var r=Term(); a=x=>l(x)-r(x); } else return a; } }
        private Func<double,double> Term() { var a=Unary(); while (true) { if (Take('*')) { var l=a;var r=Unary();a=x=>l(x)*r(x); } else if (Take('/')) { var l=a;var r=Unary();a=x=>l(x)/r(x); } else return a; } }
        private Func<double,double> Unary() { if (++depth > 64) throw new FormatException("公式嵌套过深。"); try { if (Take('+')) return Unary(); if (Take('-')) { var v=Unary(); return x=>-v(x); } return Power(); } finally { depth--; } }
        private Func<double,double> Power() { var a=Atom(); if (Take('^')) { var b=Unary(); return x=>Math.Pow(a(x),b(x)); } return a; }
        private Func<double,double> Atom()
        {
            Space(); if (Take('(')) { var v=Expr(); if (!Take(')')) throw new FormatException("缺少右括号。"); return v; }
            Space(); if (pos < text.Length && char.IsLetter(text[pos]))
            {
                var start=pos; while(pos<text.Length && char.IsLetter(text[pos])) pos++; var id=text[start..pos].ToLowerInvariant();
                if(id=="x") return x=>x;
                if(!Take('(')) throw new FormatException("函数需要括号。"); var a=Expr(); if(!Take(')')) throw new FormatException("缺少右括号。");
                return id switch { "abs" => x=>Math.Abs(a(x)), "sqrt" => x=>Math.Sqrt(a(x)), "log" => x=>Math.Log(a(x)), "exp" => x=>Math.Exp(a(x)), _ => throw new FormatException("未知函数："+id) };
            }
            var begin=pos; while(pos<text.Length && (char.IsDigit(text[pos]) || text[pos]=='.')) pos++;
            if(begin==pos || !double.TryParse(text[begin..pos], NumberStyles.Float, CultureInfo.InvariantCulture, out var n) || !double.IsFinite(n)) throw new FormatException("需要数字、x 或括号。");
            return _=>n;
        }
    }
}
