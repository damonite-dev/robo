package com.damonite.robo;

// his ears (the phone mic, 16k mono) and his voice (16k mono pcm from the worker)
import android.media.AudioAttributes;
import android.media.AudioFormat;
import android.media.AudioRecord;
import android.media.AudioTrack;
import android.media.MediaRecorder;
import java.util.Arrays;

final class Sound {
    static final int RATE = 16000, MAX = RATE * 10;   // 10s max per question

    // ---------- ears ----------
    private AudioRecord rec;
    private Thread recThread;
    private final short[] heard = new short[MAX];
    private volatile int n;
    private volatile boolean recording;
    volatile float micLevel;

    boolean startMic() {
        stopMic();
        int min = AudioRecord.getMinBufferSize(RATE, AudioFormat.CHANNEL_IN_MONO, AudioFormat.ENCODING_PCM_16BIT);
        try {
            rec = new AudioRecord(MediaRecorder.AudioSource.VOICE_RECOGNITION, RATE, AudioFormat.CHANNEL_IN_MONO, AudioFormat.ENCODING_PCM_16BIT, Math.max(min, RATE));
        } catch (Exception e) { rec = null; return false; }   // no permission
        if (rec.getState() != AudioRecord.STATE_INITIALIZED) { rec.release(); rec = null; return false; }
        n = 0; micLevel = 0; recording = true;
        try { rec.startRecording(); } catch (Exception e) { rec.release(); rec = null; return false; }
        final AudioRecord r = rec;
        recThread = new Thread(new Runnable() { public void run() {
            short[] buf = new short[512];
            while (recording) {
                int k = r.read(buf, 0, buf.length);
                if (k <= 0) continue;
                float sum = 0;
                for (int i = 0; i < k; i++) sum += Math.abs(buf[i] / 32768f);
                micLevel = micLevel * .6f + sum / k * .4f;
                int c = Math.min(k, MAX - n);
                if (c > 0) { System.arraycopy(buf, 0, heard, n, c); n += c; }
            }
        } }, "robo-mic");
        recThread.start();
        return true;
    }
    boolean micOn() { return rec != null; }
    int heardSamples() { return n; }
    short[] stopMic() {   // returns what it heard
        if (rec == null) return new short[0];
        recording = false;
        try { recThread.join(600); } catch (InterruptedException e) { }
        try { rec.stop(); } catch (Exception e) { }
        rec.release(); rec = null; micLevel = 0;
        return Arrays.copyOf(heard, n);
    }

    // ---------- voice ----------
    private AudioTrack track;
    private short[] playing;

    boolean play(short[] pcm) {
        stopVoice();
        if (pcm == null || pcm.length == 0) return false;
        try {
            track = new AudioTrack.Builder()
                .setAudioAttributes(new AudioAttributes.Builder().setUsage(AudioAttributes.USAGE_MEDIA).setContentType(AudioAttributes.CONTENT_TYPE_SPEECH).build())
                .setAudioFormat(new AudioFormat.Builder().setSampleRate(RATE).setEncoding(AudioFormat.ENCODING_PCM_16BIT).setChannelMask(AudioFormat.CHANNEL_OUT_MONO).build())
                .setTransferMode(AudioTrack.MODE_STATIC)
                .setBufferSizeInBytes(pcm.length * 2)
                .build();
            track.write(pcm, 0, pcm.length);
            track.play();
            playing = pcm;
            return true;
        } catch (Exception e) { stopVoice(); return false; }
    }
    private int pos() { try { return track == null ? 0 : track.getPlaybackHeadPosition(); } catch (Exception e) { return 0; } }
    boolean talking() { return track != null && playing != null && pos() < playing.length && track.getPlayState() == AudioTrack.PLAYSTATE_PLAYING; }
    float voiceLevel() {   // how loud he is right now, for his mouth
        if (!talking()) return 0;
        int p = pos(), end = Math.min(p + 400, playing.length);
        float sum = 0;
        for (int i = p; i < end; i++) sum += Math.abs(playing[i] / 32768f);
        return end > p ? sum / (end - p) : 0;
    }
    void stopVoice() {
        if (track != null) { try { track.stop(); } catch (Exception e) { } track.release(); track = null; }
        playing = null;
    }

    // the power-on chime (same notes as the website)
    static short[] chime() {
        int len = RATE * 6 / 10; float[] mix = new float[len];
        float[] notes = { 392, 523, 659, 1047 };
        for (int i = 0; i < 4; i++) {
            int at = i * RATE * 75 / 1000;
            float l = i == 3 ? .35f : .12f, amp = i == 3 ? .30f : .22f;
            for (int k = 0; k < (int) (l * RATE) && at + k < len; k++) {
                float s = k / (float) RATE, ph = s * notes[i];
                float wave = i == 3 ? (float) Math.sin(ph * 2 * Math.PI) : 4 * Math.abs(ph - (float) Math.floor(ph) - .5f) - 1;
                float env = s < .012f ? s / .012f : (float) Math.exp(-(s - .012f) / l * 6.9f);
                mix[at + k] += wave * env * amp;
            }
        }
        short[] out = new short[len];
        for (int i = 0; i < len; i++) out[i] = (short) Math.max(-32768, Math.min(32767, mix[i] * 32767));
        return out;
    }
}
