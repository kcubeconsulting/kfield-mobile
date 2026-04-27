/***************************************************************************
                          sync_logger.cpp
                          -----------------
    begin                : April 2026
    copyright            : (C) 2026 kCube Consultancy Services Pvt. Ltd.
    email                : kfield@kcubeconsulting.com

    See sync_logger.h for the high-level description.
 ***************************************************************************
 *                                                                         *
 *   This program is free software; you can redistribute it and/or modify  *
 *   it under the terms of the GNU General Public License as published by  *
 *   the Free Software Foundation; either version 2 of the License, or     *
 *   (at your option) any later version.                                   *
 *                                                                         *
 ***************************************************************************/

#include "sync_logger.h"

#include "qfieldcloudutils.h"

#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QFileInfo>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QStringList>
#include <QVariant>

const QString SyncLogger::CONNECTION_NAME = QStringLiteral( "kfield_sync_log" );

SyncLogger *SyncLogger::instance()
{
  static SyncLogger sInstance;
  return &sInstance;
}

SyncLogger::SyncLogger( QObject *parent )
  : QObject( parent )
{
}

bool SyncLogger::openDatabase()
{
  if ( mInitialized )
    return true;

  const QString cloudDir = QFieldCloudUtils::localCloudDirectory();
  if ( cloudDir.isEmpty() )
  {
    qWarning() << "SyncLogger: cloud directory unavailable, log disabled";
    return false;
  }

  // Ensure parent dir exists; localCloudDirectory may not have been
  // created yet on a freshly-installed device that hasn't synced.
  QDir().mkpath( cloudDir );

  mDatabasePath = QStringLiteral( "%1/.sync_log.sqlite" ).arg( cloudDir );

  QSqlDatabase db = QSqlDatabase::contains( CONNECTION_NAME )
                      ? QSqlDatabase::database( CONNECTION_NAME )
                      : QSqlDatabase::addDatabase( QStringLiteral( "QSQLITE" ), CONNECTION_NAME );
  db.setDatabaseName( mDatabasePath );

  if ( !db.open() )
  {
    qWarning() << "SyncLogger: failed to open" << mDatabasePath << ":" << db.lastError().text();
    return false;
  }

  ensureSchema();
  mInitialized = true;
  return true;
}

void SyncLogger::ensureSchema()
{
  QSqlQuery q( QSqlDatabase::database( CONNECTION_NAME ) );
  // Single table; if we ever rev the schema, do a CREATE TABLE IF NOT EXISTS
  // for the new version and ALTER as needed.
  const bool ok = q.exec( QStringLiteral(
    "CREATE TABLE IF NOT EXISTS sync_log ("
    "  id INTEGER PRIMARY KEY AUTOINCREMENT,"
    "  started_at INTEGER NOT NULL,"
    "  finished_at INTEGER,"
    "  trigger TEXT NOT NULL,"
    "  project_id TEXT NOT NULL,"
    "  project_name TEXT,"
    "  features_uploaded INTEGER DEFAULT 0,"
    "  attachments_uploaded INTEGER DEFAULT 0,"
    "  bytes_uploaded INTEGER DEFAULT 0,"
    "  status TEXT NOT NULL,"
    "  error_code TEXT,"
    "  error_message TEXT,"
    "  duration_ms INTEGER"
    ")" ) );
  if ( !ok )
    qWarning() << "SyncLogger: schema create failed:" << q.lastError().text();

  q.exec( QStringLiteral( "CREATE INDEX IF NOT EXISTS idx_sync_log_started_at ON sync_log(started_at DESC)" ) );
}

QString SyncLogger::triggerToString( Trigger t )
{
  switch ( t )
  {
    case Trigger::ManualButton:
      return QStringLiteral( "manual_button" );
    case Trigger::AutoWifi:
      return QStringLiteral( "auto_wifi" );
    case Trigger::AppOpenResume:
      return QStringLiteral( "app_open_resume" );
  }
  return QStringLiteral( "manual_button" );
}

QString SyncLogger::statusToString( Status s )
{
  switch ( s )
  {
    case Status::InProgress:
      return QStringLiteral( "in_progress" );
    case Status::Success:
      return QStringLiteral( "success" );
    case Status::Partial:
      return QStringLiteral( "partial" );
    case Status::Failed:
      return QStringLiteral( "failed" );
    case Status::Cancelled:
      return QStringLiteral( "cancelled" );
  }
  return QStringLiteral( "in_progress" );
}

