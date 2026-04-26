/***************************************************************************
                          sync_logger.h
                          ---------------
    begin                : April 2026
    copyright            : (C) 2026 kCube Consultancy Services Pvt. Ltd.
    email                : kfield@kcubeconsulting.com

    kField addition — not part of upstream QField. Records every cloud sync
    event (auto OR manual) to a small SQLite database the user can browse
    from inside kField. Without this audit trail, users have no way to
    verify auto-sync did what its notifications claim.

    The database lives at <localCloudDirectory>/.sync_log.sqlite and keeps
    the last 200 rows (auto-pruned on insert). Per-device, not synced to
    cloud.
 ***************************************************************************
 *                                                                         *
 *   This program is free software; you can redistribute it and/or modify  *
 *   it under the terms of the GNU General Public License as published by  *
 *   the Free Software Foundation; either version 2 of the License, or     *
 *   (at your option) any later version.                                   *
 *                                                                         *
 ***************************************************************************/

#ifndef SYNC_LOGGER_H
#define SYNC_LOGGER_H

#include <QObject>
#include <QString>

class SyncLogger : public QObject
{
    Q_OBJECT

  public:
    /**
     * Distinguishes how a sync was initiated. Stored as TEXT in the DB
     * (column `trigger`) so future trigger types can be added without a
     * schema migration.
     */
    enum class Trigger
    {
      ManualButton,   //!< user tapped Synchronize in the menu
      AutoWifi,       //!< AutoSyncManager fired on Wi-Fi reachability
      AppOpenResume,  //!< (reserved) sync fired automatically on app resume
    };
    Q_ENUM( Trigger )

    /**
     * Final state of a sync event. `InProgress` is the transient initial
     * state at beginEvent; one of the others is set by completeEvent.
     */
    enum class Status
    {
      InProgress,
      Success,
      Partial,
      Failed,
      Cancelled,
    };
    Q_ENUM( Status )

    /**
     * Process-wide singleton. Lazy-creates the database connection on first
     * call. Schema is created if missing.
     */
    static SyncLogger *instance();

    /**
     * Records the start of a sync attempt and returns the new row id.
     * `featuresCount` is best-effort (pulled from QFieldCloudProject::deltasCount
     * at start time); attachment and byte counts are filled in by completeEvent
     * once the actual transfer numbers are known. Returns -1 on DB error.
     */
    qint64 beginEvent( const QString &projectId,
                       const QString &projectName,
                       int featuresCount,
                       Trigger trigger );

    /**
     * Marks a previously-begun event as finished. Sets finished_at, duration_ms,
     * status, and (on failure) error_code/error_message. Optional attachment
     * and byte counts can be supplied by callers that have those numbers (e.g.
     * the headless runner); pass -1 to leave the start-time value untouched.
     */
    void completeEvent( qint64 rowId,
                        Status status,
                        const QString &errorMessage = QString(),
                        const QString &errorCode = QString(),
                        int attachmentsUploaded = -1,
                        qint64 bytesUploaded = -1 );

    /**
     * Path to the SQLite file on disk. QML can show this in the history
     * screen footer for advanced users.
     */
    Q_INVOKABLE QString databasePath() const;

    /**
     * Wipes all rows from sync_log. Called by the "Clear history" button in
     * SyncHistoryScreen. Emits cleared() so any open SyncHistoryModel can
     * refresh.
     */
    Q_INVOKABLE void clearHistory();

  signals:
    /**
     * Emitted whenever a row is inserted or updated. SyncHistoryModel listens
     * to drive its refresh — the table is small enough (<=200 rows) that a
     * full re-query per change is cheap.
     */
    void changed();

    void cleared();

  private:
    explicit SyncLogger( QObject *parent = nullptr );
    SyncLogger( const SyncLogger & ) = delete;
    SyncLogger &operator=( const SyncLogger & ) = delete;

    bool openDatabase();
    void ensureSchema();
    void pruneOldRows();

    static QString triggerToString( Trigger t );
    static QString statusToString( Status s );

    static constexpr int MAX_ROWS = 200;
    static const QString CONNECTION_NAME;

    bool mInitialized = false;
    QString mDatabasePath;
};

#endif // SYNC_LOGGER_H
