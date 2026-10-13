package de.openboardgames;

import android.app.Notification;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.app.Service;
import android.content.Intent;
import android.content.pm.ServiceInfo;
import android.os.Build;
import android.os.IBinder;

/**
 * Haelt Prozess und TCP-Verbindung am Leben, solange eine Netzwerkpartie
 * laeuft und der Nutzer in eine andere App wechselt. Der Dienst tut selbst
 * nichts; die Lebenszeichen sendet die native Seite (platform_android.cpp).
 */
public class GameService extends Service {
    private static final String CHANNEL = "partie";

    @Override
    public IBinder onBind(Intent intent) {
        return null;
    }

    @Override
    public void onCreate() {
        super.onCreate();
        NotificationManager nm = getSystemService(NotificationManager.class);
        if (nm.getNotificationChannel(CHANNEL) == null) {
            nm.createNotificationChannel(
                    new NotificationChannel(CHANNEL, "Netzwerkpartie", NotificationManager.IMPORTANCE_LOW));
        }
        Notification n = new Notification.Builder(this, CHANNEL)
                .setContentTitle("Open Boardgames")
                .setContentText("Die Netzwerkpartie läuft im Hintergrund weiter")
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
        // Nicht neu starten lassen: Ohne die Anwendung gibt es nichts zu halten.
        return START_NOT_STICKY;
    }

    @Override
    public void onTaskRemoved(Intent rootIntent) {
        stopSelf();  // App aus der Uebersicht gewischt
    }

    @Override
    public void onDestroy() {
        stopForeground(true);
        super.onDestroy();
    }
}
