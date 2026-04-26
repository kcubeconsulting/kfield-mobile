/***************************************************************************
  qfieldcloudservice.cpp - QFieldCloudService

 ---------------------
 begin                : 04.12.2022
 copyright            : (C) 2022 by Mathieu Pellerin
 email                : mathieu at opengis dot ch
 ***************************************************************************
 *                                                                         *
 *   This program is free software; you can redistribute it and/or modify  *
 *   it under the terms of the GNU General Public License as published by  *
 *   the Free Software Foundation; either version 2 of the License, or     *
 *   (at your option) any later version.                                   *
 *                                                                         *
 ***************************************************************************/

#include "qfield_android.h"
#include "qfieldcloudservice.h"
// kField: BEGIN headless auto-sync
#include "qfieldcloudproject.h"
#include "sync_logger.h"
// kField: END headless auto-sync

#include <QTimer>

QFieldCloudService::QFieldCloudService( int &argc, char **argv )
  : QAndroidService( argc, argv )
{
}

QFieldCloudService::~QFieldCloudService()
{
  QJniObject activity = QCoreApplication::instance()->nativeInterface<QNativeInterface::QAndroidApplication>()->context();
  activity.callMethod<void>( "stopSelf" );
}

void QFieldCloudService::initService()
{
  mCloudConnection.reset( new QFieldCloudConnection() );

  QObject::connect( mCloudConnection.get(), &QFieldCloudConnection::pendingAttachmentsUploadStatus, this, [=]( const QString &fileName, double fileProgress, int uploadPending ) {
    qInfo() << "about to trigger notification message" << fileName;
    QString messageString = tr( "Uploading %1" ).arg( fileName );
    if ( uploadPending > 0 )
    {
      messageString += QStringLiteral( " — " ) + tr( "%n file(s) remaining", "", uploadPending );
    }
    const QJniObject message = QJniObject::fromString( messageString );
    const int progress = static_cast<int>( fileProgress * 100 );
    QJniObject::callStaticMethod<void>( APP_PACKAGE_JNI_PATH "/QFieldCloudService",
                                        "triggerShowNotification",
                                        "(Ljava/lang/String;I)V",
                                        message.object<jstring>(),
                                        progress );
  } );

  // kField: BEGIN headless auto-sync
  // Don't exit immediately when attachments finish — also wait on any
  // project-delta pushes the auto-sync runner kicks off.
  mAttachmentsDone = false;
  QObject::connect( mCloudConnection.get(), &QFieldCloudConnection::pendingAttachmentsUploadFinished, this, [=]() {
    mAttachmentsDone = true;
    maybeExit();
  } );

  QTimer::singleShot( 1000, [=] { uploadPendingAttachments(); } );
  // Slightly later so the auth manager + connection are settled.
  QTimer::singleShot( 1500, [=] { runHeadlessAutoSync(); } );
  // kField: END headless auto-sync
}

void QFieldCloudService::uploadPendingAttachments()
{
  mCloudConnection->uploadPendingAttachments();
}

// kField: BEGIN headless auto-sync
void QFieldCloudService::runHeadlessAutoSync()
{
  if ( mDeltaWalkStarted )
    return;
  mDeltaWalkStarted = true;

  if ( !mCloudConnection || !mCloudConnection->hasToken() )
  {
    qInfo() << "Headless auto-sync: no token, skipping delta push";
    maybeExit();
    return;
  }

  mProjectsModel.reset( new QFieldCloudProjectsModel() );
  mProjectsModel->setCloudConnection( mCloudConnection.get() );

  QObject::connect( mProjectsModel.get(), &QFieldCloudProjectsModel::pushFinished, this,
                    [=]( const QString &projectId, bool, bool hasError, const QString &errorString ) {
                      Q_UNUSED( projectId )
                      Q_UNUSED( hasError )
                      Q_UNUSED( errorString )
                      if ( mPendingDeltaPushes > 0 )
                        --mPendingDeltaPushes;
                      maybeExit();
                    } );

  QObject::connect( mProjectsModel.get(), &QFieldCloudProjectsModel::isRefreshingChanged, this, [=]() {
    if ( mProjectsModel->isRefreshing() )
      return;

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
      if ( project->deltasCount() <= 0 )
        continue;
      if ( project->status() != QFieldCloudProject::ProjectStatus::Idle )
        continue;

      ++mPendingDeltaPushes;
      mProjectsModel->projectPush( projectId, true, QStringLiteral( "auto_wifi" ) );
    }

    if ( mPendingDeltaPushes == 0 )
      maybeExit();
  } );

  mProjectsModel->refreshProjectsList( false );
}

void QFieldCloudService::maybeExit()
{
  if ( !mAttachmentsDone )
    return;
  if ( mPendingDeltaPushes > 0 )
    return;
  if ( mDeltaWalkStarted && mProjectsModel && mProjectsModel->isRefreshing() )
    return;

  // Surface a single completion notification before tearing down.
  const QJniObject message = QJniObject::fromString( tr( "Sync complete" ) );
  QJniObject::callStaticMethod<void>( APP_PACKAGE_JNI_PATH "/QFieldCloudService",
                                      "triggerShowSuccessNotification",
                                      "(Ljava/lang/String;)V",
                                      message.object<jstring>() );
  exit();
}
// kField: END headless auto-sync
