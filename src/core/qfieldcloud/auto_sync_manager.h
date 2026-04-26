/***************************************************************************
                          auto_sync_manager.h
                          ---------------------
    begin                : April 2026
    copyright            : (C) 2026 kCube Consultancy Services Pvt. Ltd.
    email                : kfield@kcubeconsulting.com

    kField addition — not part of upstream QField. Listens for the device
    transitioning onto an unmetered Wi-Fi network and auto-triggers cloud
    sync for any project with pending local changes (when the app is open).

    Background sync (when app is closed) is handled by Android WorkManager
    + KFieldAutoSyncWorker.java. This class only handles the foreground
    case where the user has the app open and Wi-Fi flickers back on.
 ***************************************************************************
 *                                                                         *
 *   This program is free software; you can redistribute it and/or modify  *
 *   it under the terms of the GNU General Public License as published by  *
 *   the Free Software Foundation; either version 2 of the License, or     *
 *   (at your option) any later version.                                   *
 *                                                                         *
 ***************************************************************************/

#ifndef AUTO_SYNC_MANAGER_H
#define AUTO_SYNC_MANAGER_H

#include <QDateTime>
#include <QNetworkInformation>
#include <QObject>

class QFieldCloudConnection;
class QFieldCloudProjectsModel;

/**
 * \ingroup core
 *
 * AutoSyncManager — kField-only addition. When enabled and the app is open,
 * watches for the device going online over an unmetered Wi-Fi connection and
 * triggers projectPush() on every cloud project that has pending local
 * changes.
 *
 * Throttled to a minimum of 15 minutes between auto-trigger fires (across
 * Wi-Fi flickering scenarios) to avoid storms. Manual user-initiated syncs
 * are NOT throttled — they run on demand.
 *
 * Background sync (app closed) is a separate code path: Android WorkManager
 * fires KFieldAutoSyncWorker on the same Wi-Fi constraint, which starts
 * QFieldCloudService in HEADLESS_AUTO_SYNC mode (delivered in a later
 * stage of the auto-sync feature).
 */
class AutoSyncManager : public QObject
{
    Q_OBJECT

    Q_PROPERTY( bool enabled READ enabled WRITE setEnabled NOTIFY enabledChanged )
    Q_PROPERTY( int frequencyMinutes READ frequencyMinutes WRITE setFrequencyMinutes NOTIFY frequencyMinutesChanged )

  public:
    explicit AutoSyncManager( QObject *parent = nullptr );

    /**
     * True if the user has toggled "Sync automatically on Wi-Fi" ON in
     * Settings. Persisted across sessions via QSettings.
     */
    bool enabled() const { return mEnabled; }

    /**
     * Set the enabled state. When transitioning to true, also schedules
     * the Android WorkManager periodic worker via JNI (to handle the
     * app-closed case). When transitioning to false, cancels it.
     */
    void setEnabled( bool enabled );

    /**
     * The configured periodic interval for the background WorkManager worker.
     * Allowed values: 15, 30, 120 minutes. Default 30. Only meaningful when
     * enabled is true.
     */
    int frequencyMinutes() const { return mFrequencyMinutes; }

    /**
     * Set the WorkManager periodic interval. On change, reschedules the
     * worker via JNI.
     */
    void setFrequencyMinutes( int minutes );

    /**
     * Wires this manager to the QFieldCloudConnection (for token check) and the
     * QFieldCloudProjectsModel (for the actual projectPush calls).
     * Must be called once after construction; both pointers are required.
     * Q_INVOKABLE so QML can call it during component initialization.
     */
    Q_INVOKABLE void setSources( QFieldCloudConnection *connection, QFieldCloudProjectsModel *projectsModel );

    /**
     * Called from QML when the state machine transitions out of "digitize"
     * mode (the user-visible edit toggle going OFF). This is the natural
     * "I'm done editing" signal: the officer chose to leave digitize mode,
     * so we can safely push their pending changes without surprising them.
     *
     * If preconditions don't hold (no Wi-Fi, not signed in, etc.) this is
     * a silent no-op.
     */
    Q_INVOKABLE void notifyDigitizingFinished();

  signals:
    void enabledChanged();
    void frequencyMinutesChanged();

  private slots:
    /**
     * Connected to QNetworkInformation::reachabilityChanged. Fires the
     * sync trigger when reachability becomes Online AND we're on Wi-Fi
     * AND signed in AND throttle satisfied.
     */
    void onReachabilityChanged( QNetworkInformation::Reachability reachability );

  private:
    /**
     * Returns true if all preconditions are met to trigger an auto-sync now.
     * Checks: enabled, network online, on unmetered Wi-Fi, signed in.
     *
     * No throttle is applied to the foreground path. The 15-min throttle
     * for the background WorkManager path is enforced separately in
     * KFieldAutoSyncWorker.doWork() via SharedPreferences.
     */
    bool shouldTriggerNow() const;

    /**
     * Iterates the cloud projects model and calls projectPush on every
     * project with pending local changes (HasLocalChanges or
     * HasLocalAttachments). Sequential (not parallel) to keep the
     * single-token sync semantics simple.
     */
    void triggerSync();

    /**
     * Called when the user toggles enabled or changes frequency. Talks
     * to KFieldAutoSyncScheduler.{enable,disable,reschedule} via JNI
     * to keep the Android WorkManager state in sync. No-op on non-Android.
     */
    void updateBackgroundSchedule();

    bool mEnabled = false;
    int mFrequencyMinutes = 30;
    QDateTime mLastAutoSyncAt;

    QFieldCloudConnection *mConnection = nullptr;
    QFieldCloudProjectsModel *mProjectsModel = nullptr;
};

#endif // AUTO_SYNC_MANAGER_H
