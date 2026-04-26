/***************************************************************************
                          auto_sync_manager.cpp
                          -----------------------
    begin                : April 2026
    copyright            : (C) 2026 kCube Consultancy Services Pvt. Ltd.
    email                : kfield@kcubeconsulting.com

    See auto_sync_manager.h for the high-level description.
 ***************************************************************************
 *                                                                         *
 *   This program is free software; you can redistribute it and/or modify  *
 *   it under the terms of the GNU General Public License as published by  *
 *   the Free Software Foundation; either version 2 of the License, or     *
 *   (at your option) any later version.                                   *
 *                                                                         *
 ***************************************************************************/

#include "auto_sync_manager.h"

#include "platformutilities.h"
#include "qfieldcloudconnection.h"
#include "qfieldcloudproject.h"
#include "qfieldcloudprojectsmodel.h"

#include <QSettings>
#include <QStringList>

#ifdef Q_OS_ANDROID
#include "qfield_android.h"
#include <QJniObject>
#include <QtCore/private/qandroidextras_p.h>
#endif

namespace
{
// kField: bare property names matching the QML `Settings { property bool ...}`
// keys in QFieldSettings.qml. Both sides read/write the same QSettings entries
// so the toggle state stays in sync.
const QString SETTING_ENABLED = QStringLiteral( "autoSyncOnWiFi" );
const QString SETTING_FREQUENCY = QStringLiteral( "autoSyncFrequencyMinutes" );
} // namespace

AutoSyncManager::AutoSyncManager( QObject *parent )
  : QObject( parent )
{
  // Load persisted state from QSettings.
  QSettings settings;
  mEnabled = settings.value( SETTING_ENABLED, false ).toBool();
  mFrequencyMinutes = settings.value( SETTING_FREQUENCY, 30 ).toInt();
  if ( mFrequencyMinutes != 15 && mFrequencyMinutes != 30 && mFrequencyMinutes != 120 )
  {
    mFrequencyMinutes = 30;
  }

  // Bring up Qt's network info system. QNetworkInformation needs an
  // explicit load before reachability can be queried; this is shared
  // with the cloud-connection's reachability check so it's idempotent.
  QNetworkInformation::loadDefaultBackend();

  if ( auto info = QNetworkInformation::instance() )
  {
    connect( info, &QNetworkInformation::reachabilityChanged,
             this, &AutoSyncManager::onReachabilityChanged );
  }
}

void AutoSyncManager::setEnabled( bool enabled )
{
  if ( mEnabled == enabled )
    return;

  mEnabled = enabled;
  QSettings().setValue( SETTING_ENABLED, mEnabled );
  emit enabledChanged();

  updateBackgroundSchedule();
}

void AutoSyncManager::setFrequencyMinutes( int minutes )
{
  // Snap to one of the three allowed values; ignore anything else.
  if ( minutes != 15 && minutes != 30 && minutes != 120 )
    return;
  if ( mFrequencyMinutes == minutes )
    return;

  mFrequencyMinutes = minutes;
  QSettings().setValue( SETTING_FREQUENCY, mFrequencyMinutes );
  emit frequencyMinutesChanged();

  updateBackgroundSchedule();
}

void AutoSyncManager::setSources( QFieldCloudConnection *connection,
                                  QFieldCloudProjectsModel *projectsModel )
{
  mConnection = connection;
  mProjectsModel = projectsModel;

  // Intentionally no in-app edit-trigger.
  //
  // We tried two variants and both surprised users:
  //  - dataChanged(LocalDeltasCountRole): fires per keystroke under
  //    auto-save mode → zero undo window
  //  - LayerObserver::layerEdited (QgsVectorLayer::editingStopped):
  //    fires per feature commit because auto-save toggles editing
  //    on/off behind the UI, even while the user-visible edit pencil
  //    is still on
  //
  // Auto-sync triggers stay limited to:
  //  1. Wi-Fi reachability change (officer returns to base)
  //  2. WorkManager periodic wakeup (15 min on Wi-Fi, app force-closed)
  //  3. Manual Sync button — always available for immediate push
  //
  // The "captured while already on Wi-Fi" gap is covered by (2) within
  // 15 min, which gives ample undo time and matches officers' "I want
  // a button to push" mental model better than surprise uploads.
}

