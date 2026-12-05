// his ears (the pc mic, 16k mono) and his voice (16k mono pcm from the worker), straight through winmm. no libraries.
using System;
using System.Runtime.InteropServices;
using System.Threading;

sealed class Sound
{
    public const int RATE = 16000, MAX = RATE * 10;   // 10s max per question

    [StructLayout(LayoutKind.Sequential)]
    struct WaveFormat { public ushort tag, channels; public uint rate, bytesPerSec; public ushort blockAlign, bits, extra; }
    [StructLayout(LayoutKind.Sequential)]
    struct WaveHdr { public IntPtr data; public uint length, recorded; public IntPtr user; public uint flags, loops; public IntPtr next, reserved; }
    [StructLayout(LayoutKind.Sequential)]
    struct MmTime { public uint type, u, pad; }
    const uint WAVE_MAPPER = 0xFFFFFFFF, WHDR_DONE = 1, TIME_SAMPLES = 2;
    static readonly int HDR = Marshal.SizeOf(typeof(WaveHdr));

    [DllImport("winmm.dll")] static extern int waveInOpen(out IntPtr h, uint dev, ref WaveFormat f, IntPtr cb, IntPtr inst, uint flags);
    [DllImport("winmm.dll")] static extern int waveInPrepareHeader(IntPtr h, IntPtr hdr, int size);
    [DllImport("winmm.dll")] static extern int waveInUnprepareHeader(IntPtr h, IntPtr hdr, int size);
    [DllImport("winmm.dll")] static extern int waveInAddBuffer(IntPtr h, IntPtr hdr, int size);
    [DllImport("winmm.dll")] static extern int waveInStart(IntPtr h);
    [DllImport("winmm.dll")] static extern int waveInReset(IntPtr h);
    [DllImport("winmm.dll")] static extern int waveInClose(IntPtr h);
    [DllImport("winmm.dll")] static extern int waveOutOpen(out IntPtr h, uint dev, ref WaveFormat f, IntPtr cb, IntPtr inst, uint flags);
    [DllImport("winmm.dll")] static extern int waveOutPrepareHeader(IntPtr h, IntPtr hdr, int size);
    [DllImport("winmm.dll")] static extern int waveOutUnprepareHeader(IntPtr h, IntPtr hdr, int size);
    [DllImport("winmm.dll")] static extern int waveOutWrite(IntPtr h, IntPtr hdr, int size);
    [DllImport("winmm.dll")] static extern int waveOutReset(IntPtr h);
    [DllImport("winmm.dll")] static extern int waveOutClose(IntPtr h);
    [DllImport("winmm.dll")] static extern int waveOutGetPosition(IntPtr h, ref MmTime t, int size);

    static WaveFormat Mono16() { return new WaveFormat { tag = 1, channels = 1, rate = RATE, bytesPerSec = RATE * 2, blockAlign = 2, bits = 16 }; }
    static IntPtr NewHeader(IntPtr data, int bytes)
    {
        IntPtr p = Marshal.AllocHGlobal(HDR);
        Marshal.StructureToPtr(new WaveHdr { data = data, length = (uint)bytes }, p, false);
        return p;
    }
    static WaveHdr Read(IntPtr p) { return (WaveHdr)Marshal.PtrToStructure(p, typeof(WaveHdr)); }

    // ---------- ears ----------
    readonly short[] heard = new short[MAX];
    volatile int n;
    volatile bool recording;
    public volatile float micLevel;
    Thread recThread;
    IntPtr inDev;

