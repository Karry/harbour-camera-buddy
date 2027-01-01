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

#include "PhotosModel.h"

#include <QCoreApplication>
#include <QDebug>
#include <QRunnable>
#include <QSet>

#include <climits>
#include <cstdlib>
#include <memory>

namespace {

// Each refresh owns a cancellation flag. Only the GUI callback touches the model.
template<class Work, class Done>
class PhotoTask final : public QRunnable {
    QSharedPointer<CameraDevice> device;
    QSharedPointer<std::atomic_bool> cancelled;
    Work work;
    Done done;

public:
    PhotoTask(QSharedPointer<CameraDevice> device, QSharedPointer<std::atomic_bool> cancelled,
              Work work, Done done)
        : device(device), cancelled(cancelled), work(work), done(done) {}

    void run() override {
        decltype(work(*device, *cancelled)) response{};
        if (!*cancelled) {
            if (device->isValid()) {
                response = work(*device, *cancelled);
            } else {
                response.result = GP_ERROR_IO;
            }
        }
        // CameraDevice destruction waits for its pool, so release it off the worker.
        QTimer::singleShot(0, QCoreApplication::instance(),
            [device = std::move(device), cancelled = cancelled, done = done, response = std::move(response)]() {
                if (!*cancelled) {
                    done(response);
                }
            });
    }
};

bool connectionLost(int result) {
    return result == GP_ERROR_IO || result == GP_ERROR_TIMEOUT || result == GP_ERROR_IO_USB_FIND ||
           result == GP_ERROR_IO_READ || result == GP_ERROR_IO_WRITE;
}

void setFileInfo(PhotoInfo &photo, const QString &folder, const QString &name, const CameraFileInfo &info) {
    photo.name = name;
    photo.folder = folder;
    photo.fullPath = folder + (folder.endsWith('/') ? "" : "/") + name;
    if (info.file.fields & GP_FILE_INFO_SIZE) {
        photo.size = info.file.size;
    }
    if (info.file.fields & GP_FILE_INFO_MTIME) {
        photo.dateTime = QDateTime::fromTime_t(info.file.mtime);
    }
    if (info.file.fields & GP_FILE_INFO_TYPE) {
        photo.mimeType = QString::fromUtf8(info.file.type);
    }
    if ((info.file.fields & GP_FILE_INFO_WIDTH) && (info.file.fields & GP_FILE_INFO_HEIGHT)) {
        photo.dimensions = QSize(info.file.width, info.file.height);
    }
}

using Photos = QList<QSharedPointer<PhotoInfo>>;

int scanCameraFolders(const CameraDevice &device, const std::atomic_bool &cancelled, Photos &photos) {
    CameraList *rawList = nullptr;
    int ret = gp_list_new(&rawList);
    if (ret != GP_OK) {
        return ret;
    }
    std::unique_ptr<CameraList, decltype(&gp_list_free)> list(rawList, gp_list_free);
    QStringList folders = {"/"};
    QSet<QString> visited;
    while (!folders.isEmpty() && !cancelled) {
        const QString folder = folders.takeFirst();
        if (visited.contains(folder)) {
            continue;
        }
        visited.insert(folder);
        const QByteArray path = folder.toUtf8();
        ret = gp_camera_folder_list_files(device.camera, path.constData(), list.get(), device.context);
        if (ret != GP_OK && ret != GP_ERROR_NOT_SUPPORTED) {
            return ret;
        }
        const int count = ret == GP_OK ? gp_list_count(list.get()) : 0;
        for (int i = 0; i < count && !cancelled; ++i) {
            const char *name = nullptr;
            ret = gp_list_get_name(list.get(), i, &name);
            if (ret != GP_OK) {
                return ret;
            }
            CameraFileInfo info{};
            ret = gp_camera_file_get_info(device.camera, path.constData(), name, &info, device.context);
            if (connectionLost(ret)) {
                return ret;
            }
            if (ret != GP_OK) {
                qWarning() << "Failed to get file info for" << name << gp_result_as_string(ret);
                info = {};
            }
            auto photo = QSharedPointer<PhotoInfo>::create();
            setFileInfo(*photo, folder, QString::fromUtf8(name), info);
            photos.append(photo);
        }
        if (cancelled) {
            return GP_ERROR_CANCEL;
        }
        ret = gp_camera_folder_list_folders(device.camera, path.constData(), list.get(), device.context);
        if (ret == GP_ERROR_NOT_SUPPORTED) {
            continue;
        }
        if (ret != GP_OK) {
            return ret;
        }
        const int folderCount = gp_list_count(list.get());
        for (int i = 0; i < folderCount; ++i) {
            const char *name = nullptr;
            ret = gp_list_get_name(list.get(), i, &name);
            if (ret != GP_OK) {
                return ret;
            }
            folders.append(folder + (folder.endsWith('/') ? "" : "/") + QString::fromUtf8(name));
        }
    }
    return GP_OK;
}

struct Listing {
    int result = GP_OK;
    Photos photos;
};

Listing listPhotos(const CameraDevice &device, const std::atomic_bool &cancelled) {
    Listing listing;
    uint32_t *handles = nullptr;
    uint32_t count = 0;
    listing.result = gp_camera_list_handles(device.camera, &handles, &count, device.context);
    std::unique_ptr<uint32_t, decltype(&std::free)> storage(handles, std::free);
    if (listing.result == GP_ERROR_NOT_SUPPORTED) {
        listing.result = scanCameraFolders(device, cancelled, listing.photos);
    } else if (listing.result == GP_OK) {
        if (count > INT_MAX) {
            listing.result = GP_ERROR_FIXED_LIMIT_EXCEEDED;
            return listing;
        }
        listing.photos.reserve(static_cast<int>(count));
        // PTP handles are opaque. Reverse the camera's order, not their numeric values.
        for (uint32_t i = count; i > 0 && !cancelled; --i) {
            auto photo = QSharedPointer<PhotoInfo>::create();
            photo->handle = handles[i - 1];
            listing.photos.append(photo);
        }
    }
    return listing;
}

struct Metadata {
    int result;
    int isFolder = 0;
    CameraFilePath path{};
    CameraFileInfo info{};
};

struct Preview {
    int result;
    QByteArray data;
};

Preview readPreview(const CameraDevice &device, uint32_t handle, const QString &folder, const QString &name) {
    Preview preview;
    CameraFile *file = nullptr;
    preview.result = gp_file_new(&file);
    if (preview.result != GP_OK) {
        return preview;
    }
    preview.result = handle
        ? gp_camera_object_get(device.camera, handle, GP_FILE_TYPE_PREVIEW, file, device.context)
        : gp_camera_file_get(device.camera, folder.toUtf8().constData(), name.toUtf8().constData(),
                             GP_FILE_TYPE_PREVIEW, file, device.context);
    if (preview.result == GP_OK) {
        const char *data = nullptr;
        unsigned long size = 0;
        preview.result = gp_file_get_data_and_size(file, &data, &size);
        if (preview.result == GP_OK && size > 0 && size <= INT_MAX) {
            preview.data = QByteArray(data, static_cast<int>(size));
        } else if (preview.result == GP_OK) {
            preview.result = GP_ERROR_CORRUPTED_DATA;
        }
    }
    gp_file_free(file);
    return preview;
}

} // namespace

