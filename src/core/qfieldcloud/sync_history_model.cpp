/***************************************************************************
                          sync_history_model.cpp
                          ------------------------
    begin                : April 2026
    copyright            : (C) 2026 kCube Consultancy Services Pvt. Ltd.
    email                : kfield@kcubeconsulting.com

    See sync_history_model.h for the high-level description.
 ***************************************************************************
 *                                                                         *
 *   This program is free software; you can redistribute it and/or modify  *
 *   it under the terms of the GNU General Public License as published by  *
 *   the Free Software Foundation; either version 2 of the License, or     *
 *   (at your option) any later version.                                   *
 *                                                                         *
 ***************************************************************************/

#include "sync_history_model.h"

#include "sync_logger.h"

#include <QDateTime>
#include <QDebug>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>

SyncHistoryModel::SyncHistoryModel( QObject *parent )
  : QAbstractListModel( parent )
{
  // Drive refresh from the logger so any sync (manual or auto) shows up
  // immediately if the screen is already open.
  connect( SyncLogger::instance(), &SyncLogger::changed,
           this, &SyncHistoryModel::refresh );
  connect( SyncLogger::instance(), &SyncLogger::cleared,
           this, &SyncHistoryModel::refresh );

  refresh();
}

int SyncHistoryModel::rowCount( const QModelIndex &parent ) const
{
  if ( parent.isValid() )
    return 0;
  return mRows.size();
}

QVariant SyncHistoryModel::data( const QModelIndex &index, int role ) const
{
  if ( !index.isValid() || index.row() < 0 || index.row() >= mRows.size() )
    return QVariant();

  const Row &r = mRows.at( index.row() );
  switch ( role )
  {
    case IdRole:
      return r.id;
    case StartedAtRole:
      return r.startedAt;
    case FinishedAtRole:
      return r.finishedAt;
    case DurationMsRole:
      return r.durationMs;
    case TriggerRole:
      return r.trigger;
    case ProjectIdRole:
      return r.projectId;
    case ProjectNameRole:
      return r.projectName;
    case FeaturesUploadedRole:
      return r.featuresUploaded;
    case AttachmentsUploadedRole:
      return r.attachmentsUploaded;
    case BytesUploadedRole:
      return r.bytesUploaded;
    case StatusRole:
      return r.status;
    case ErrorCodeRole:
      return r.errorCode;
    case ErrorMessageRole:
      return r.errorMessage;
    default:
      return QVariant();
  }
}

QHash<int, QByteArray> SyncHistoryModel::roleNames() const
{
  return {
    { IdRole, "rowId" },
    { StartedAtRole, "startedAt" },
    { FinishedAtRole, "finishedAt" },
    { DurationMsRole, "durationMs" },
    { TriggerRole, "trigger" },
    { ProjectIdRole, "projectId" },
    { ProjectNameRole, "projectName" },
    { FeaturesUploadedRole, "featuresUploaded" },
    { AttachmentsUploadedRole, "attachmentsUploaded" },
    { BytesUploadedRole, "bytesUploaded" },
    { StatusRole, "status" },
    { ErrorCodeRole, "errorCode" },
    { ErrorMessageRole, "errorMessage" },
  };
}

void SyncHistoryModel::setStatusFilter( const QString &filter )
{
  if ( mStatusFilter == filter )
    return;
  mStatusFilter = filter;
  emit statusFilterChanged();
  refresh();
}

void SyncHistoryModel::setHoursFilter( int hours )
{
  if ( mHoursFilter == hours )
    return;
  mHoursFilter = hours;
  emit hoursFilterChanged();
  refresh();
}

void SyncHistoryModel::refresh()
{
  // Make sure the logger has opened the DB (and therefore created the
  // sync_log table) before we SELECT against it. databasePath() is set
  // as a side effect of openDatabase() inside the logger.
  SyncLogger::instance()->databasePath();

  QSqlDatabase db = QSqlDatabase::database( QStringLiteral( "kfield_sync_log" ) );
  if ( !db.isValid() || !db.isOpen() )
  {
    beginResetModel();
    mRows.clear();
    endResetModel();
    emit countChanged();
    return;
  }

  QString sql = QStringLiteral(
    "SELECT id, started_at, finished_at, duration_ms, trigger, project_id, "
    "       project_name, features_uploaded, attachments_uploaded, "
    "       bytes_uploaded, status, error_code, error_message "
    "FROM sync_log" );

  QStringList where;
  if ( !mStatusFilter.isEmpty() )
    where << QStringLiteral( "status = :status" );
  if ( mHoursFilter > 0 )
    where << QStringLiteral( "started_at >= :since" );

  if ( !where.isEmpty() )
    sql += QStringLiteral( " WHERE " ) + where.join( QStringLiteral( " AND " ) );

  sql += QStringLiteral( " ORDER BY started_at DESC LIMIT 200" );

  QSqlQuery q( db );
  q.prepare( sql );
  if ( !mStatusFilter.isEmpty() )
    q.bindValue( QStringLiteral( ":status" ), mStatusFilter );
  if ( mHoursFilter > 0 )
  {
    const qint64 since = QDateTime::currentMSecsSinceEpoch() - static_cast<qint64>( mHoursFilter ) * 3600LL * 1000LL;
    q.bindValue( QStringLiteral( ":since" ), since );
  }

  if ( !q.exec() )
  {
    qWarning() << "SyncHistoryModel: query failed:" << q.lastError().text();
    return;
  }

  beginResetModel();
  mRows.clear();
  while ( q.next() )
  {
    Row r;
    r.id = q.value( 0 ).toLongLong();
    r.startedAt = q.value( 1 ).toLongLong();
    r.finishedAt = q.value( 2 ).toLongLong();
    r.durationMs = q.value( 3 ).toLongLong();
    r.trigger = q.value( 4 ).toString();
    r.projectId = q.value( 5 ).toString();
    r.projectName = q.value( 6 ).toString();
    r.featuresUploaded = q.value( 7 ).toInt();
    r.attachmentsUploaded = q.value( 8 ).toInt();
    r.bytesUploaded = q.value( 9 ).toLongLong();
    r.status = q.value( 10 ).toString();
    r.errorCode = q.value( 11 ).toString();
    r.errorMessage = q.value( 12 ).toString();
    mRows.append( r );
  }
  endResetModel();
  emit countChanged();
}
