// robo for windows: a little floating window with his face. lives in the tray.
// hold the mouse on him = talk (let go when done). click = poke (or stop him talking). drag = move him.
// ctrl+alt+space from anywhere = he listens, and stops by himself when you stop talking.
// right click (or the tray icon) = the menu. he looks at your mouse when you move it.
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Drawing.Text;
using System.Globalization;
using System.IO;
using System.Runtime.InteropServices;
using System.Speech.Synthesis;
using System.Threading;
using System.Windows.Forms;
using Microsoft.Win32;

static class Program
{
    [DllImport("user32.dll")] static extern bool SetProcessDPIAware();

    [STAThread]
    static void Main(string[] args)
    {
        bool restarted = Array.IndexOf(args, "--restarted") >= 0;
        bool mine;
        var one = new Mutex(true, "damonite-robo", out mine);
        if (!mine)
        {
            try { mine = one.WaitOne(restarted ? 8000 : 0); } catch (AbandonedMutexException) { mine = true; }
            if (!mine)
            {   // already running: wake that one up instead
                try { EventWaitHandle.OpenExisting("damonite-robo-show").Set(); } catch (Exception) { }
                return;
            }
        }
        try { SetProcessDPIAware(); } catch (Exception) { }
        Application.EnableVisualStyles();
        Application.SetCompatibleTextRenderingDefault(false);
        Application.Run(new RoboForm(Array.IndexOf(args, "--tray") >= 0));
        GC.KeepAlive(one);
    }
}

sealed class Settings
{
    public int voice, color, style, size = 1, x = int.MinValue, y = int.MinValue;
    public bool tapTalk, clean, onTop = true, askedVoice;
    public string placeName = ""; public double lat, lon;
    static string Dir { get { return Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData), "Robo"); } }
    static string File_ { get { return Path.Combine(Dir, "settings.txt"); } }

    public static Settings Load()
    {
        var s = new Settings();
        try
        {
            var d = new Dictionary<string, string>();
            foreach (var line in File.ReadAllLines(File_)) { int i = line.IndexOf('='); if (i > 0) d[line.Substring(0, i)] = line.Substring(i + 1); }
            Func<string, int, int> I = (k, def) => { int v; return d.ContainsKey(k) && int.TryParse(d[k], out v) ? v : def; };
            Func<string, double> D = k => { double v; return d.ContainsKey(k) && double.TryParse(d[k], NumberStyles.Float, CultureInfo.InvariantCulture, out v) ? v : 0; };
            s.voice = I("voice", 0) % 3; s.color = I("color", 0) % Face.COLORS.Length; s.style = I("style", 0) % Face.STYLE_NAMES.Length;
            s.size = Math.Max(0, Math.Min(2, I("size", 1))); s.x = I("x", int.MinValue); s.y = I("y", int.MinValue);
            s.tapTalk = I("tapTalk", 0) == 1; s.clean = I("clean", 0) == 1; s.onTop = I("onTop", 1) == 1; s.askedVoice = I("askedVoice", 0) == 1;
            s.placeName = d.ContainsKey("placeName") ? d["placeName"] : ""; s.lat = D("lat"); s.lon = D("lon");
        }
        catch (Exception) { }
        return s;
    }
    public void Save()
    {
        try
        {
            Directory.CreateDirectory(Dir);
            File.WriteAllLines(File_, new[] {
                "voice=" + voice, "color=" + color, "style=" + style, "size=" + size, "x=" + x, "y=" + y,
                "tapTalk=" + (tapTalk ? 1 : 0), "clean=" + (clean ? 1 : 0), "onTop=" + (onTop ? 1 : 0), "askedVoice=" + (askedVoice ? 1 : 0),
                "placeName=" + placeName.Replace("\n", " "), "lat=" + lat.ToString(CultureInfo.InvariantCulture), "lon=" + lon.ToString(CultureInfo.InvariantCulture) });
        }
        catch (Exception) { }
    }
}

sealed class RoboForm : Form
{
    [DllImport("user32.dll")] static extern bool RegisterHotKey(IntPtr h, int id, uint mods, uint vk);
    [DllImport("user32.dll")] static extern bool UnregisterHotKey(IntPtr h, int id);
    [DllImport("user32.dll")] static extern bool ReleaseCapture();
    [DllImport("user32.dll")] static extern IntPtr SendMessage(IntPtr h, int msg, IntPtr w, IntPtr l);
    [DllImport("user32.dll")] static extern bool DestroyIcon(IntPtr h);
    [DllImport("dwmapi.dll")] static extern int DwmSetWindowAttribute(IntPtr h, int attr, ref int v, int size);
    const int WM_HOTKEY = 0x0312, WM_NCLBUTTONDOWN = 0xA1, HTCAPTION = 2;
    const uint MOD_ALT = 1, MOD_CONTROL = 2, MOD_NOREPEAT = 0x4000;
    public const string HOTKEY = "ctrl+alt+space";

