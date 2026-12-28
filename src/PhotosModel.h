/*
  Camera Buddy for SailfishOS
  Copyright (C) 2025  Lukáš Karas

  This program is free software; you can redistribute it and/or modify
  it under the terms of the GNU General Public License as published by
  the Free Software Foundation; either version 2 of the License, or
  (at your option) any later version.

  This program is distributed in the hope that it will be useful,
  but WITHOUT ANY WARRANTY; without even the implied warranty of
  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
  GNU General Public License for more details.

  You should have received a copy of the GNU General Public License
  along with this program; if not, write to the Free Software
  Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA  02111-1307  USA
*/

#pragma once

#include <CameraModel.h>

#include <QDateTime>
#include <QPersistentModelIndex>
#include <QSize>

#include <gphoto2/gphoto2.h>

struct PhotoInfo {
    uint32_t handle = 0; // Zero uses the filename-based driver API.
    QString name;
    QString folder;
    QString fullPath;
    QDateTime dateTime;
    qint64 size = 0;
    QString mimeType;
    QSize dimensions;
    bool selected = false;
    bool selectIfJpeg = false;
    bool metadataFailed = false;
    bool thumbnailAvailable = false;
    bool thumbnailFailed = false;
    QByteArray thumbnailData;

    bool needsSelectionInfo() const { return name.isEmpty() && (selected || selectIfJpeg); }
    QString toString() const;
    QString sizeString() const;
};

Q_DECLARE_METATYPE(PhotoInfo*)
Q_DECLARE_METATYPE(QSharedPointer<PhotoInfo>)

class PhotosModel: public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(bool loading READ isLoading NOTIFY loadingChanged)
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)
    Q_PROPERTY(int selectedCount READ getSelectedCount NOTIFY selectedCountChanged)
    Q_PROPERTY(int pendingSelectionCount READ pendingSelectionCount NOTIFY selectedCountChanged)
    Q_PROPERTY(bool selectionFailed READ selectionFailed NOTIFY selectedCountChanged)
    Q_PROPERTY(QString loadError READ loadError NOTIFY loadErrorChanged)
    Q_PROPERTY(QString cameraName READ getCameraName NOTIFY cameraNameChanged)

public slots:
    void refresh();
    void selectAll(bool select = true);
    void selectJpegs();
    void selectPhoto(int index, bool select = true);
    void toggleSelection(int index);
    void loadThumbnail(int index);
    void cancelThumbnail(int index);

signals:
    void loadingChanged();
    void countChanged();
    void selectedCountChanged();
    void loadErrorChanged();
    void cameraNameChanged();
    void thumbnailLoaded(int index);
    void error(const QString &message);

public:
    explicit PhotosModel(QObject *parent = nullptr);
    PhotosModel(const PhotosModel&) = delete;
    PhotosModel(PhotosModel &&) = delete;
    ~PhotosModel();
    PhotosModel& operator=(const PhotosModel&) = delete;
    PhotosModel& operator=(PhotosModel&&) = delete;

    enum Roles {
        NameRole = Qt::UserRole,
        FolderRole = Qt::UserRole + 1,
        FullPathRole = Qt::UserRole + 2,
        DateTimeRole = Qt::UserRole + 3,
        SizeRole = Qt::UserRole + 4,
        SizeStringRole = Qt::UserRole + 5,
        MimeTypeRole = Qt::UserRole + 6,
        DimensionsRole = Qt::UserRole + 7,
        SelectedRole = Qt::UserRole + 8,
        ThumbnailAvailableRole = Qt::UserRole + 9,
        ThumbnailDataRole = Qt::UserRole + 10,
        ThumbnailBase64Role = Qt::UserRole + 11,
        MetadataFailedRole = Qt::UserRole + 12,
        ThumbnailFailedRole = Qt::UserRole + 13
    };
    Q_ENUM(Roles)

    Q_INVOKABLE int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    Q_INVOKABLE QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;
    Q_INVOKABLE Qt::ItemFlags flags(const QModelIndex &index) const override;
    Q_INVOKABLE bool setData(const QModelIndex &index, const QVariant &value, int role) override;

    Q_INVOKABLE bool isLoading() const { return loading; }
    Q_INVOKABLE int getSelectedCount() const { return selectedCount; }
    int pendingSelectionCount() const { return pendingSelections; }
    bool selectionFailed() const { return failedSelections > 0; }
    QString loadError() const { return loadErrorMessage; }
    Q_INVOKABLE QString getCameraName() const { return cameraName; }
    Q_INVOKABLE QSharedPointer<PhotoInfo> getPhotoAt(int index) const;
    Q_INVOKABLE QVariantList getSelectedPhotos() const;
    Q_INVOKABLE QVariant getCamera() const;
    Q_INVOKABLE void setCamera(const QVariant &cameraVariant);

private:
    void loadNext();
    void loadMetadata(int row);
    void loadPreview(int row);
    void fail(const QString &message);
    void setSelection(int row, bool select, bool ifJpeg = false);
    void selectMatching(bool select, bool onlyJpegs);

    QList<QSharedPointer<PhotoInfo>> photos;
    QSharedPointer<CameraDevice> camera;
    QString cameraName;
    QString loadErrorMessage;
    QSharedPointer<std::atomic_bool> cancelled;
    QList<QPersistentModelIndex> previews;
    bool loading = false;
    bool taskActive = false;
    int selectedCount = 0;
    int pendingSelections = 0;
    int failedSelections = 0;
    int selectionCursor = 0;
};
