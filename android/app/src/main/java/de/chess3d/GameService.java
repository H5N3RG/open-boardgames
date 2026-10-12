package de.chess3d;

import android.app.Notification;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.app.Service;
import android.content.Intent;
import android.content.pm.ServiceInfo;
import android.os.Build;
import android.os.IBinder;

/**
 * Hält Prozess + TCP-Socket bei App-Wechsel am Leben (Termux-Muster),
 * solange eine Netzwerkpartie aktiv ist. Reines Halten: Uhren/Watchdogs
 * regelt die Engine-Karenz, das Brett rendert erst nach Rückkehr weiter.
 */
public class GameService extends Service {
    static final String CHANNEL = "partie";

    @Override
    public IBinder onBind(Intent intent) {
        return null;
    }

    @Override
    public void onCreate() {
        super.onCreate();
        NotificationManager nm = getSystemService(NotificationManager.class);
        if (Build.VERSION.SDK_INT >= 26 && nm.getNotificationChannel(CHANNEL) == null) {
            nm.createNotificationChannel(
                    new NotificationChannel(CHANNEL, "Netzwerkpartie", NotificationManager.IMPORTANCE_LOW));
        }
        Notification n = new Notification.Builder(this, CHANNEL)
                .setContentTitle("3D Schach – Netzwerkpartie")
                .setContentText("Partie läuft im Hintergrund weiter")
                .setSmallIcon(R.drawable.ic_stat_notify)
                .build();
        if (Build.VERSION.SDK_INT >= 29) {
            startForeground(1, n, ServiceInfo.FOREGROUND_SERVICE_TYPE_DATA_SYNC);
        } else {
            startForeground(1, n);
        }
    }

    @Override
    public int onStartCommand(Intent intent, int flags, int startId) {
        // NOT_STICKY: Mit gewischter App sauber sterben statt als Zombie
        // weiterzulaufen (Neustart crasht sonst auf altem Native-State).
        return START_NOT_STICKY;
    }

    @Override
    public void onDestroy() {
        stopForeground(true);
        super.onDestroy();
    }
}