    static readonly string[] VOICES = { "robo's voice", "windows voice", "off (just text)" };
    static readonly string[] SIZES = { "small", "medium", "big" };
    static readonly Size[] SIZE_PX = { new Size(260, 195), new Size(360, 270), new Size(500, 375) };

    readonly Face face = new Face();
    readonly Sound sound = new Sound();
    readonly Settings set = Settings.Load();
    readonly Stopwatch clock = Stopwatch.StartNew();
    readonly System.Windows.Forms.Timer timer = new System.Windows.Forms.Timer();
    readonly NotifyIcon tray = new NotifyIcon();
    readonly ContextMenuStrip menu = new ContextMenuStrip();
    readonly float ui;   // dpi scale
    readonly short[] chime = Sound.Chime();
    long Now { get { return clock.ElapsedMilliseconds + 1; } }

    int mode = Face.IDLE;
    string text = "", said = "", lastQ = "", lastA = "", weather = "";
    long sayAt, sayMs = 1, textUntil, lastFrame, recStart, sleepUntil, lastCheck, wakeJoyAt, lastLoud, weatherAt = -1, lookUntil, nextUpdate = 15000;
    bool checking, heardSpeech, updateReady;
    int asked;

    // windows' own voice (free, no credits)
    SpeechSynthesizer synth;
    volatile bool winTalking; volatile int winSaidTo = -1;

    // mouse
    bool pressing, micArmed, holdTalk, assist, hovering;
    long downAt; Point downPos, lastCursor;
    float sNow = -1;
    IntPtr trayIcon;

    public RoboForm(bool startHidden)
    {
        Text = "robo";
        FormBorderStyle = FormBorderStyle.None;
        ShowInTaskbar = false;
        StartPosition = FormStartPosition.Manual;
        BackColor = Face.BG;
        DoubleBuffered = true;
        SetStyle(ControlStyles.AllPaintingInWmPaint | ControlStyles.UserPaint | ControlStyles.OptimizedDoubleBuffer, true);
        using (var g = CreateGraphics()) ui = g.DpiX / 96f;
        try { Icon = Icon.ExtractAssociatedIcon(Application.ExecutablePath); } catch (Exception) { }
        ApplySize(false);
        var wa = Screen.PrimaryScreen.WorkingArea;
        var spot = new Point(set.x, set.y);
        bool onScreen = false;
        foreach (var s in Screen.AllScreens) if (s.WorkingArea.Contains(spot.X + 40, spot.Y + 40)) onScreen = true;
        Location = onScreen ? spot : new Point(wa.Right - Width - (int)(24 * ui), wa.Bottom - Height - (int)(24 * ui));
        TopMost = set.onTop;

        face.SetLook(set.color, set.style);
        face.onChime = () => { if (set.voice != 2 && mode != Face.TALKING && !sound.MicOn) sound.Play(chime); };
        face.lastActive = Now;
        face.StartPowerOn(Now);
        if (set.voice == 1) StartWinVoice();

        BuildMenu();
        tray.Text = "robo"; tray.ContextMenuStrip = menu; tray.Visible = true;
        tray.MouseClick += (s, e) => { if (e.Button == MouseButtons.Left) ToggleShown(); };
        tray.BalloonTipClicked += (s, e) => ShowMe();
        UpdateTrayIcon();

        timer.Interval = 15;
        timer.Tick += (s, e) => Frame();
        timer.Start();

        // a second launch pokes this one awake
        var show = new EventWaitHandle(false, EventResetMode.AutoReset, "damonite-robo-show");
        var waiter = new Thread(() => { while (show.WaitOne()) { try { BeginInvoke((Action)ShowMe); } catch (Exception) { return; } } });
        waiter.IsBackground = true; waiter.Start();

        try { File.Delete(Application.ExecutablePath + ".old"); } catch (Exception) { }   // left over from the last update
        if (startHidden) { Opacity = 0; Shown += (s, e) => { Hide(); Opacity = 1; }; }
        CheckNap();
        if (!set.askedVoice)
        {   // first launch: how should he sound? (after he powers on)
            StartWinVoice();
            var ask = new System.Windows.Forms.Timer { Interval = 6500 };
            ask.Tick += (s, e) => { ask.Stop(); ask.Dispose(); VoicePicker.Ask(this, set.voice, v => { set.voice = v; StopTalking(); if (v == 1) StartWinVoice(); set.Save(); }, Sample); set.askedVoice = true; set.Save(); };
            ask.Start();
        }
    }

