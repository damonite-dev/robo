// talking to robo's brain (the cloudflare worker). same api as every other device:
// POST /ask with a wav (or {"text"} when typed) -> {heard, say} or {tired, backIn}; POST /speak?pcm=1 -> his voice as 16k mono pcm.
using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Net;
using System.Text;
using System.Web.Script.Serialization;

static class Brain
{
    public const string HOST = "https://robo.damonite.com";
    const string DEVICE = "Windows PC";
    static readonly JavaScriptSerializer js = new JavaScriptSerializer();

    static Brain() { ServicePointManager.SecurityProtocol = (SecurityProtocolType)3072; }   // tls 1.2

    public sealed class Reply { public int status = -1; public byte[] body; }

    public static Reply Http(string path, string ctype, byte[] body, string[] headers, int timeoutMs)
    {
        var r = new Reply();
        try
        {
            var c = (HttpWebRequest)WebRequest.Create(path.StartsWith("http") ? path : HOST + path);
            c.Timeout = timeoutMs; c.ReadWriteTimeout = timeoutMs;
            c.UserAgent = "robo-windows/1.0";
            c.Headers["X-Robo-Device"] = DEVICE;
            if (headers != null) for (int i = 0; i + 1 < headers.Length; i += 2) c.Headers[headers[i]] = headers[i + 1];
            if (body != null)
            {
                c.Method = "POST"; c.ContentType = ctype; c.ContentLength = body.Length;
                using (var o = c.GetRequestStream()) o.Write(body, 0, body.Length);
            }
            HttpWebResponse resp;
            try { resp = (HttpWebResponse)c.GetResponse(); }
            catch (WebException e) { resp = e.Response as HttpWebResponse; if (resp == null) throw; }
            using (resp)
            {
                r.status = (int)resp.StatusCode;
                using (var s = resp.GetResponseStream()) using (var m = new MemoryStream()) { s.CopyTo(m); r.body = m.ToArray(); }
            }
        }
        catch (Exception) { r.status = -1; }
        return r;
    }

    public static Dictionary<string, object> Json(byte[] b)
    {
        try { return (b == null ? null : js.DeserializeObject(Encoding.UTF8.GetString(b)) as Dictionary<string, object>) ?? new Dictionary<string, object>(); }
        catch (Exception) { return new Dictionary<string, object>(); }
    }
    static string Str(Dictionary<string, object> j, string k) { object v; return j.TryGetValue(k, out v) && v != null ? Convert.ToString(v, CultureInfo.InvariantCulture) : ""; }
    static bool Bool(Dictionary<string, object> j, string k) { object v; return j.TryGetValue(k, out v) && v is bool && (bool)v; }
    static double Num(Dictionary<string, object> j, string k) { object v; try { return j.TryGetValue(k, out v) && v != null ? Convert.ToDouble(v, CultureInfo.InvariantCulture) : 0; } catch (Exception) { return 0; } }
    static string Enc(object o) { return js.Serialize(o); }

    // is he napping? (free, uses no ai)
    public sealed class Tags { public bool ok, tired; public double backIn; }
    public static Tags GetTags()
    {
        var r = Http("/api/tags", null, null, null, 20000);
        var t = new Tags { ok = r.status == 200 };
        var j = Json(r.body);
        t.tired = t.ok && Bool(j, "tired");
        t.backIn = Num(j, "backIn");
        return t;
    }

    public sealed class Answer { public int status = -1; public string say = "", heard = "", error = ""; public bool tired; public double backIn; public short[] voice; }

    public static Answer Ask(short[] pcm, string lastQ, string lastA, bool withVoice) { return Ask("audio/wav", Wav(pcm), lastQ, lastA, withVoice); }
    public static Answer Ask(string typed, string lastQ, string lastA, bool withVoice)
    {   // typed: skips his ears
        return Ask("application/json", Encoding.UTF8.GetBytes(Enc(new Dictionary<string, object> { { "text", typed } })), lastQ, lastA, withVoice);
    }
    static Answer Ask(string ctype, byte[] body, string lastQ, string lastA, bool withVoice)
    {
        var a = new Answer();
        string now = DateTime.Now.ToString("dddd M/d/yyyy h:mm tt", CultureInfo.InvariantCulture);
        var hdr = new List<string> { "X-Robo-Now", now };
        if (lastQ != "" && lastA != "")
            hdr.AddRange(new[] { "X-Robo-Last", Uri.EscapeDataString(Enc(new Dictionary<string, object> { { "q", lastQ }, { "a", lastA } })) });
        var r = Http("/ask", ctype, body, hdr.ToArray(), 45000);
        a.status = r.status;
        var j = Json(r.body);
        a.say = Str(j, "say"); a.heard = Str(j, "heard"); a.error = Str(j, "error");
        a.tired = Bool(j, "tired"); a.backIn = Num(j, "backIn");
        if (withVoice && a.say != "" && !a.tired) a.voice = Voice(a.say);
        return a;
    }