    public bool StartMic()
    {
        StopMic();
        var f = Mono16();
        if (waveInOpen(out inDev, WAVE_MAPPER, ref f, IntPtr.Zero, IntPtr.Zero, 0) != 0) { inDev = IntPtr.Zero; return false; }
        n = 0; micLevel = 0; recording = true;
        IntPtr dev = inDev;
        const int BUF = 800;   // 50ms each
        var data = new IntPtr[6]; var hdrs = new IntPtr[6];
        for (int i = 0; i < hdrs.Length; i++)
        {
            data[i] = Marshal.AllocHGlobal(BUF * 2);
            hdrs[i] = NewHeader(data[i], BUF * 2);
            waveInPrepareHeader(dev, hdrs[i], HDR);
            waveInAddBuffer(dev, hdrs[i], HDR);
        }
        if (waveInStart(dev) != 0) { recording = false; }
        recThread = new Thread(() =>
        {
            var buf = new short[BUF];
            int next = 0;
            while (recording)
            {
                WaveHdr h = Read(hdrs[next]);
                if ((h.flags & WHDR_DONE) == 0) { Thread.Sleep(5); continue; }
                int k = (int)h.recorded / 2;
                Marshal.Copy(data[next], buf, 0, k);
                float sum = 0;
                for (int i = 0; i < k; i++) sum += Math.Abs(buf[i] / 32768f);
                if (k > 0) micLevel = micLevel * .6f + sum / k * .4f;
                int c = Math.Min(k, MAX - n);
                if (c > 0) { Array.Copy(buf, 0, heard, n, c); n += c; }
                h.flags &= ~WHDR_DONE; h.recorded = 0;
                Marshal.StructureToPtr(h, hdrs[next], false);
                waveInAddBuffer(dev, hdrs[next], HDR);
                next = (next + 1) % hdrs.Length;
            }
            waveInReset(dev);
            for (int i = 0; i < hdrs.Length; i++) { waveInUnprepareHeader(dev, hdrs[i], HDR); Marshal.FreeHGlobal(hdrs[i]); Marshal.FreeHGlobal(data[i]); }
            waveInClose(dev);
        });
        recThread.IsBackground = true; recThread.Name = "robo-mic";
        recThread.Start();
        return true;
    }
    public bool MicOn { get { return inDev != IntPtr.Zero; } }
    public int HeardSamples { get { return n; } }
    public short[] StopMic()
    {   // returns what it heard
        if (inDev == IntPtr.Zero) return new short[0];
        recording = false;
        recThread.Join(800);
        inDev = IntPtr.Zero; micLevel = 0;
        var o = new short[n]; Array.Copy(heard, o, n);
        return o;
    }

    // ---------- voice ----------
    IntPtr outDev, outHdr, outData;
    short[] playing;

    public bool Play(short[] pcm)
    {
        StopVoice();
        if (pcm == null || pcm.Length == 0) return false;
        var f = Mono16();
        if (waveOutOpen(out outDev, WAVE_MAPPER, ref f, IntPtr.Zero, IntPtr.Zero, 0) != 0) { outDev = IntPtr.Zero; return false; }
        outData = Marshal.AllocHGlobal(pcm.Length * 2);
        Marshal.Copy(pcm, 0, outData, pcm.Length);
        outHdr = NewHeader(outData, pcm.Length * 2);
        waveOutPrepareHeader(outDev, outHdr, HDR);
        if (waveOutWrite(outDev, outHdr, HDR) != 0) { StopVoice(); return false; }
        playing = pcm;
        return true;
    }
    int Pos()
    {
        if (outDev == IntPtr.Zero) return 0;
        var t = new MmTime { type = TIME_SAMPLES };
        waveOutGetPosition(outDev, ref t, Marshal.SizeOf(typeof(MmTime)));
        return t.type == TIME_SAMPLES ? (int)t.u : 0;
    }
    public bool Talking { get { return outDev != IntPtr.Zero && playing != null && (Read(outHdr).flags & WHDR_DONE) == 0; } }
    public float VoiceLevel()
    {   // how loud he is right now, for his mouth
        if (!Talking) return 0;
        int p = Math.Min(Pos(), playing.Length), end = Math.Min(p + 400, playing.Length);
        float sum = 0;
        for (int i = p; i < end; i++) sum += Math.Abs(playing[i] / 32768f);
        return end > p ? sum / (end - p) : 0;
    }
    public void StopVoice()
    {
        if (outDev != IntPtr.Zero)
        {
            waveOutReset(outDev);
            waveOutUnprepareHeader(outDev, outHdr, HDR);
            waveOutClose(outDev);
            Marshal.FreeHGlobal(outHdr); Marshal.FreeHGlobal(outData);
            outDev = IntPtr.Zero;
        }
        playing = null;
    }

    // the power-on chime (same notes as the website)
    public static short[] Chime()
    {
        int len = RATE * 6 / 10; var mix = new float[len];
        float[] notes = { 392, 523, 659, 1047 };
        for (int i = 0; i < 4; i++)
        {
            int at = i * RATE * 75 / 1000;
            float l = i == 3 ? .35f : .12f, amp = i == 3 ? .30f : .22f;
            for (int k = 0; k < (int)(l * RATE) && at + k < len; k++)
            {
                float s = k / (float)RATE, ph = s * notes[i];
                float wave = i == 3 ? (float)Math.Sin(ph * 2 * Math.PI) : 4 * Math.Abs(ph - (float)Math.Floor(ph) - .5f) - 1;
                float env = s < .012f ? s / .012f : (float)Math.Exp(-(s - .012f) / l * 6.9f);
                mix[at + k] += wave * env * amp;
            }
        }
        var o = new short[len];
        for (int i = 0; i < len; i++) o[i] = (short)Math.Max(-32768, Math.Min(32767, mix[i] * 32767));
        return o;
    }
}