    // say a line in the voice he's set to (the first-launch samples). same lines every time, so robo's voice is cached and free
    void Sample(string line)
    {
        if (mode == Face.LISTENING || mode == Face.WAITING || mode == Face.SLEEPING) return;
        long t = Now;
        if (face.Booting(t)) face.SkipPowerOn(t);
        StopTalking();
        int mine = ++asked;
        face.Feel(Face.HAPPY, 1400, t);
        if (set.voice == 1 && synth != null)
        {
            winSaidTo = -1; winTalking = true;
            try { synth.SpeakAsyncCancelAll(); synth.SpeakAsync(line); mode = Face.TALKING; } catch (Exception) { winTalking = false; }
            ShowWords(line, line.Length * 62L);
            return;
        }
        if (set.voice != 0) { ShowWords(line, 0); return; }
        Note("...");
        ThreadPool.QueueUserWorkItem(_ =>
        {
            var v = Brain.Voice(line);
            try
            {
                BeginInvoke((Action)(() =>
                {
                    if (mine != asked) return;   // they picked the other one already
                    if (v != null && sound.Play(v)) { mode = Face.TALKING; ShowWords(line, v.Length / 16); }
                    else ShowWords(line, 0);
                }));
            }
            catch (Exception) { }
        });
    }

    protected override void OnHandleCreated(EventArgs e)
    {
        base.OnHandleCreated(e);
        int round = 2; try { DwmSetWindowAttribute(Handle, 33, ref round, 4); } catch (Exception) { }   // windows 11 round corners
        RegisterHotKey(Handle, 1, MOD_CONTROL | MOD_ALT | MOD_NOREPEAT, (uint)Keys.Space);
    }
    protected override void WndProc(ref Message m)
    {
        if (m.Msg == WM_HOTKEY) { Hotkey(); return; }
        base.WndProc(ref m);
    }
    protected override void OnFormClosing(FormClosingEventArgs e)
    {
        if (e.CloseReason == CloseReason.UserClosing && !quitting) { e.Cancel = true; Hide(); return; }   // alt+f4 = back to the tray
        UnregisterHotKey(Handle, 1);
        SavePlace();
        sound.StopMic(); sound.StopVoice();
        if (synth != null) synth.Dispose();
        tray.Visible = false;
        base.OnFormClosing(e);
    }
    bool quitting;
    void Quit() { quitting = true; Close(); }

    void ApplySize(bool keepCorner)
    {
        var sz = SIZE_PX[set.size];
        var nw = new Size((int)(sz.Width * ui), (int)(sz.Height * ui));
        if (keepCorner) Location = new Point(Right - nw.Width, Bottom - nw.Height);   // grow from the bottom right, where he usually sits
        Size = nw;
    }
    void SavePlace() { set.x = Left; set.y = Top; set.Save(); }
    void ShowMe() { Show(); if (WindowState == FormWindowState.Minimized) WindowState = FormWindowState.Normal; Activate(); TopMost = set.onTop; }
    void ToggleShown() { if (Visible) Hide(); else ShowMe(); }

    void UpdateTrayIcon()
    {
        var old = trayIcon;
        using (var b = Face.Still(32, set.color, set.style, mode == Face.SLEEPING)) trayIcon = b.GetHicon();
        tray.Icon = Icon.FromHandle(trayIcon);
        if (old != IntPtr.Zero) DestroyIcon(old);
    }

    // ---------- menu ----------
    ToolStripMenuItem restartItem;
    void BuildMenu()
    {
        menu.Items.Clear();
        menu.Items.Add(new ToolStripMenuItem("talk", null, (s, e) => { ShowMe(); StartAssist(); }) { ShortcutKeyDisplayString = HOTKEY });
        menu.Items.Add("type a question...", null, (s, e) => { var q = Prompt.Ask(this, "ask robo", "type a question", ""); if (q != null) AskText(q); });
        menu.Items.Add(new ToolStripSeparator());
        menu.Items.Add(Pick("voice", VOICES, () => set.voice, i => { set.voice = i; StopTalking(); if (i == 1) StartWinVoice(); set.Save(); }));
        menu.Items.Add(Pick("color", Face.COLOR_NAMES, () => set.color, i => { set.color = i; LookChanged(); }));
        menu.Items.Add(Pick("eyes", Face.STYLE_NAMES, () => set.style, i => { set.style = i; LookChanged(); }));
        menu.Items.Add(Pick("size", SIZES, () => set.size, i => { set.size = i; ApplySize(true); SavePlace(); }));
        menu.Items.Add("weather city...", null, (s, e) => SetCity());
        menu.Items.Add(new ToolStripSeparator());
        menu.Items.Add(Check("click to talk", () => set.tapTalk, v => { set.tapTalk = v; set.Save(); }));
        menu.Items.Add(Check("clean look", () => set.clean, v => { set.clean = v; set.Save(); }));
        menu.Items.Add(Check("always on top", () => set.onTop, v => { set.onTop = v; TopMost = v; set.Save(); }));
        menu.Items.Add(Check("start with windows", StartsWithWindows, SetStartWithWindows));
        menu.Items.Add(new ToolStripSeparator());
        restartItem = new ToolStripMenuItem("restart for the new robo", null, (s, e) => Restart()) { Visible = updateReady };
        menu.Items.Add(restartItem);
        menu.Items.Add("hide / show", null, (s, e) => ToggleShown());
        menu.Items.Add("quit", null, (s, e) => Quit());
    }
    ToolStripMenuItem Pick(string name, string[] options, Func<int> get, Action<int> pick)
    {
        var m = new ToolStripMenuItem(name);
        for (int i = 0; i < options.Length; i++)
        {
            int k = i;
            var it = new ToolStripMenuItem(options[i], null, (s, e) => pick(k));
            m.DropDownItems.Add(it);
        }
        m.DropDownOpening += (s, e) => { for (int i = 0; i < m.DropDownItems.Count; i++) ((ToolStripMenuItem)m.DropDownItems[i]).Checked = i == get(); };
        return m;
    }
    ToolStripMenuItem Check(string name, Func<bool> get, Action<bool> setTo)
    {
        var m = new ToolStripMenuItem(name, null, (s, e) => setTo(!get()));
        menu.Opening += (s, e) => m.Checked = get();
        return m;
    }
    void LookChanged() { face.SetLook(set.color, set.style); set.Save(); face.Feel(Face.HAPPY, 900, Now); UpdateTrayIcon(); }