QString PhotoInfo::toString() const {
    return QString("%1/%2 (%3, %4)")
        .arg(folder)
        .arg(name)
        .arg(sizeString())
        .arg(dateTime.toString());
}

QString PhotoInfo::sizeString() const {
    if (name.isEmpty()) {
        return {};
    }
    if (size < 1024) {
        return QString("%1 B").arg(size);
    } else if (size < 1024 * 1024) {
        return QString("%1 KB").arg(size / 1024);
    } else {
        return QString("%1 MB").arg(size / (1024 * 1024));
    }
}

PhotosModel::PhotosModel(QObject *parent)
    : QAbstractListModel(parent)
{
}

PhotosModel::~PhotosModel() {
    if (cancelled) {
        *cancelled = true;
    }
}

int PhotosModel::rowCount(const QModelIndex &parent) const {
    Q_UNUSED(parent)
    return photos.size();
}

QVariant PhotosModel::data(const QModelIndex &index, int role) const {
    if (!index.isValid() || index.row() >= photos.size()) {
        return QVariant();
    }

    auto photo = photos.at(index.row());
    switch (role) {
    case NameRole:
        return photo->name;
    case FolderRole:
        return photo->folder;
    case FullPathRole:
        return photo->fullPath;
    case DateTimeRole:
        return photo->dateTime;
    case SizeRole:
        return photo->size;
    case SizeStringRole:
        return photo->sizeString();
    case MimeTypeRole:
        return photo->mimeType;
    case DimensionsRole:
        return photo->dimensions;
    case SelectedRole:
        return photo->selected;
    case ThumbnailAvailableRole:
        return photo->thumbnailAvailable;
    case ThumbnailDataRole:
        return photo->thumbnailData;
    case ThumbnailBase64Role:
        return QString::fromUtf8(photo->thumbnailData.toBase64());
    case MetadataFailedRole:
        return photo->metadataFailed;
    case ThumbnailFailedRole:
        return photo->thumbnailFailed;
    default:
        return QVariant();
    }
}

