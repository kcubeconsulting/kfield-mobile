/***************************************************************************
                          sync_history_model.h
                          ----------------------
    begin                : April 2026
    copyright            : (C) 2026 kCube Consultancy Services Pvt. Ltd.
    email                : kfield@kcubeconsulting.com

    kField addition — exposes the SyncLogger's `sync_log` SQLite table to
    QML as a list model. Backs SyncHistoryScreen.qml. Re-queries the table
    whenever SyncLogger emits changed(), which is fine because the table
    is bounded at 200 rows.
 ***************************************************************************
 *                                                                         *
 *   This program is free software; you can redistribute it and/or modify  *
 *   it under the terms of the GNU General Public License as published by  *
 *   the Free Software Foundation; either version 2 of the License, or     *
 *   (at your option) any later version.                                   *
 *                                                                         *
 ***************************************************************************/

#ifndef SYNC_HISTORY_MODEL_H
#define SYNC_HISTORY_MODEL_H

#include <QAbstractListModel>
#include <QDateTime>
#include <QString>
#include <QVector>

class SyncHistoryModel : public QAbstractListModel
{
    Q_OBJECT

    /**
     * Filter by status. "" = all, otherwise one of the status TEXT values
     * from the DB (success, partial, failed, in_progress, cancelled).
     * Wired to the filter buttons in SyncHistoryScreen.
     */
    Q_PROPERTY( QString statusFilter READ statusFilter WRITE setStatusFilter NOTIFY statusFilterChanged )

    /**
     * Filter by recency. 0 = no filter, otherwise show rows started in the
     * last N hours. Used by the "Last 24h" / "Last 7 days" filter chips.
     */
    Q_PROPERTY( int hoursFilter READ hoursFilter WRITE setHoursFilter NOTIFY hoursFilterChanged )

    /**
     * Total number of rows the model currently exposes (after filters).
     * Convenient for QML "no results" placeholders.
     */
    Q_PROPERTY( int count READ rowCount NOTIFY countChanged )

  public:
    enum Role
    {
      IdRole = Qt::UserRole + 1,
      StartedAtRole,           //!< qint64 ms-since-epoch (UTC)
      FinishedAtRole,          //!< qint64 ms-since-epoch (UTC); 0 if still running
      DurationMsRole,          //!< qint64
      TriggerRole,             //!< QString ("manual_button", "auto_wifi", ...)
      ProjectIdRole,           //!< QString
      ProjectNameRole,         //!< QString
      FeaturesUploadedRole,    //!< int
      AttachmentsUploadedRole, //!< int
      BytesUploadedRole,       //!< qint64
      StatusRole,              //!< QString
      ErrorCodeRole,           //!< QString
      ErrorMessageRole,        //!< QString
    };
    Q_ENUM( Role )

    explicit SyncHistoryModel( QObject *parent = nullptr );

    int rowCount( const QModelIndex &parent = QModelIndex() ) const override;
    QVariant data( const QModelIndex &index, int role ) const override;
    QHash<int, QByteArray> roleNames() const override;

    QString statusFilter() const { return mStatusFilter; }
    void setStatusFilter( const QString &filter );

    int hoursFilter() const { return mHoursFilter; }
    void setHoursFilter( int hours );

    /**
     * Re-runs the underlying SELECT query against sync_log and notifies QML.
     * Invoked automatically from SyncLogger::changed().
     */
    Q_INVOKABLE void refresh();

  signals:
    void statusFilterChanged();
    void hoursFilterChanged();
    void countChanged();

  private:
    struct Row
    {
        qint64 id = 0;
        qint64 startedAt = 0;
        qint64 finishedAt = 0;
        qint64 durationMs = 0;
        QString trigger;
        QString projectId;
        QString projectName;
        int featuresUploaded = 0;
        int attachmentsUploaded = 0;
        qint64 bytesUploaded = 0;
        QString status;
        QString errorCode;
        QString errorMessage;
    };

    QVector<Row> mRows;
    QString mStatusFilter;
    int mHoursFilter = 0;
};

#endif // SYNC_HISTORY_MODEL_H