    const string RUN = @"Software\Microsoft\Windows\CurrentVersion\Run";
    bool StartsWithWindows()
    {
        try { using (var k = Registry.CurrentUser.OpenSubKey(RUN)) return k != null && k.GetValue("Robo") != null; } catch (Exception) { return false; }
    }
    void SetStartWithWindows(bool on)
    {
        try
        {
            using (var k = Registry.CurrentUser.CreateSubKey(RUN))
            {
                if (on) k.SetValue("Robo", "\"" + Application.ExecutablePath + "\" --tray"); else k.DeleteValue("Robo", false);
            }
        }
        catch (Exception) { Note("couldn't change that. windows said no."); }
    }

    void SetCity()
    {
        var c = Prompt.Ask(this, "weather", "your city or zip", set.placeName);
        if (c == null) return;
        c = c.Trim();
        if (c == "") { set.placeName = ""; weather = ""; set.Save(); return; }
        Note("looking for " + c + "...");
        ThreadPool.QueueUserWorkItem(_ =>
        {
            var p = Brain.Find(c);
            BeginInvoke((Action)(() =>
            {
                if (p == null) { Note("couldn't find " + c + ". try a bigger city or a zip?"); return; }
                set.placeName = p.name; set.lat = p.lat; set.lon = p.lon; set.Save();
                weather = ""; weatherAt = -1;
                Note(""); text = "";
            }));
        });
    }

    // ---------- windows voice ----------
    void StartWinVoice()
    {
        if (synth != null) return;
        try
        {
            synth = new SpeechSynthesizer();
            synth.SetOutputToDefaultAudioDevice();
            synth.Rate = 1;
            synth.SpeakStarted += (s, e) => winTalking = true;
            synth.SpeakCompleted += (s, e) => winTalking = false;
            synth.SpeakProgress += (s, e) => winSaidTo = e.CharacterPosition + e.CharacterCount;   // the word he's saying right now
        }
        catch (Exception) { synth = null; }
    }

    // ---------- words ----------
    // they show up as he says them: word by word, spread over how long his voice is
    void ShowWords(string w, long voiceMs)
    {
        text = w; said = w; sayAt = Now;
        sayMs = voiceMs > 0 ? voiceMs : w.Length * 35L + 1;
        textUntil = voiceMs > 0 ? 0 : sayAt + sayMs + 6000;   // with a voice: hides 6s after he stops talking
    }
    void Note(string w) { text = w; said = ""; textUntil = w == "" ? 0 : Now + 8000; }
    string ShownText(long t)
    {
        if (text != said) return text;
        if (mode == Face.TALKING && set.voice == 1 && winSaidTo >= 0)
        {
            int sp = text.IndexOf(' ', Math.Min(winSaidTo, text.Length));
            return sp < 0 ? text : text.Substring(0, sp);
        }
        if (t - sayAt >= sayMs) return text;
        int cut = (int)(text.Length * (t - sayAt) / sayMs);
        int space = text.IndexOf(' ', Math.Min(cut, text.Length));
        return space < 0 ? text : text.Substring(0, space);
    }

    // ---------- talking ----------
    void Hotkey()
    {
        if (!Visible) ShowMe();
        if (mode == Face.LISTENING) { StopListening(); return; }
        if (mode == Face.TALKING) { StopTalking(); return; }
        StartAssist();
    }