qint64 SyncLogger::beginEvent( const QString &projectId,
                               const QString &projectName,
                               int featuresCount,
                               Trigger trigger )
{
  if ( !openDatabase() )
    return -1;

  QSqlQuery q( QSqlDatabase::database( CONNECTION_NAME ) );
  q.prepare( QStringLiteral(
    "INSERT INTO sync_log (started_at, trigger, project_id, project_name, "
    "                      features_uploaded, status) "
    "VALUES (:started_at, :trigger, :project_id, :project_name, "
    "        :features_uploaded, :status)" ) );
  q.bindValue( QStringLiteral( ":started_at" ), QDateTime::currentMSecsSinceEpoch() );
  q.bindValue( QStringLiteral( ":trigger" ), triggerToString( trigger ) );
  q.bindValue( QStringLiteral( ":project_id" ), projectId );
  q.bindValue( QStringLiteral( ":project_name" ), projectName );
  q.bindValue( QStringLiteral( ":features_uploaded" ), featuresCount );
  q.bindValue( QStringLiteral( ":status" ), statusToString( Status::InProgress ) );

  if ( !q.exec() )
  {
    qWarning() << "SyncLogger: insert failed:" << q.lastError().text();
    return -1;
  }

  const qint64 rowId = q.lastInsertId().toLongLong();
  pruneOldRows();
  emit changed();
  return rowId;
}

void SyncLogger::completeEvent( qint64 rowId,
                                Status status,
                                const QString &errorMessage,
                                const QString &errorCode,
                                int attachmentsUploaded,
                                qint64 bytesUploaded )
{
  if ( rowId < 0 )
    return;
  if ( !openDatabase() )
    return;

  // Compute duration here so callers don't need to track started_at.
  QSqlQuery startQ( QSqlDatabase::database( CONNECTION_NAME ) );
  startQ.prepare( QStringLiteral( "SELECT started_at FROM sync_log WHERE id = :id" ) );
  startQ.bindValue( QStringLiteral( ":id" ), rowId );
  qint64 startedAt = 0;
  if ( startQ.exec() && startQ.next() )
    startedAt = startQ.value( 0 ).toLongLong();

  const qint64 finishedAt = QDateTime::currentMSecsSinceEpoch();
  const qint64 durationMs = startedAt > 0 ? ( finishedAt - startedAt ) : 0;

  // Build the SET clause dynamically so callers can omit
  // attachments/bytes without clobbering the start-time defaults.
  QStringList sets;
  sets << QStringLiteral( "finished_at = :finished_at" );
  sets << QStringLiteral( "duration_ms = :duration_ms" );
  sets << QStringLiteral( "status = :status" );
  sets << QStringLiteral( "error_code = :error_code" );
  sets << QStringLiteral( "error_message = :error_message" );
  if ( attachmentsUploaded >= 0 )
    sets << QStringLiteral( "attachments_uploaded = :attachments" );
  if ( bytesUploaded >= 0 )
    sets << QStringLiteral( "bytes_uploaded = :bytes" );

  QSqlQuery q( QSqlDatabase::database( CONNECTION_NAME ) );
  q.prepare( QStringLiteral( "UPDATE sync_log SET %1 WHERE id = :id" ).arg( sets.join( QStringLiteral( ", " ) ) ) );
  q.bindValue( QStringLiteral( ":finished_at" ), finishedAt );
  q.bindValue( QStringLiteral( ":duration_ms" ), durationMs );
  q.bindValue( QStringLiteral( ":status" ), statusToString( status ) );
  q.bindValue( QStringLiteral( ":error_code" ), errorCode.isEmpty() ? QVariant() : QVariant( errorCode ) );
  q.bindValue( QStringLiteral( ":error_message" ), errorMessage.isEmpty() ? QVariant() : QVariant( errorMessage ) );
  if ( attachmentsUploaded >= 0 )
    q.bindValue( QStringLiteral( ":attachments" ), attachmentsUploaded );
  if ( bytesUploaded >= 0 )
    q.bindValue( QStringLiteral( ":bytes" ), bytesUploaded );
  q.bindValue( QStringLiteral( ":id" ), rowId );

  if ( !q.exec() )
  {
    qWarning() << "SyncLogger: update failed:" << q.lastError().text();
    return;
  }

  emit changed();
}

void SyncLogger::pruneOldRows()
{
  // Keep the newest MAX_ROWS rows. Cheap because of the started_at index.
  QSqlQuery q( QSqlDatabase::database( CONNECTION_NAME ) );
  q.prepare( QStringLiteral(
    "DELETE FROM sync_log WHERE id NOT IN ("
    "  SELECT id FROM sync_log ORDER BY started_at DESC LIMIT :keep"
    ")" ) );
  q.bindValue( QStringLiteral( ":keep" ), MAX_ROWS );
  q.exec();
}

QString SyncLogger::databasePath() const
{
  return mDatabasePath;
}

void SyncLogger::clearHistory()
{
  if ( !openDatabase() )
    return;

  QSqlQuery q( QSqlDatabase::database( CONNECTION_NAME ) );
  if ( !q.exec( QStringLiteral( "DELETE FROM sync_log" ) ) )
  {
    qWarning() << "SyncLogger: clear failed:" << q.lastError().text();
    return;
  }
  emit cleared();
  emit changed();
}