QHash<int, QByteArray> PhotosModel::roleNames() const {
    QHash<int, QByteArray> roles;
    roles[NameRole] = "name";
    roles[FolderRole] = "folder";
    roles[FullPathRole] = "fullPath";
    roles[DateTimeRole] = "dateTime";
    roles[SizeRole] = "size";
    roles[SizeStringRole] = "sizeString";
    roles[MimeTypeRole] = "mimeType";
    roles[DimensionsRole] = "dimensions";
    roles[SelectedRole] = "selected";
    roles[ThumbnailAvailableRole] = "thumbnailAvailable";
    roles[ThumbnailDataRole] = "thumbnailData";
    roles[ThumbnailBase64Role] = "thumbnailBase64";
    roles[MetadataFailedRole] = "metadataFailed";
    roles[ThumbnailFailedRole] = "thumbnailFailed";
    return roles;
}

Qt::ItemFlags PhotosModel::flags(const QModelIndex &index) const {
    if (!index.isValid()) {
        return Qt::NoItemFlags;
    }
    return Qt::ItemIsEnabled | Qt::ItemIsSelectable;
}

bool PhotosModel::setData(const QModelIndex &index, const QVariant &value, int role) {
    if (!index.isValid() || index.row() >= photos.size() || role != SelectedRole) {
        return false;
    }
    selectPhoto(index.row(), value.toBool());
    return true;
}

void PhotosModel::setCamera(const QVariant &cameraVariant) {
    camera = cameraVariant.value<QSharedPointer<CameraDevice>>();
    cameraName = camera ? camera->model : QString();
    emit cameraNameChanged();
    refresh();
}

void PhotosModel::refresh() {
    if (cancelled) {
        *cancelled = true;
    }
    cancelled = QSharedPointer<std::atomic_bool>::create(false);
    loading = true;
    taskActive = false;
    loadErrorMessage.clear();
    emit loadErrorChanged();
    emit loadingChanged();

    beginResetModel();
    previews.clear();
    photos.clear();
    selectionCursor = 0;
    selectedCount = 0;
    pendingSelections = 0;
    failedSelections = 0;
    endResetModel();
    emit countChanged();
    emit selectedCountChanged();

    if (!camera || !camera->isValid() || !camera->context || !camera->threadPool) {
        fail(QObject::tr("Camera not available or not connected"));
        return;
    }
    camera->threadPool->start(new PhotoTask(camera, cancelled, listPhotos, [this](const Listing &listing) {
        if (listing.result != GP_OK) {
            fail(tr("Failed to list photos: %1").arg(gp_result_as_string(listing.result)));
            return;
        }
        beginResetModel();
        photos = listing.photos;
        endResetModel();
        loading = false;
        emit countChanged();
        emit loadingChanged();
        loadNext();
    }));
}

void PhotosModel::fail(const QString &message) {
    qWarning() << message;
    loadErrorMessage = message;
    emit loadErrorChanged();
    if (loading) {
        loading = false;
        emit loadingChanged();
    }
    emit error(message);
}

void PhotosModel::loadThumbnail(int row) {
    const auto photo = getPhotoAt(row);
    if (!photo || photo->thumbnailAvailable || photo->thumbnailFailed || photo->metadataFailed) {
        return;
    }
    const QPersistentModelIndex request(index(row));
    if (!previews.contains(request)) {
        previews.append(request);
        loadNext();
    }
}

void PhotosModel::cancelThumbnail(int row) {
    previews.removeAll(index(row));
}

void PhotosModel::loadNext() {
    if (loading || taskActive || !loadErrorMessage.isEmpty()) {
        return;
    }
    if (!camera || !camera->isValid() || !camera->threadPool) {
        fail(QObject::tr("Camera not available or not connected"));
        return;
    }

    // Submit just one operation so a scroll can replace the waiting requests.
    while (!previews.isEmpty()) {
        const int row = previews.first().row();
        const auto photo = getPhotoAt(row);
        if (!photo || photo->metadataFailed || photo->thumbnailFailed || photo->thumbnailAvailable) {
            previews.removeFirst();
        } else if (photo->name.isEmpty()) {
            return loadMetadata(row);
        } else {
            return loadPreview(row);
        }
    }
    while (pendingSelections > failedSelections && selectionCursor < photos.size()) {
        const auto &photo = photos.at(selectionCursor);
        if (photo->needsSelectionInfo() && !photo->metadataFailed) {
            return loadMetadata(selectionCursor);
        }
        ++selectionCursor;
    }
}