    void StartAssist()
    {   // listen right away, stop by itself (the hotkey, or a click with click-to-talk on)
        long t = Now;
        if (face.Booting(t)) face.SkipPowerOn(t);
        if (mode == Face.SLEEPING) { SleepNote("still recharging."); return; }
        if (mode == Face.WAITING || mode == Face.LISTENING) return;
        StopTalking();
        if (!sound.StartMic()) { Note("can't open the mic. is one plugged in?"); return; }
        assist = true; holdTalk = true; heardSpeech = false;
        StartListening(t);
    }
    void StartListening(long t)
    {
        mode = Face.LISTENING; recStart = t; lastLoud = t;
        text = ""; textUntil = 0; wakeJoyAt = 0;
        face.lastActive = t;
    }
    void StopListening()
    {
        var pcm = sound.StopMic();
        bool wasAssist = assist;
        assist = false; holdTalk = false; micArmed = false;
        if (mode != Face.LISTENING) return;
        if (pcm.Length < Sound.RATE / 3) { mode = Face.IDLE; Note(wasAssist ? "didn't hear anything. try again?" : "hold while you talk"); return; }
        Send(pcm, null);
    }
    void AskText(string q)
    {
        q = q.Trim();
        if (q == "" || mode == Face.WAITING) return;
        if (mode == Face.SLEEPING) { SleepNote("still recharging."); return; }
        long t = Now;
        if (face.Booting(t)) face.SkipPowerOn(t);
        StopTalking();
        face.lastActive = t;
        Send(null, q);
    }
    void Send(short[] audio, string typed)
    {
        mode = Face.WAITING; text = ""; textUntil = 0;
        int mine = ++asked;
        string q = lastQ, a = lastA;
        bool robosVoice = set.voice == 0;
        ThreadPool.QueueUserWorkItem(_ =>
        {
            var got = typed != null ? Brain.Ask(typed, q, a, robosVoice) : Brain.Ask(audio, q, a, robosVoice);
            try { BeginInvoke((Action)(() => Answer(mine, got))); } catch (Exception) { }
        });
    }
    void Answer(int mine, Brain.Answer got)
    {
        if (mine != asked || mode != Face.WAITING) return;   // cancelled or old
        long t = Now;
        if (got.tired) { GoToSleep(got.backIn); return; }
        if (got.say != "")
        {   // words and voice come together
            lastQ = got.heard; lastA = got.say;
            bool talk = false; long ms = 0;
            if (set.voice == 0 && got.voice != null && sound.Play(got.voice)) { talk = true; ms = got.voice.Length / 16; }   // 16 samples per ms
            else if (set.voice == 1 && synth != null)
            {
                winSaidTo = -1; winTalking = true;
                try { synth.SpeakAsyncCancelAll(); synth.SpeakAsync(got.say); talk = true; } catch (Exception) { winTalking = false; }
                ms = got.say.Length * 62L;
            }
            mode = talk ? Face.TALKING : Face.IDLE;
            ShowWords(got.say, ms);
            face.Feel(Face.HAPPY, 1400, t);
            return;
        }
        mode = Face.IDLE;
        if (got.status == 429 && got.error != "") Note(got.error);
        else if (got.status == -1) Note("can't reach the internet. are you online?");
        else if (got.status != 200) Note("my brain glitched. try again?");
        else Note("didn't catch that. try again?");
    }
    bool TalkingNow() { return set.voice == 1 ? winTalking : sound.Talking; }
    void StopTalking()
    {
        sound.StopVoice();
        if (synth != null) try { synth.SpeakAsyncCancelAll(); } catch (Exception) { }
        winTalking = false;
        if (mode == Face.TALKING) { mode = Face.IDLE; textUntil = Now + 6000; }
    }

    // ---------- naps (the free ai ran out for today) ----------
    void SleepNote(string lead)
    {
        long t = Now;
        Note(sleepUntil > t ? lead + " back around " + Brain.Clock((sleepUntil - t) / 1000.0) + "." : lead + " back soon.");
        face.Feel(Face.SLEEPY, 1800, t);
    }
    void GoToSleep(double backIn)
    {
        long t = Now;
        StopTalking();
        mode = Face.SLEEPING; lastCheck = t;
        sleepUntil = backIn > 0 ? t + (long)(backIn * 1000) : 0;
        text = sleepUntil > 0 ? "out of juice for today. back around " + Brain.Clock(backIn) + "." : "out of juice for today. back soon."; said = ""; textUntil = 0;
        UpdateTrayIcon();
    }
    void WakeUp()
    {   // the free ai is back: power on again, then he's happy about it
        long t = Now;
        mode = Face.IDLE; text = ""; sleepUntil = 0; face.emotion = -1;
        face.StartPowerOn(t);
        wakeJoyAt = t + (long)(Face.BOOT * Face.BOOT_SPEED);
        UpdateTrayIcon();
        if (!Visible || !ContainsFocus) tray.ShowBalloonTip(8000, "robo's back", "his brain recharged. come say hi.", ToolTipIcon.None);
    }
    void CheckNap()
    {   // free, no ai: on launch and every few minutes while he naps
        if (checking) return;
        checking = true; lastCheck = Now;
        ThreadPool.QueueUserWorkItem(_ =>
        {
            var tg = Brain.GetTags();
            try
            {
                BeginInvoke((Action)(() =>
                {
                    checking = false;
                    if (!tg.ok) return;
                    if (mode == Face.SLEEPING && !tg.tired) WakeUp();
                    else if (mode == Face.IDLE && tg.tired) GoToSleep(tg.backIn);
                }));
            }
            catch (Exception) { }
        });
    }
    void CheckWeather(long t)
    {   // every 30 min, if there's a city
        if (set.placeName == "" || (weatherAt >= 0 && t - weatherAt < 30 * 60000)) return;
        weatherAt = t;
        double la = set.lat, lo = set.lon;
        ThreadPool.QueueUserWorkItem(_ =>
        {
            var w = Brain.Weather(la, lo);
            try { BeginInvoke((Action)(() => { if (w != null) weather = w; else if (weather == "") weather = "no weather yet"; })); } catch (Exception) { }
        });
    }

