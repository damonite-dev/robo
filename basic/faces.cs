// makes robo basic's faces: little animated gifs (he blinks, the z z drifts) that any browser since 1996 can show.
// drawn with the windows port's Face.cs, so he looks exactly like everywhere else. run: python basic/faces.py
using System;
using System.Collections.Generic;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Drawing.Imaging;
using System.IO;
using System.Runtime.InteropServices;

static class Faces
{
    const int W = 240, H = 150;
    static readonly Color BG = Face.BG, MINT = Face.COLORS[0];

    static void Main(string[] args)
    {
        string dir = args.Length > 0 ? args[0] : ".";
        // blink = closing, shut, opening. times in ms
        Save(Path.Combine(dir, "idle.gif"), Face.NEUTRAL, false, new[] { Open(2600), Blink(.55f), Blink(1), Blink(.45f), Open(1900), Blink(.55f), Blink(1), Blink(.45f), Open(160), Blink(1), Blink(.45f) });
        Save(Path.Combine(dir, "happy.gif"), Face.HAPPY, false, new[] { Open(2200), Blink(.55f), Blink(1), Blink(.45f), Open(2400), Blink(.55f), Blink(1), Blink(.45f) });
        Save(Path.Combine(dir, "meh.gif"), Face.MEH, false, new[] { Open(3000), Blink(.55f), Blink(1), Blink(.45f) });
        var z = new List<Frame>();
        for (int i = 0; i < 12; i++) z.Add(new Frame { ms = 175, blink = 0, t = i * 175 });   // z z drifts up and fades, every 2.1s
        Save(Path.Combine(dir, "asleep.gif"), Face.ASLEEP, true, z.ToArray());
    }

    sealed class Frame { public int ms; public float blink; public long t = 700; }
    static Frame Open(int ms) { return new Frame { ms = ms }; }
    static Frame Blink(float how) { return new Frame { ms = how >= 1 ? 70 : 45, blink = how }; }

    static void Save(string file, int look, bool asleep, Frame[] frames)
    {
        var pal = new Color[16];
        for (int i = 0; i < 16; i++) pal[i] = Mix(BG, MINT, i / 15f);
        using (var o = new BinaryWriter(File.Create(file)))
        {
            o.Write(new[] { (byte)'G', (byte)'I', (byte)'F', (byte)'8', (byte)'9', (byte)'a' });
            o.Write((ushort)W); o.Write((ushort)H); o.Write((byte)0xF3); o.Write((byte)0); o.Write((byte)0);
            foreach (var c in pal) { o.Write(c.R); o.Write(c.G); o.Write(c.B); }
            if (frames.Length > 1)
            {   // loop forever
                o.Write((byte)0x21); o.Write((byte)0xFF); o.Write((byte)11); o.Write(System.Text.Encoding.ASCII.GetBytes("NETSCAPE2.0"));
                o.Write((byte)3); o.Write((byte)1); o.Write((ushort)0); o.Write((byte)0);
            }
            foreach (var f in frames)
            {
                byte[] px = Draw(look, asleep, f);
                o.Write((byte)0x21); o.Write((byte)0xF9); o.Write((byte)4); o.Write((byte)0x04); o.Write((ushort)Math.Max(2, f.ms / 10)); o.Write((byte)0); o.Write((byte)0);
                o.Write((byte)0x2C); o.Write((ushort)0); o.Write((ushort)0); o.Write((ushort)W); o.Write((ushort)H); o.Write((byte)0);
                o.Write((byte)4);
                byte[] data = Lzw(px, 4);
                for (int i = 0; i < data.Length; i += 255) { int n = Math.Min(255, data.Length - i); o.Write((byte)n); o.Write(data, i, n); }
                o.Write((byte)0);
            }
            o.Write((byte)0x3B);
        }
        Console.WriteLine(file + " " + new FileInfo(file).Length + " bytes, " + frames.Length + " frames");
    }

    static Color Mix(Color a, Color b, float k) { return Color.FromArgb((int)(a.R + (b.R - a.R) * k), (int)(a.G + (b.G - a.G) * k), (int)(a.B + (b.B - a.B) * k)); }

    static byte[] Draw(int look, bool asleep, Frame fr)
    {
        var f = new Face();
        Array.Copy(Face.BASE, f.cur, Face.NF);
        Face.Apply(f.cur, look);
        f.mode = asleep ? Face.SLEEPING : Face.IDLE;
        if (asleep) { f.cur[Face.Y] = 18; f.cur[Face.MO] = 8; }
        // blink b: Draw makes it from (t - blinkStart): rising 0..70ms, falling 70..210ms
        long t = fr.t;
        f.blinkStart = fr.blink <= 0 ? t - 100000 : fr.blink >= 1 ? t - 70 : t - (long)(fr.blink * 70);
        using (var bmp = new Bitmap(W, H, PixelFormat.Format32bppArgb))
        {
            using (var g = Graphics.FromImage(bmp))
            {
                g.SmoothingMode = SmoothingMode.AntiAlias;
                g.TextRenderingHint = System.Drawing.Text.TextRenderingHint.AntiAliasGridFit;
                g.Clear(BG);
                float s = W / 400f;
                f.Draw(g, W / 2f, H / 2f - 125 * s + 6, s, t);
            }
            var bits = bmp.LockBits(new Rectangle(0, 0, W, H), ImageLockMode.ReadOnly, PixelFormat.Format32bppArgb);
            var raw = new byte[W * H * 4];
            Marshal.Copy(bits.Scan0, raw, 0, raw.Length);
            bmp.UnlockBits(bits);
            var px = new byte[W * H];
            for (int i = 0; i < px.Length; i++)
            {   // everything is a mix of the background and his color, so the green channel says how much
                float k = (raw[i * 4 + 1] - BG.G) / (float)(MINT.G - BG.G);
                px[i] = (byte)Math.Max(0, Math.Min(15, (int)Math.Round(k * 15)));
            }
            return px;
        }
    }

    // gif lzw, the same way the classic encoders do it (variable code size, clear when the table fills)
    static byte[] Lzw(byte[] px, int minBits)
    {
        int clear = 1 << minBits, eoi = clear + 1, next = eoi + 1, bits = minBits + 1;
        bool reset = false;
        var dict = new Dictionary<int, int>();
        var o = new List<byte>(); int acc = 0, n = 0;
        Action<int> emit = code =>
        {
            acc |= code << n; n += bits;
            while (n >= 8) { o.Add((byte)acc); acc >>= 8; n -= 8; }
            if (reset) { bits = minBits + 1; reset = false; }
            else if (next > (1 << bits) - 1 && bits < 12) bits++;
        };
        emit(clear);
        int prefix = px[0];
        for (int i = 1; i < px.Length; i++)
        {
            int k = px[i], key = (prefix << 8) | k, v;
            if (dict.TryGetValue(key, out v)) { prefix = v; continue; }
            emit(prefix);
            if (next < 4096) dict[key] = next++;
            else { dict.Clear(); next = eoi + 1; reset = true; emit(clear); }
            prefix = k;
        }
        emit(prefix);
        emit(eoi);
        if (n > 0) o.Add((byte)acc);
        return o.ToArray();
    }
}