void PhotosModel::loadMetadata(int row) {
    taskActive = true;
    camera->threadPool->start(new PhotoTask(camera, cancelled,
        [handle = photos.at(row)->handle](const CameraDevice &device, const std::atomic_bool &) {
            Metadata metadata;
            metadata.result = gp_camera_object_info(device.camera, handle, &metadata.path, &metadata.info,
                                                    &metadata.isFolder, device.context);
            return metadata;
        },
        [this, row](const Metadata &metadata) {
            auto photo = photos.at(row);
            const bool pending = photo->needsSelectionInfo();
            if (metadata.result != GP_OK) {
                qWarning() << "Failed to read object" << photo->handle << gp_result_as_string(metadata.result);
                photo->metadataFailed = true;
                failedSelections += pending;
                emit dataChanged(index(row), index(row), {MetadataFailedRole});
                if (connectionLost(metadata.result)) {
                    fail(QObject::tr("Camera not available or not connected"));
                }
            } else if (metadata.isFolder) {
                beginRemoveRows({}, row, row);
                setSelection(row, false);
                photos.removeAt(row);
                if (selectionCursor > row) {
                    --selectionCursor;
                }
                endRemoveRows();
                emit countChanged();
            } else {
                setFileInfo(*photo, QString::fromUtf8(metadata.path.folder), QString::fromUtf8(metadata.path.name),
                            metadata.info);
                if (pending) {
                    --pendingSelections;
                }
                if (photo->selectIfJpeg) {
                    setSelection(row, true, true);
                }
                emit dataChanged(index(row), index(row));
            }
            if (pending) {
                emit selectedCountChanged();
            }
            taskActive = false;
            loadNext();
        }), -1);
}

void PhotosModel::loadPreview(int row) {
    taskActive = true;
    const auto photo = photos.at(row);
    camera->threadPool->start(new PhotoTask(camera, cancelled,
        [handle = photo->handle, folder = photo->folder, name = photo->name]
        (const CameraDevice &device, const std::atomic_bool &) {
            return readPreview(device, handle, folder, name);
        },
        [this, row](const Preview &preview) {
            auto photo = photos.at(row);
            photo->thumbnailData = preview.data;
            photo->thumbnailAvailable = preview.result == GP_OK;
            photo->thumbnailFailed = !photo->thumbnailAvailable;
            if (photo->thumbnailFailed) {
                qWarning() << "Failed to load preview for" << photo->fullPath << gp_result_as_string(preview.result);
                if (connectionLost(preview.result)) {
                    fail(QObject::tr("Camera not available or not connected"));
                }
            }
            emit dataChanged(index(row), index(row),
                             {ThumbnailAvailableRole, ThumbnailDataRole, ThumbnailBase64Role, ThumbnailFailedRole});
            emit thumbnailLoaded(row);
            taskActive = false;
            loadNext();
        }), -1);
}

void PhotosModel::setSelection(int row, bool select, bool ifJpeg) {
    auto &photo = *photos.at(row);
    const bool wasPending = photo.needsSelectionInfo();
    const bool wasSelected = photo.selected;
    photo.selectIfJpeg = ifJpeg && photo.name.isEmpty();
    photo.selected = select && (!ifJpeg || photo.name.endsWith(".jpg", Qt::CaseInsensitive) ||
                               photo.name.endsWith(".jpeg", Qt::CaseInsensitive));
    selectedCount += photo.selected - wasSelected;
    const int change = photo.needsSelectionInfo() - wasPending;
    pendingSelections += change;
    if (photo.metadataFailed) {
        failedSelections += change;
    }
    if (change > 0) {
        selectionCursor = qMin(selectionCursor, row);
    }
}

void PhotosModel::selectMatching(bool select, bool onlyJpegs) {
    if (photos.isEmpty()) {
        return;
    }
    for (int row = 0; row < photos.size(); ++row) {
        setSelection(row, select, onlyJpegs);
    }
    emit dataChanged(index(0), index(photos.size() - 1), {SelectedRole});
    emit selectedCountChanged();
    loadNext();
}

void PhotosModel::selectAll(bool select) {
    selectMatching(select, false);
}

void PhotosModel::selectJpegs() {
    selectMatching(true, true);
}

void PhotosModel::selectPhoto(int row, bool select) {
    const auto photo = getPhotoAt(row);
    if (!photo || (photo->selected == select && !photo->selectIfJpeg)) {
        return;
    }
    setSelection(row, select);
    emit dataChanged(index(row), index(row), {SelectedRole});
    emit selectedCountChanged();
    loadNext();
}

void PhotosModel::toggleSelection(int index) {
    const auto photo = getPhotoAt(index);
    if (photo) {
        selectPhoto(index, !photo->selected);
    }
}

QSharedPointer<PhotoInfo> PhotosModel::getPhotoAt(int index) const {
    return photos.value(index);
}

QVariantList PhotosModel::getSelectedPhotos() const {
    QVariantList selected;
    if (pendingSelections || !loadErrorMessage.isEmpty() || !camera || !camera->isValid()) {
        qWarning() << "Cannot download an incomplete selection";
        return selected;
    }
    for (const auto& photo : photos) {
        if (photo->selected) {
            selected.append(QVariant::fromValue(photo));
        }
    }
    return selected;
}

QVariant PhotosModel::getCamera() const {
    if (!camera) {
        return QVariant();
    }
    return QVariant::fromValue(camera);
}