    // ---------- updates (like the 3ds/switch: /windows/version, then swap the exe) ----------
    void CheckUpdate()
    {
        ThreadPool.QueueUserWorkItem(_ =>
        {
            try
            {
                if (Brain.LatestBuild() <= Build.N) return;
                var exe = Brain.LatestExe();
                if (exe == null) return;
                string me = Application.ExecutablePath, fresh = me + ".new", old = me + ".old";
                File.WriteAllBytes(fresh, exe);
                if (File.Exists(old)) File.Delete(old);
                File.Move(me, old);   // windows lets you rename a running exe, just not overwrite it
                File.Move(fresh, me);
                BeginInvoke((Action)(() =>
                {
                    updateReady = true; restartItem.Visible = true;
                    tray.ShowBalloonTip(8000, "new robo downloaded", "right click him > restart for the new robo.", ToolTipIcon.None);
                }));
            }
            catch (Exception) { }   // read-only folder or offline: try again later
        });
    }
    void Restart()
    {
        try { Process.Start(Application.ExecutablePath, "--restarted"); } catch (Exception) { return; }
        Quit();
    }

    // ---------- mouse ----------
    protected override void OnMouseDown(MouseEventArgs e)
    {
        if (e.Button != MouseButtons.Left) return;
        long t = Now;
        face.lastActive = t;
        pressing = true; downAt = t; downPos = Cursor.Position;
        if (mode == Face.LISTENING && assist) { StopListening(); pressing = false; return; }
        if (!set.tapTalk && (mode == Face.IDLE || mode == Face.TALKING))
        {
            micArmed = sound.StartMic();   // start hearing right away, so the first word isn't cut off
        }
    }
    protected override void OnMouseMove(MouseEventArgs e)
    {
        hovering = true;
        if (!pressing || holdTalk) return;
        var p = Cursor.Position;
        if (Math.Abs(p.X - downPos.X) + Math.Abs(p.Y - downPos.Y) > 6 * ui)
        {   // dragging: move him, not talk
            if (micArmed) { sound.StopMic(); micArmed = false; }
            pressing = false;
            ReleaseCapture();
            SendMessage(Handle, WM_NCLBUTTONDOWN, (IntPtr)HTCAPTION, IntPtr.Zero);
            SavePlace();
        }
    }
    protected override void OnMouseLeave(EventArgs e) { hovering = false; }
    protected override void OnMouseUp(MouseEventArgs e)
    {
        if (e.Button == MouseButtons.Right) { menu.Show(Cursor.Position); return; }
        if (e.Button != MouseButtons.Left) return;
        bool wasPressing = pressing;
        pressing = false;
        if (holdTalk && !assist) { StopListening(); return; }
        if (micArmed) { sound.StopMic(); micArmed = false; }   // just a click
        if (wasPressing) Tap(Now);
    }
    void Tap(long t)
    {
        if (mode == Face.TALKING) { StopTalking(); return; }   // shh
        if (mode == Face.SLEEPING) { SleepNote("still recharging."); return; }
        if (set.tapTalk && mode == Face.IDLE) { StartAssist(); return; }
        face.Feel(Face.JOY, 900, t);   // poke
    }

    // ---------- every frame ----------
    void Tick(long t)
    {
        if (pressing && !micArmed && !set.tapTalk && t - downAt > 280 && (mode == Face.IDLE || mode == Face.TALKING))
        { Note("can't open the mic. is one plugged in?"); pressing = false; }
        if (pressing && micArmed && !holdTalk && t - downAt > 280)
        {   // held long enough: he's listening
            StopTalking(); holdTalk = true;
            StartListening(t);
        }
        if (mode == Face.LISTENING)
        {
            if (sound.HeardSamples >= Sound.MAX) StopListening();
            else if (assist)
            {   // stop by itself once you stop talking
                if (sound.micLevel > .02f) { lastLoud = t; heardSpeech = true; }
                if (heardSpeech && t - lastLoud > 1300) StopListening();
                else if (!heardSpeech && t - recStart > 6000) StopListening();
            }
        }
        if (mode == Face.TALKING && !TalkingNow() && t - sayAt > 400) { mode = Face.IDLE; sound.StopVoice(); textUntil = t + 6000; }
        if (textUntil > 0 && t > textUntil && mode == Face.IDLE) { text = ""; textUntil = 0; }   // done talking: words go away
        long every = sleepUntil > 0 && t > sleepUntil ? 20000 : 180000;
        if (mode == Face.SLEEPING && t - lastCheck > every) CheckNap();
        if (wakeJoyAt > 0 && t >= wakeJoyAt) { wakeJoyAt = 0; face.Feel(Face.JOY, 2500, t); ShowWords("I'm back! Brain fully recharged.", 0); }
        CheckWeather(t);
        if (t > nextUpdate) { nextUpdate = t + 6 * 3600 * 1000L; CheckUpdate(); }

        // he looks at your mouse while you move it
        var c = Cursor.Position;
        if (c != lastCursor) { lastCursor = c; lookUntil = t + 2500; }
        face.padOn = pressing || t < lookUntil;
        if (face.padOn)
        {
            var scr = Screen.FromControl(this).Bounds;
            float fx = Left + Width / 2f, fy = Top + Height * .4f;
            face.padX = Math.Max(-1, Math.Min(1, (c.X - fx) / (scr.Width * .4f))) * 34;
            face.padY = Math.Max(-1, Math.Min(1, (c.Y - fy) / (scr.Height * .4f))) * 14;
        }
    }

