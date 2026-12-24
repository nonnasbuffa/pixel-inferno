// the small java part of the android game: the keyboard window, the internet and a safe place for the sign in.
// the game itself is c++ (src/main.cpp), phone.cpp calls the functions here
package com.pixelinferno.game;

import android.app.AlertDialog;
import android.app.NativeActivity;
import android.media.AudioManager;
import android.os.Bundle;
import android.security.keystore.KeyGenParameterSpec;
import android.security.keystore.KeyProperties;
import android.text.InputFilter;
import android.text.InputType;
import android.view.View;
import android.view.WindowManager;
import android.view.inputmethod.EditorInfo;
import android.widget.EditText;
import android.widget.FrameLayout;
import java.io.ByteArrayOutputStream;
import java.io.DataInputStream;
import java.io.InputStream;
import java.io.OutputStream;
import java.net.HttpURLConnection;
import java.net.Socket;
import java.net.URL;
import java.security.KeyStore;
import java.util.Arrays;
import javax.crypto.Cipher;
import javax.crypto.KeyGenerator;
import javax.crypto.SecretKey;
import javax.crypto.spec.GCMParameterSpec;
import javax.net.ssl.SSLSocket;
import javax.net.ssl.SSLSocketFactory;

public class Game extends NativeActivity {
    private String written; private boolean asking;

