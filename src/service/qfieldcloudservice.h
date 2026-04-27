/***************************************************************************
  qFieldcloudservice.h - QFieldCloudService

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
#ifndef QFIELDCLOUDSERVICE_H
#define QFIELDCLOUDSERVICE_H

#include "qfield_service_export.h"
#include "qfieldcloudconnection.h"
// kField: BEGIN headless auto-sync
#include "qfieldcloudprojectsmodel.h"
// kField: END headless auto-sync

#include <QtCore/private/qandroidextras_p.h>
#include <QtGlobal>

class QFIELD_SERVICE_EXPORT QFieldCloudService : public QAndroidService
{
    Q_OBJECT

  public:
    QFieldCloudService( int &argc, char **argv );
    ~QFieldCloudService() override;

    void initService();
    void uploadPendingAttachments();

    // kField: BEGIN headless auto-sync
    /**
     * Refreshes the projects list from the server, then pushes deltas for
     * every project that has pending local changes. Runs in parallel with
     * uploadPendingAttachments(); the service exits only after BOTH the
     * attachment uploader AND every triggered project push have finished.
     */
    void runHeadlessAutoSync();
    // kField: END headless auto-sync

  private:
    std::unique_ptr<QFieldCloudConnection> mCloudConnection;
    // kField: BEGIN headless auto-sync
    std::unique_ptr<QFieldCloudProjectsModel> mProjectsModel;
    int mPendingDeltaPushes = 0;
    bool mAttachmentsDone = true;
    bool mDeltaWalkStarted = false;
    void maybeExit();
    // kField: END headless auto-sync
};

#endif // QFIELDCLOUDSERVICE_H