    // robo's own voice for some words, as 16k pcm (null if it didn't work)
    public static short[] Voice(string text)
    {
        var v = Http("/speak?pcm=1", "application/json", Encoding.UTF8.GetBytes(Enc(new Dictionary<string, object> { { "text", text } })), null, 45000);
        if (v.status != 200 || v.body == null || v.body.Length <= 2000) return null;
        var s = new short[v.body.Length / 2];
        Buffer.BlockCopy(v.body, 0, s, 0, s.Length * 2);
        return s;
    }

    static byte[] Wav(short[] pcm)
    {
        var m = new MemoryStream();
        var w = new BinaryWriter(m);
        w.Write(Encoding.ASCII.GetBytes("RIFF")); w.Write(36 + pcm.Length * 2); w.Write(Encoding.ASCII.GetBytes("WAVEfmt "));
        w.Write(16); w.Write((short)1); w.Write((short)1); w.Write(Sound.RATE); w.Write(Sound.RATE * 2); w.Write((short)2); w.Write((short)16);
        w.Write(Encoding.ASCII.GetBytes("data")); w.Write(pcm.Length * 2);
        foreach (short s in pcm) w.Write(s);
        return m.ToArray();
    }

    // ---------- weather (open-meteo, same as the website) ----------
    public sealed class Place { public string name; public double lat, lon; }
    public static Place Find(string city)
    {   // city or zip -> a place, or null
        try
        {
            var r = Http("https://geocoding-api.open-meteo.com/v1/search?count=1&name=" + Uri.EscapeDataString(city), null, null, null, 15000);
            var j = Json(r.body);
            object res; if (!j.TryGetValue("results", out res)) return null;
            var list = res as object[]; if (list == null || list.Length == 0) return null;
            var p = (Dictionary<string, object>)list[0];
            string admin = Str(p, "admin1");
            return new Place { lat = Num(p, "latitude"), lon = Num(p, "longitude"), name = Str(p, "name") + (admin == "" ? "" : ", " + admin) };
        }
        catch (Exception) { return null; }
    }
    public static string Weather(double lat, double lon)
    {   // "72°F · Clear · H 75 L 58", or null
        try
        {
            var r = Http("https://api.open-meteo.com/v1/forecast?latitude=" + lat.ToString(CultureInfo.InvariantCulture) + "&longitude=" + lon.ToString(CultureInfo.InvariantCulture)
                + "&current=temperature_2m,weather_code&daily=temperature_2m_max,temperature_2m_min&temperature_unit=fahrenheit&timezone=auto&forecast_days=1", null, null, null, 15000);
            var j = Json(r.body);
            var now = (Dictionary<string, object>)j["current"]; var day = (Dictionary<string, object>)j["daily"];
            double hi = Convert.ToDouble(((object[])day["temperature_2m_max"])[0], CultureInfo.InvariantCulture), lo = Convert.ToDouble(((object[])day["temperature_2m_min"])[0], CultureInfo.InvariantCulture);
            return Math.Round(Num(now, "temperature_2m")) + "°F · " + Sky((int)Num(now, "weather_code")) + " · H " + Math.Round(hi) + " L " + Math.Round(lo);
        }
        catch (Exception) { return null; }
    }
    static string Sky(int code)
    {
        if (code == 0) return "Clear";
        if (code <= 2) return "Partly cloudy";
        if (code == 3) return "Cloudy";
        if (code <= 48) return "Foggy";
        if (code <= 67) return "Rainy";
        if (code <= 77) return "Snowy";
        if (code <= 82) return "Showers";
        if (code <= 86) return "Snow showers";
        return "Thunderstorm";
    }

    public static string Clock(double secondsFromNow) { return DateTime.Now.AddSeconds(secondsFromNow).ToString("h:mm tt", CultureInfo.InvariantCulture); }

    // ---------- updates: same as the 3ds/switch, /windows/version + /windows/robo.exe ----------
    public static int LatestBuild()
    {
        var r = Http("/windows/version", null, null, null, 15000);
        int b; return r.status == 200 && r.body != null && int.TryParse(Encoding.ASCII.GetString(r.body).Trim(), out b) ? b : 0;
    }
    public static byte[] LatestExe()
    {
        var r = Http("/windows/robo.exe", null, null, null, 120000);
        return r.status == 200 && r.body != null && r.body.Length > 20000 && r.body[0] == 'M' && r.body[1] == 'Z' ? r.body : null;
    }
}