    @Override protected void onCreate(Bundle b) {
        super.onCreate(b); setVolumeControlStream(AudioManager.STREAM_MUSIC);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON); hideBars();
    }
    @Override public void onWindowFocusChanged(boolean has) { super.onWindowFocusChanged(has); if (has) hideBars(); }
    private void hideBars() {
        getWindow().getDecorView().setSystemUiVisibility(View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION | View.SYSTEM_UI_FLAG_FULLSCREEN
            | View.SYSTEM_UI_FLAG_LAYOUT_STABLE | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN);
    }

    // a window with the keyboard
    public void ask(final String title, final String text, final int kind) {
        runOnUiThread(new Runnable() { public void run() {
            if (asking || isFinishing()) return; asking = true;
            final EditText e = new EditText(Game.this); e.setSingleLine(true); e.setImeOptions(EditorInfo.IME_ACTION_DONE | EditorInfo.IME_FLAG_NO_EXTRACT_UI);
            e.setInputType(kind == 1 ? InputType.TYPE_CLASS_NUMBER : InputType.TYPE_CLASS_TEXT | (kind == 2 ? InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS : InputType.TYPE_TEXT_VARIATION_EMAIL_ADDRESS)); e.setFilters(new InputFilter[]{ new InputFilter.LengthFilter(100) }); e.setText(text); e.setSelection(e.length());
            FrameLayout box = new FrameLayout(Game.this); int p = (int)(20*getResources().getDisplayMetrics().density); box.setPadding(p, 0, p, 0); box.addView(e);
            final AlertDialog d = new AlertDialog.Builder(Game.this).setTitle(title).setView(box).setPositiveButton("ok", (w, k) -> { synchronized (Game.this) { written = e.getText().toString(); } }).setNegativeButton("cancel", null).create();
            d.setOnDismissListener(w -> asking = false); e.setOnEditorActionListener((v, a, ev) -> { d.getButton(AlertDialog.BUTTON_POSITIVE).performClick(); return true; });
            d.getWindow().setSoftInputMode(WindowManager.LayoutParams.SOFT_INPUT_STATE_VISIBLE); d.show(); e.requestFocus();
        } });
    }
    public synchronized String answer() { String s = written; written = null; return s; }

    // one message to the server. the answer is "200" and then the text. no connection: null
    public static byte[] send(String method, String url, String[] headers, byte[] body) {
        HttpURLConnection c = null;
        try {
            c = (HttpURLConnection)new URL(url).openConnection(); c.setInstanceFollowRedirects(false); c.setUseCaches(false); c.setConnectTimeout(6000); c.setReadTimeout(15000); c.setRequestMethod(method);
            for (String h : headers) { int k = h.indexOf(':'); if (k > 0) c.setRequestProperty(h.substring(0, k).trim(), h.substring(k + 1).trim()); }
            if (body.length > 0) { c.setDoOutput(true); c.setFixedLengthStreamingMode(body.length); c.getOutputStream().write(body); }
            int status = c.getResponseCode(); ByteArrayOutputStream o = new ByteArrayOutputStream(); o.write(String.format(java.util.Locale.US, "%03d", status).getBytes("UTF-8"));
            InputStream in = status >= 400 ? c.getErrorStream() : c.getInputStream(); if (in != null) { byte[] b = new byte[65536]; for (int n; (n = in.read(b)) > 0; ) { o.write(b, 0, n); if (o.size() > 32000000) return null; } }
            return o.toByteArray();
        } catch (Throwable e) { return null; } finally { if (c != null) c.disconnect(); }
    }

    // the line that stays open for playing with friends: a small websocket (only text)
    private static volatile Line line;
    static final class Line extends Thread {
        final String url; volatile int state = 1; volatile Socket s; OutputStream o; final java.util.ArrayDeque<byte[]> in = new java.util.ArrayDeque<>(); final java.util.concurrent.LinkedBlockingQueue<byte[]> out = new java.util.concurrent.LinkedBlockingQueue<>(2000); final java.security.SecureRandom r = new java.security.SecureRandom();
        Line(String u) { url = u; setDaemon(true); }
        void end() { state = 0; try { if (s != null) s.close(); } catch (Throwable e) {} out.offer(new byte[0]); }
        synchronized void frame(int op, byte[] d) throws Exception {
            int n = d.length, h = n < 126 ? 2 : n < 65536 ? 4 : 10; byte[] f = new byte[h + 4 + n], m = new byte[4]; r.nextBytes(m); f[0] = (byte)(128 | op); f[1] = (byte)(128 | (h == 2 ? n : h == 4 ? 126 : 127)); for (int k = 2; k < h; k++) f[k] = (byte)((long)n >> 8*(h - 1 - k));
            System.arraycopy(m, 0, f, h, 4); for (int k = 0; k < n; k++) f[h + 4 + k] = (byte)(d[k] ^ m[k & 3]); o.write(f); o.flush();
        }
        @Override public void run() {
            try {
                boolean safe = url.startsWith("wss://"); if (!safe && !url.startsWith("ws://127.0.0.1:")) { end(); return; } java.net.URI u = new java.net.URI(url); int port = u.getPort() > 0 ? u.getPort() : 443; Socket t = new Socket(); s = t; t.connect(new java.net.InetSocketAddress(u.getHost(), port), 6000);
                if (safe) { SSLSocket q = (SSLSocket)((SSLSocketFactory)SSLSocketFactory.getDefault()).createSocket(t, u.getHost(), port, true); s = q; q.setSoTimeout(10000); q.startHandshake(); if (!javax.net.ssl.HttpsURLConnection.getDefaultHostnameVerifier().verify(u.getHost(), q.getSession())) { end(); return; } }
                s.setTcpNoDelay(true); s.setSoTimeout(10000); o = s.getOutputStream(); DataInputStream i = new DataInputStream(new java.io.BufferedInputStream(s.getInputStream(), 65536)); byte[] k = new byte[16]; r.nextBytes(k); String key = android.util.Base64.encodeToString(k, android.util.Base64.NO_WRAP);
                o.write(("GET " + u.getRawPath() + (u.getRawQuery() == null ? "" : "?" + u.getRawQuery()) + " HTTP/1.1\r\nHost: " + u.getHost() + (safe ? "" : ":" + port) + "\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Key: " + key + "\r\nSec-WebSocket-Version: 13\r\n\r\n").getBytes("UTF-8")); o.flush();
                StringBuilder head = new StringBuilder(); while (head.length() < 16000 && head.indexOf("\r\n\r\n") < 0) head.append((char)i.readUnsignedByte()); if (!head.toString().startsWith("HTTP/1.1 101")) { end(); return; }
                s.setSoTimeout(70000); if (state == 0) { end(); return; } state = 2; Thread w = new Thread() { @Override public void run() { try { while (state == 2) { byte[] d = out.take(); if (d.length > 0) frame(1, d); } } catch (Throwable e) { end(); } } }; w.setDaemon(true); w.start();
                ByteArrayOutputStream all = new ByteArrayOutputStream(); while (state == 2) { int a = i.readUnsignedByte(), b = i.readUnsignedByte(); long n = b & 127; if (n == 126) n = i.readUnsignedShort(); else if (n == 127) n = i.readLong(); if (n < 0 || n > 2000000) break; byte[] m = null; if ((b & 128) != 0) { m = new byte[4]; i.readFully(m); } byte[] d = new byte[(int)n]; i.readFully(d); if (m != null) for (int j = 0; j < d.length; j++) d[j] ^= m[j & 3];
                    int op = a & 15; if (op == 8) break; if (op == 9) { frame(10, d); continue; } if (op == 10) continue; all.write(d, 0, d.length); if (all.size() > 2000000) break; if ((a & 128) != 0) { synchronized (in) { if (in.size() < 4000) in.add(all.toByteArray()); } all.reset(); } }
            } catch (Throwable e) {} end();
        }
    }
    public static void lineOpen(String url) { lineClose(); Line l = new Line(url); line = l; l.start(); }
    public static void lineSend(byte[] t) { Line l = line; if (l != null && l.state == 2 && t.length > 0) l.out.offer(t); }
    public static byte[] lineRead() { Line l = line; if (l == null) return null; synchronized (l.in) { return l.in.poll(); } }
    public static int lineState() { Line l = line; return l == null ? 0 : l.state; }
    public static void lineClose() { final Line l = line; line = null; if (l == null) return; new Thread() { @Override public void run() { try { for (int k = 0; k < 20 && l.state == 2 && !l.out.isEmpty(); k++) sleep(20); sleep(40); } catch (Throwable e) {} l.end(); } }.start(); } // the last words still go out

    // the sign in is locked with a key that only this app on this phone has
    private static SecretKey key() throws Exception {
        KeyStore s = KeyStore.getInstance("AndroidKeyStore"); s.load(null); SecretKey k = (SecretKey)s.getKey("signin", null); if (k != null) return k;
        KeyGenerator g = KeyGenerator.getInstance(KeyProperties.KEY_ALGORITHM_AES, "AndroidKeyStore");
        g.init(new KeyGenParameterSpec.Builder("signin", KeyProperties.PURPOSE_ENCRYPT | KeyProperties.PURPOSE_DECRYPT).setBlockModes(KeyProperties.BLOCK_MODE_GCM).setEncryptionPaddings(KeyProperties.ENCRYPTION_PADDING_NONE).build()); return g.generateKey();
    }
    public static byte[] lock(byte[] d, boolean close) {
        try {
            Cipher c = Cipher.getInstance("AES/GCM/NoPadding");
            if (close) { c.init(Cipher.ENCRYPT_MODE, key()); byte[] iv = c.getIV(), z = c.doFinal(d), r = new byte[1 + iv.length + z.length]; r[0] = (byte)iv.length; System.arraycopy(iv, 0, r, 1, iv.length); System.arraycopy(z, 0, r, 1 + iv.length, z.length); return r; }
            int n = d[0]; c.init(Cipher.DECRYPT_MODE, key(), new GCMParameterSpec(128, Arrays.copyOfRange(d, 1, 1 + n))); return c.doFinal(d, 1 + n, d.length - 1 - n);
        } catch (Throwable e) { return null; }
    }
    public void quit() { runOnUiThread(new Runnable() { public void run() { finishAndRemoveTask(); } }); }
}
