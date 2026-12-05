package com.damonite.robo;

// talking to robo's brain (the cloudflare worker). same api as every other device:
// POST /ask with a wav -> {heard, say} or {tired, backIn}; POST /speak?pcm=1 -> his voice as 16k mono pcm.
import java.io.ByteArrayOutputStream;
import java.io.InputStream;
import java.io.OutputStream;
import java.net.HttpURLConnection;
import java.net.URL;
import java.net.URLEncoder;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.nio.charset.StandardCharsets;
import java.text.SimpleDateFormat;
import java.util.Date;
import java.util.Locale;
import org.json.JSONObject;

final class Brain {
    static final String HOST = "https://robo.damonite.com";
    static final String DEVICE = "Android phone";

    static final class Reply { int status = -1; byte[] body; }

    static Reply http(String path, String ctype, byte[] body, String[] headers, int timeoutMs) {
        Reply r = new Reply();
        HttpURLConnection c = null;
        try {
            c = (HttpURLConnection) new URL(HOST + path).openConnection();
            c.setConnectTimeout(10000);
            c.setReadTimeout(timeoutMs);
            c.setRequestProperty("X-Robo-Device", DEVICE);
            c.setRequestProperty("User-Agent", "robo-android/2.0");
            if (headers != null) for (int i = 0; i + 1 < headers.length; i += 2) c.setRequestProperty(headers[i], headers[i + 1]);
            if (body != null) {
                c.setDoOutput(true);
                c.setRequestMethod("POST");
                c.setRequestProperty("Content-Type", ctype);
                c.setFixedLengthStreamingMode(body.length);
                try (OutputStream o = c.getOutputStream()) { o.write(body); }
            }
            r.status = c.getResponseCode();
            InputStream in = r.status >= 400 ? c.getErrorStream() : c.getInputStream();
            if (in != null) try (InputStream i = in) { r.body = readAll(i); }
        } catch (Exception e) {
            r.status = -1;
        } finally {
            if (c != null) c.disconnect();
        }
        return r;
    }

    static byte[] readAll(InputStream in) throws java.io.IOException {
        ByteArrayOutputStream out = new ByteArrayOutputStream();
        byte[] b = new byte[16384];
        for (int n; (n = in.read(b)) > 0; ) out.write(b, 0, n);
        return out.toByteArray();
    }

    static JSONObject json(byte[] b) {
        try { return b == null ? new JSONObject() : new JSONObject(new String(b, StandardCharsets.UTF_8)); } catch (Exception e) { return new JSONObject(); }
    }

    // is he napping? (free, uses no ai)
    static final class Tags { boolean ok, tired; double backIn; }
    static Tags tags() {
        Reply r = http("/api/tags", null, null, null, 20000);
        Tags t = new Tags();
        t.ok = r.status == 200;
        JSONObject j = json(r.body);
        t.tired = t.ok && j.optBoolean("tired");
        t.backIn = j.optDouble("backIn", 0);
        return t;
    }

    static final class Answer { int status = -1; String say = "", heard = "", error = ""; boolean tired; double backIn; short[] voice; }

    // what he hears -> what he says (+ his voice, if voice is on)
    static Answer ask(short[] pcm, int rate, String lastQ, String lastA, boolean withVoice) {
        Answer a = new Answer();
        String now = new SimpleDateFormat("EEEE M/d/yyyy h:mm a", Locale.US).format(new Date());
        String last = null;
        if (!lastQ.isEmpty() && !lastA.isEmpty()) {
            try {
                JSONObject j = new JSONObject(); j.put("q", lastQ); j.put("a", lastA);
                last = URLEncoder.encode(j.toString(), "UTF-8").replace("+", "%20");
            } catch (Exception e) { }
        }
        String[] hdr = last != null ? new String[] { "X-Robo-Now", now, "X-Robo-Last", last } : new String[] { "X-Robo-Now", now };
        Reply r = http("/ask", "audio/wav", wav(pcm, rate), hdr, 45000);
        a.status = r.status;
        JSONObject j = json(r.body);
        a.say = j.optString("say", ""); a.heard = j.optString("heard", ""); a.error = j.optString("error", "");
        a.tired = j.optBoolean("tired"); a.backIn = j.optDouble("backIn", 0);
        if (withVoice && !a.say.isEmpty() && !a.tired) {
            try {
                JSONObject b = new JSONObject(); b.put("text", a.say);
                Reply v = http("/speak?pcm=1", "application/json", b.toString().getBytes(StandardCharsets.UTF_8), null, 45000);
                if (v.status == 200 && v.body != null && v.body.length > 2000) {
                    short[] s = new short[v.body.length / 2];
                    ByteBuffer.wrap(v.body).order(ByteOrder.LITTLE_ENDIAN).asShortBuffer().get(s);
                    a.voice = s;
                }
            } catch (Exception e) { }
        }
        return a;
    }

    static byte[] wav(short[] pcm, int rate) {
        ByteBuffer b = ByteBuffer.allocate(44 + pcm.length * 2).order(ByteOrder.LITTLE_ENDIAN);
        b.put("RIFF".getBytes()).putInt(36 + pcm.length * 2).put("WAVEfmt ".getBytes()).putInt(16).putShort((short) 1).putShort((short) 1)
         .putInt(rate).putInt(rate * 2).putShort((short) 2).putShort((short) 16).put("data".getBytes()).putInt(pcm.length * 2);
        for (short s : pcm) b.putShort(s);
        return b.array();
    }

    static String clock(double secondsFromNow) {
        return new SimpleDateFormat("h:mm a", Locale.US).format(new Date(System.currentTimeMillis() + (long) (secondsFromNow * 1000)));
    }
}
