package com.vaultsemplice.drop;

import android.app.Notification;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.app.PendingIntent;
import android.app.Service;
import android.content.Context;
import android.content.Intent;
import android.content.pm.ServiceInfo;
import android.net.wifi.WifiManager;
import android.os.IBinder;
import android.os.PowerManager;

import org.json.JSONArray;
import org.json.JSONObject;

/** Keeps the phone awake while files travel, and shows how far they are. */
public final class Keep extends Service {
    private PowerManager.WakeLock power;
    private WifiManager.WifiLock wifi;

    private static Notification.Builder note(Context c, String channel) {
        NotificationManager m = c.getSystemService(NotificationManager.class);
        boolean it = Core.state.optString("lang").equals("it");
        m.createNotificationChannel(new NotificationChannel("going", it ? "Trasferimenti in corso" : "Transfers in progress", NotificationManager.IMPORTANCE_LOW));
        m.createNotificationChannel(new NotificationChannel("news", it ? "Richieste e file arrivati" : "Requests and files received", NotificationManager.IMPORTANCE_HIGH));
        return new Notification.Builder(c, channel).setSmallIcon(R.drawable.note).setColor(0xff1f5eff)
            .setContentIntent(PendingIntent.getActivity(c, 0, new Intent(c, MainActivity.class).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK), PendingIntent.FLAG_IMMUTABLE));
    }
    private static Notification going(Context c) {
        boolean it = Core.state.optString("lang").equals("it");
        int n = Core.state.optInt("busy");
        double sum = 0;
        int bars = 0;
        JSONArray cards = Core.state.optJSONArray("cards");
        for (int i = 0; cards != null && i < cards.length(); i++) { JSONObject x = cards.optJSONObject(i); if (!x.isNull("bar") && x.has("bar")) { sum += x.optDouble("bar"); bars++; } }
        return note(c, "going").setContentTitle(it ? (n == 1 ? "Un trasferimento in corso" : n + " trasferimenti in corso") : (n == 1 ? "One transfer in progress" : n + " transfers in progress"))
            .setOngoing(true).setOnlyAlertOnce(true).setProgress(100, bars == 0 ? 0 : (int) (100 * sum / bars), bars == 0).build();
    }
    private static long last;
    static void update(Context c) {
        if (System.currentTimeMillis() - last < 1000) return;
        last = System.currentTimeMillis();
        c.getSystemService(NotificationManager.class).notify(1, going(c));
    }
    static void notice(Context c, String title, String body) {
        c.getSystemService(NotificationManager.class).notify(2, note(c, "news").setContentTitle(title).setContentText(body).setStyle(new Notification.BigTextStyle().bigText(body)).setAutoCancel(true).build());
    }

    @Override public int onStartCommand(Intent i, int flags, int id) {
        startForeground(1, going(this), ServiceInfo.FOREGROUND_SERVICE_TYPE_DATA_SYNC);
        if (power == null) {
            power = getSystemService(PowerManager.class).newWakeLock(PowerManager.PARTIAL_WAKE_LOCK, "VaultDrop:files");
            power.acquire(6 * 3600_000L);
            wifi = getSystemService(WifiManager.class).createWifiLock(WifiManager.WIFI_MODE_FULL_LOW_LATENCY, "VaultDrop:files");
            wifi.acquire();
        }
        return START_NOT_STICKY;
    }
    /** Android gives a few hours a day to this kind of work, then asks to stop. */
    @Override public void onTimeout(int id, int type) { stopSelf(); }
    @Override public void onDestroy() {
        if (power != null && power.isHeld()) power.release();
        if (wifi != null && wifi.isHeld()) wifi.release();
        getSystemService(NotificationManager.class).cancel(1);
        super.onDestroy();
    }
    @Override public IBinder onBind(Intent i) { return null; }
}
