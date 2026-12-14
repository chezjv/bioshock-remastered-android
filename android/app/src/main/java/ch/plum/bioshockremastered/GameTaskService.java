package ch.plum.bioshockremastered;

import android.app.Service;
import android.content.Intent;
import android.os.IBinder;

/**
 * Ensures swiping the app away from Android Recents cleanly terminates the native
 * runtime/DXVK process so the next launch starts fresh without needing Force Stop.
 */
public final class GameTaskService extends Service {
    @Override public IBinder onBind(Intent intent) { return null; }
    @Override public int onStartCommand(Intent intent, int flags, int startId) { return START_NOT_STICKY; }
    @Override public void onTaskRemoved(Intent rootIntent) {
        stopSelf();
        android.os.Process.killProcess(android.os.Process.myPid());
    }
}
