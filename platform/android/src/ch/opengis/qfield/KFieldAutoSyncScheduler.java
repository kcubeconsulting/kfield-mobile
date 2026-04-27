/**
 * KFieldAutoSyncScheduler.java
 *
 * kField addition — schedules / cancels the periodic Wi-Fi auto-sync job
 * via Android WorkManager. Called from C++ AutoSyncManager.updateBackgroundSchedule()
 * via JNI whenever the user toggles the "Sync automatically when on Wi-Fi"
 * setting or changes the frequency.
 *
 * Copyright (c) 2026 kCube Consultancy Services Pvt. Ltd.
 * Licensed under GPL-2.0-or-later (see kField LICENSE).
 */
package ch.opengis.qfield;

import android.content.Context;
import android.util.Log;
import androidx.work.Constraints;
import androidx.work.ExistingPeriodicWorkPolicy;
import androidx.work.NetworkType;
import androidx.work.PeriodicWorkRequest;
import androidx.work.WorkManager;
import java.util.concurrent.TimeUnit;

public class KFieldAutoSyncScheduler {

    private static final String TAG = "KFieldAutoSyncScheduler";

    /**
     * The unique work name. Reusing the same name across enqueues lets us
     * use REPLACE policy to swap out an existing schedule (e.g. when the
     * user changes the frequency dropdown).
     */
    public static final String WORK_NAME = "kfield_auto_sync";

    /**
     * Registers (or replaces) the periodic worker. Constraints enforce
     * unmetered-Wi-Fi only — mobile hotspots and cellular are excluded
     * automatically.
     *
     * @param context  any Context (we use applicationContext internally)
     * @param frequencyMinutes 15, 30, or 120 (clamped to >=15 by Android)
     */
    public static void enable(Context context, int frequencyMinutes) {
        if (context == null) {
            Log.w(TAG, "enable called with null context");
            return;
        }
        // Android enforces a 15-minute minimum on PeriodicWorkRequest.
        if (frequencyMinutes < 15) {
            frequencyMinutes = 15;
        }

        Constraints constraints = new Constraints.Builder()
            .setRequiredNetworkType(NetworkType.UNMETERED)
            // Officers' captured data is more important than 5% battery
            // savings on a low-battery day.
            .setRequiresBatteryNotLow(false)
            .setRequiresCharging(false)
            .build();

        PeriodicWorkRequest request = new PeriodicWorkRequest.Builder(
                KFieldAutoSyncWorker.class,
                frequencyMinutes, TimeUnit.MINUTES)
            .setConstraints(constraints)
            .build();

        WorkManager.getInstance(context.getApplicationContext())
            .enqueueUniquePeriodicWork(
                WORK_NAME,
                ExistingPeriodicWorkPolicy.UPDATE,
                request);

        Log.i(TAG, "Auto-sync enabled (every " + frequencyMinutes + " min)");
    }

    /**
     * Cancels any pending periodic work. Called when the user toggles
     * the setting OFF.
     */
    public static void disable(Context context) {
        if (context == null) {
            Log.w(TAG, "disable called with null context");
            return;
        }
        WorkManager.getInstance(context.getApplicationContext())
            .cancelUniqueWork(WORK_NAME);
        Log.i(TAG, "Auto-sync disabled");
    }
}
