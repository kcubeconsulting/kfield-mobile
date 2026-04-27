/**
 * KFieldAutoSyncWorker.java
 *
 * kField addition — periodic background worker fired by Android WorkManager
 * when the device is on unmetered Wi-Fi. Performs cheap precondition checks
 * (Wi-Fi still actually unmetered, throttle window passed, signed in,
 * pending changes on disk) then hands off to QFieldCloudService which
 * brings up the Qt runtime and runs the actual sync.
 *
 * Copyright (c) 2026 kCube Consultancy Services Pvt. Ltd.
 * Licensed under GPL-2.0-or-later (see kField LICENSE).
 */
package ch.opengis.qfield;

import android.content.Context;
import android.content.SharedPreferences;
import android.os.Environment;
import android.util.Log;
import androidx.annotation.NonNull;
import androidx.work.Worker;
import androidx.work.WorkerParameters;
import java.io.File;

public class KFieldAutoSyncWorker extends Worker {

    private static final String TAG = "KFieldAutoSyncWorker";

    /**
     * SharedPreferences key the main app updates whenever a successful
     * sync (auto OR manual) finishes. Used to enforce the 15-minute
     * throttle floor across both Java worker and C++ foreground triggers.
     */
    public static final String PREFS_NAME = "kfield_auto_sync_prefs";
    public static final String KEY_LAST_SYNC_AT = "last_auto_sync_at";
    public static final String KEY_AUTH_TOKEN = "cached_auth_token";

    private static final long THROTTLE_MS = 15L * 60L * 1000L;

    public KFieldAutoSyncWorker(@NonNull Context context,
                                @NonNull WorkerParameters params) {
        super(context, params);
    }

    /**
     * Called from C++ QFieldCloudConnection::setToken() via JNI when the
     * user signs in or out. We don't store the actual token here (the C++
     * side keeps it in QgsAuthManager / Android keychain); we just set a
     * marker so the worker can decide whether to wake the Qt service.
     */
    public static void setSignedIn(Context context, String tokenMarker) {
        if (context == null) return;
        SharedPreferences prefs = context.getApplicationContext()
            .getSharedPreferences(PREFS_NAME, Context.MODE_PRIVATE);
        if (tokenMarker == null || tokenMarker.isEmpty()) {
            prefs.edit().remove(KEY_AUTH_TOKEN).apply();
        } else {
            prefs.edit().putString(KEY_AUTH_TOKEN, tokenMarker).apply();
        }
    }

    @NonNull
    @Override
    public Result doWork() {
        Context ctx = getApplicationContext();

        // Defense-in-depth: we already constrain on UNMETERED in the
        // scheduler, but Android occasionally fires periodic work when
        // the constraint flips off mid-window.
        if (!QFieldUtils.isOnUnmeteredWifi(ctx)) {
            Log.v(TAG, "Skip: not on unmetered Wi-Fi");
            return Result.success();
        }

        SharedPreferences prefs =
            ctx.getSharedPreferences(PREFS_NAME, Context.MODE_PRIVATE);

        // Throttle floor — at most one auto-sync attempt per 15 min,
        // independent of how often WorkManager wakes us.
        long lastSync = prefs.getLong(KEY_LAST_SYNC_AT, 0L);
        long now = System.currentTimeMillis();
        if (lastSync > 0 && (now - lastSync) < THROTTLE_MS) {
            Log.v(TAG, "Skip: throttle window not elapsed");
            return Result.success();
        }

        // No cached token => user has never signed in (or signed out).
        // Skip silently rather than spamming notifications.
        String token = prefs.getString(KEY_AUTH_TOKEN, null);
        if (token == null || token.isEmpty()) {
            Log.v(TAG, "Skip: no cached auth token");
            return Result.success();
        }

        if (!hasPendingChanges(ctx)) {
            Log.v(TAG, "Skip: nothing to sync");
            return Result.success();
        }

        // Hand off to the foreground service. The C++ side reuses the
        // existing --cloudservice mode (auth manager + uploadPendingAttachments
        // already wired up) plus the new auto-sync extension that pushes
        // pending project deltas.
        Log.i(TAG, "Triggering background sync via QFieldCloudService");
        QFieldCloudService.startQFieldCloudService(ctx);

        // Optimistically record the attempt timestamp. Even if the service
        // ultimately fails, the throttle window still applies — the user
        // can manually retry at any time (manual is unthrottled).
        prefs.edit().putLong(KEY_LAST_SYNC_AT, now).apply();

        return Result.success();
    }

    /**
     * Cheap file-system scan to detect whether any cloud project has
     * unpushed local changes. Looks for non-empty deltas.json files
     * under the QField cloud cache. Pure file I/O, no Qt needed.
     *
     * Mirrors the layout established by QFieldCloudUtils::localCloudDirectory()
     * which evaluates to:
     *   <Android.data.local>/cloud_projects/<username>/<projectId>/
     */
    private boolean hasPendingChanges(Context ctx) {
        File baseDir = new File(
            ctx.getExternalFilesDir(null), "cloud_projects");
        if (!baseDir.exists() || !baseDir.isDirectory()) {
            // Fall back to internal storage; localCloudDirectory may live
            // there on devices where systemLocalDataLocation differs.
            baseDir = new File(ctx.getFilesDir(), "cloud_projects");
            if (!baseDir.exists() || !baseDir.isDirectory()) {
                return false;
            }
        }

        File[] users = baseDir.listFiles();
        if (users == null) return false;

        for (File userDir : users) {
            if (!userDir.isDirectory()) continue;
            File[] projects = userDir.listFiles();
            if (projects == null) continue;

            for (File projDir : projects) {
                if (!projDir.isDirectory()) continue;
                File deltas = new File(
                    projDir, ".qfieldsync/deltafile.json");
                if (deltas.exists() && deltas.length() > 100) {
                    // Minimum-size heuristic skips empty deltafile shells.
                    return true;
                }
                // Fast path for projects with attachments queued.
                File attachments = new File(projDir, "DCIM");
                if (attachments.isDirectory()) {
                    File[] photos = attachments.listFiles();
                    if (photos != null && photos.length > 0) {
                        return true;
                    }
                }
            }
        }
        return false;
    }
}