    void Frame()
    {
        long t = Now;
        float dt = lastFrame == 0 ? 16 : Math.Min(50, t - lastFrame); lastFrame = t;
        Tick(t);
        face.mode = mode;
        face.voiceLevel = set.voice == 1 ? (winTalking ? Math.Abs((float)(Math.Sin(t / 85.0) * Math.Sin(t / 230.0))) * .11f : 0) : sound.VoiceLevel();
        face.micLevel = sound.micLevel;
        face.Update(t, dt);
        if (Visible) Invalidate();
        timer.Interval = Visible ? 15 : 250;
    }

    Font wordsFont, hintFont; float wordsPx = -1, hintPx = -1;
    protected override void OnPaint(PaintEventArgs e)
    {
        var g = e.Graphics;
        g.SmoothingMode = SmoothingMode.AntiAlias;
        g.TextRenderingHint = TextRenderingHint.AntiAliasGridFit;
        g.Clear(Face.BG);
        long t = Now;
        float w = ClientSize.Width, h = ClientSize.Height;
        float dt = 16;

        // with words on screen his face scoots up and gets smaller, like the website
        bool hasWords = text != "" || mode == Face.LISTENING;
        float big = Math.Min(w * .9f / 400, h * .6f / 250), small = big * .62f;
        if (sNow < 0) sNow = big;
        sNow += ((hasWords ? small : big) - sNow) * Math.Min(1, dt / 80);
        float k = (big - sNow) / (big - small);
        float centerY = h * (.46f - .2f * k);
        face.Draw(g, w / 2, centerY - 128 * sNow, sNow, t);

        float textTop = centerY + 110 * sNow + 6 * ui, wrap = w * .86f;
        var tint = Face.COLORS[set.color];
        if (mode == Face.LISTENING) DrawWords(g, assist ? "listening... stops when you do" : "listening... let go when you're done", Face.DIM, textTop, wrap, h, .8f);
        else if (text != "") DrawWords(g, ShownText(t), tint, textTop, wrap, h, 1);
        else if (!set.clean && !face.Booting(t))
        {   // clock, date and weather under his face, like the website
            string line = DateTime.Now.ToString("h:mm tt · dddd, MMMM d", CultureInfo.InvariantCulture).ToLowerInvariant();
            string w2 = hovering ? (set.tapTalk ? "click to talk · " : "hold to talk · ") + HOTKEY
                : set.placeName == "" ? "right click > weather city" : weather == "" ? set.placeName : weather;
            Hint(g, line + "\n" + w2, w, h);
        }
        else if (hovering && mode == Face.IDLE && !face.Booting(t)) Hint(g, (set.tapTalk ? "click to talk · " : "hold to talk · ") + HOTKEY, w, h);
    }

    void Hint(Graphics g, string s, float w, float h)
    {
        float px = Math.Max(10, Math.Min(w, h) / 20);
        if (hintFont == null || hintPx != px) { if (hintFont != null) hintFont.Dispose(); hintFont = new Font("Segoe UI", px, GraphicsUnit.Pixel); hintPx = px; }
        using (var b = new SolidBrush(Face.DIM))
        using (var f = new StringFormat { Alignment = StringAlignment.Center, LineAlignment = StringAlignment.Far })
            g.DrawString(s, hintFont, b, new RectangleF(0, 0, w, h - 10 * ui), f);
    }
    void DrawWords(Graphics g, string s, Color c, float top, float wrap, float h, float scale)
    {
        float room = h - top - 6 * ui;
        float px = Math.Max(11, Math.Min(ClientSize.Width, h) / 13f) * scale;
        using (var f = new StringFormat { Alignment = StringAlignment.Center })
        {
            // the whole answer has to fit, so size the font for all of it (not just the words shown so far)
            string full = text == said && s != "" ? text : s;
            for (; px > 9; px -= 1)
            {
                if (wordsFont == null || wordsPx != px) { if (wordsFont != null) wordsFont.Dispose(); wordsFont = new Font("Segoe UI", px, GraphicsUnit.Pixel); wordsPx = px; }
                if (g.MeasureString(full, wordsFont, (int)wrap, f).Height <= room) break;
            }
            using (var b = new SolidBrush(c)) g.DrawString(s, wordsFont, b, new RectangleF((ClientSize.Width - wrap) / 2, top, wrap, room + 40), f);
        }
    }
}