void AutoSyncManager::notifyDigitizingFinished()
{
  // Mirrors onReachabilityChanged: same precondition gate, same trigger.
  // The QML caller (qgismobileapp.qml's changeMode handler) already filters
  // for the digitize→browse transition, so we don't double-check here.
  if ( !shouldTriggerNow() )
    return;
  triggerSync();
}

void AutoSyncManager::onReachabilityChanged( QNetworkInformation::Reachability reachability )
{
  if ( reachability != QNetworkInformation::Reachability::Online )
    return;
  if ( !shouldTriggerNow() )
    return;

  triggerSync();
}

bool AutoSyncManager::shouldTriggerNow() const
{
  if ( !mEnabled )
    return false;
  if ( !mConnection || !mProjectsModel )
    return false;
  if ( !mConnection->hasToken() )
    return false;
  if ( !PlatformUtilities::instance()->isOnUnmeteredWifi() )
    return false;

  // No foreground throttle: real-world testing showed the previous 15-min
  // floor blocks legitimate captures within the window — if the officer
  // captures a point 5 min after the last sync, they expect it to push.
  // Background WorkManager has its own SharedPreferences-backed throttle
  // (KFieldAutoSyncWorker.THROTTLE_MS) for the periodic-wakeup case.

  return true;
}

void AutoSyncManager::triggerSync()
{
  if ( !mProjectsModel )
    return;

  QStringList toSync;
  const int rows = mProjectsModel->rowCount( QModelIndex() );
  for ( int i = 0; i < rows; ++i )
  {
    const QModelIndex idx = mProjectsModel->index( i, 0 );
    const QString projectId = mProjectsModel->data( idx, QFieldCloudProjectsModel::IdRole ).toString();
    if ( projectId.isEmpty() )
      continue;

    QFieldCloudProject *project = mProjectsModel->findProject( projectId );
    if ( !project )
      continue;

    // Skip if there's nothing pending or it's already syncing.
    if ( project->deltasCount() <= 0 )
      continue;
    if ( project->status() != QFieldCloudProject::ProjectStatus::Idle )
      continue;

    toSync.append( projectId );
  }

  if ( toSync.isEmpty() )
    return;

  // Fire each push sequentially. The model handles queueing internally if
  // multiple are scheduled in quick succession; for safety we still rely
  // on the per-project status check above to avoid double-pushes.
  for ( const QString &id : std::as_const( toSync ) )
  {
    mProjectsModel->projectPush( id, true, QStringLiteral( "auto_wifi" ) );
  }

  mLastAutoSyncAt = QDateTime::currentDateTimeUtc();
}

void AutoSyncManager::updateBackgroundSchedule()
{
#ifdef Q_OS_ANDROID
  // Bridge to KFieldAutoSyncScheduler.{enable,disable} which talks to
  // Android WorkManager. The job runs even with the app force-closed,
  // gated on the UNMETERED constraint (real Wi-Fi only — hotspots are
  // automatically excluded since Android marks them metered).
  QJniObject context( QCoreApplication::instance()
                        ->nativeInterface<QNativeInterface::QAndroidApplication>()
                        ->context() );
  if ( !context.isValid() )
    return;

  if ( mEnabled )
  {
    QJniObject::callStaticMethod<void>(
      APP_PACKAGE_JNI_PATH "/KFieldAutoSyncScheduler",
      "enable",
      "(Landroid/content/Context;I)V",
      context.object(),
      static_cast<jint>( mFrequencyMinutes ) );
  }
  else
  {
    QJniObject::callStaticMethod<void>(
      APP_PACKAGE_JNI_PATH "/KFieldAutoSyncScheduler",
      "disable",
      "(Landroid/content/Context;)V",
      context.object() );
  }
#endif
}