// a tiny dark box for typing
// first launch: "how should robo sound?". clicking one picks it and plays it
static class VoicePicker
{
    public static void Ask(IWin32Window owner, int current, Action<int> pick, Action<string> sample)
    {
        using (var f = new Form())
        {
            float ui; using (var g = f.CreateGraphics()) ui = g.DpiX / 96f;
            Func<int, int> px = n => (int)(n * ui);
            f.Text = "robo"; f.FormBorderStyle = FormBorderStyle.FixedDialog; f.MaximizeBox = f.MinimizeBox = false;
            f.StartPosition = FormStartPosition.CenterScreen; f.TopMost = true; f.ShowInTaskbar = false;
            f.BackColor = Face.BG; f.ForeColor = Face.COLORS[0]; f.Font = new Font("Segoe UI", 10f);
            f.ClientSize = new Size(px(380), px(250));
            var title = new Label { Text = "how should robo sound?", Font = new Font("Segoe UI", 12f, FontStyle.Bold), Left = px(16), Top = px(12), AutoSize = true };
            string[] names = { "\u25B6  his real voice", "\u25B6  windows' voice" };
            string[] notes = { "same on every device. uses up your daily chats faster", "free and instant, but kind of robotic" };
            string[] lines = { "This is my real voice. It sounds the same everywhere.", "This is the Windows voice. It's free and instant." };
            var opts = new Button[2];
            Action mark = () => { for (int i = 0; i < 2; i++) opts[i].BackColor = i == current ? Color.FromArgb(0x14, 0x3A, 0x2C) : Face.BG; };
            for (int i = 0; i < 2; i++)
            {
                int k = i;
                var b = new Button { Text = names[i] + "\n" + notes[i], TextAlign = ContentAlignment.MiddleLeft, Left = px(16), Top = px(48 + i * 62), Width = px(348), Height = px(54),
                                     FlatStyle = FlatStyle.Flat, ForeColor = Face.COLORS[0], Font = new Font("Segoe UI", 9.5f), Padding = new Padding(px(6), 0, 0, 0) };
                b.FlatAppearance.BorderColor = Color.FromArgb(0x3A, 0x8A, 0x66);
                b.Click += (s, e) => { current = k; pick(k); mark(); sample(lines[k]); };
                opts[i] = b;
            }
            mark();
            var ok = new Button { Text = "sounds good", DialogResult = DialogResult.OK, Left = px(16), Top = px(180), Width = px(348), Height = px(34),
                                  FlatStyle = FlatStyle.Flat, BackColor = Face.COLORS[0], ForeColor = Face.BG, Font = new Font("Segoe UI", 10f, FontStyle.Bold) };
            ok.FlatAppearance.BorderSize = 0;
            var note = new Label { Text = "click one to hear it. change it later: right click him > voice", Left = px(16), Top = px(222), AutoSize = true, ForeColor = Face.DIM, Font = new Font("Segoe UI", 8.5f) };
            f.Controls.AddRange(new Control[] { title, opts[0], opts[1], ok, note });
            f.AcceptButton = ok;
            f.ShowDialog(owner);
        }
    }
}

static class Prompt
{
    public static string Ask(IWin32Window owner, string title, string label, string value)
    {
        using (var f = new Form())
        {
            float ui; using (var g = f.CreateGraphics()) ui = g.DpiX / 96f;
            f.Text = title; f.FormBorderStyle = FormBorderStyle.FixedDialog; f.MaximizeBox = f.MinimizeBox = false;
            f.StartPosition = FormStartPosition.CenterScreen; f.TopMost = true; f.ShowInTaskbar = false;
            f.BackColor = Face.BG; f.ForeColor = Face.DIM; f.Font = new Font("Segoe UI", 10f);
            f.ClientSize = new Size((int)(340 * ui), (int)(110 * ui));
            var l = new Label { Text = label, Left = (int)(14 * ui), Top = (int)(12 * ui), AutoSize = true };
            var tb = new TextBox { Text = value, Left = (int)(14 * ui), Top = (int)(36 * ui), Width = (int)(312 * ui), BackColor = Color.FromArgb(0x12, 0x1A, 0x1D), ForeColor = Color.White, BorderStyle = BorderStyle.FixedSingle };
            var ok = new Button { Text = "ok", DialogResult = DialogResult.OK, Left = (int)(246 * ui), Top = (int)(70 * ui), Width = (int)(80 * ui), Height = (int)(28 * ui), FlatStyle = FlatStyle.Flat, BackColor = Face.COLORS[0], ForeColor = Face.BG };
            ok.FlatAppearance.BorderSize = 0;
            f.Controls.AddRange(new Control[] { l, tb, ok });
            f.AcceptButton = ok;
            return f.ShowDialog(owner) == DialogResult.OK ? tb.Text : null;
        }
    }
}
