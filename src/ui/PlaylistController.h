#pragma once

#include <QAbstractListModel>
#include <QHash>
#include <QList>
#include <QUrl>
#include <QVariant>

#include "core/models/playlist.h"
#include "export/ExportModel.h"

namespace opendeck {
namespace library {
class DatabaseManager;
}

namespace ui {

// PlaylistController exposes the playlists of the local library to QML and
// runs the export to a Pioneer media.
//
// It is the boundary between the UI and the library and export layers; all
// the heavy lifting happens in those layers, which can be tested without a
// GUI.
class PlaylistController : public QAbstractListModel {
    Q_OBJECT
    // Properties, not methods: QML bindings need values that reevaluate when
    // the model changes, and a Q_INVOKABLE read without parentheses is a JS
    // function object instead of the count.
    Q_PROPERTY(QString lastError READ lastError NOTIFY errorChanged)
    Q_PROPERTY(int playlistCount READ playlistCount NOTIFY playlistsChanged)
    Q_PROPERTY(int totalTrackCount READ totalTrackCount NOTIFY playlistsChanged)
  public:
    enum Roles {
        IdRole = Qt::UserRole + 1,
        NameRole,
        TrackCountRole,
        IsFolderRole,
        ParentIdRole,
        DepthRole,
    };
    Q_ENUM(Roles)

    explicit PlaylistController(library::DatabaseManager& db, QObject* parent = nullptr);

    // QAbstractListModel
    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    // Playlist management.
    Q_INVOKABLE int playlistCount() const;
    // Number of distinct tracks across all playlists.
    Q_INVOKABLE int totalTrackCount() const;
    QString lastError() const { return m_lastError; }
    Q_INVOKABLE qint64 createPlaylist(const QString& name, qint64 parentId = 0, bool folder = false);
    Q_INVOKABLE bool movePlaylist(qint64 id, qint64 parentId, qint64 beforeId = 0);
    Q_INVOKABLE bool moveTrack(qint64 playlistId, qint64 trackId, qint64 beforeTrackId);
    Q_INVOKABLE bool editTracks(qint64 playlistId, const QList<qint64>& ids, bool remove = false);
    Q_INVOKABLE QVariantList folders() const;
    Q_INVOKABLE QVariantMap exportSummary(const QList<qint64>& ids, bool all,
                                          bool useWavForFlac = false) const;
    QList<qint64> exportTrackIds(const QList<qint64>& ids, bool all) const;
    QList<core::Playlist> exportPlaylists(const QList<qint64>& ids, bool all) const;
    Q_INVOKABLE bool removePlaylist(qint64 playlistId);
    Q_INVOKABLE bool renamePlaylist(qint64 playlistId, const QString& name);
    Q_INVOKABLE bool removeTrack(qint64 playlistId, qint64 trackId);
    Q_INVOKABLE bool addTrack(qint64 playlistId, qint64 trackId);
    Q_INVOKABLE QList<qint64> trackIds(qint64 playlistId) const;
    // Number of tracks in this playlist whose audio file is missing on disk.
    Q_INVOKABLE int playlistMissingCount(qint64 playlistId) const;
    // Duplicates a playlist (tracks and order preserved) under a "Copia de …"
    // name in the same folder. Returns the new playlist id, or 0 on failure.
    Q_INVOKABLE qint64 duplicatePlaylist(qint64 playlistId);

    // Writes an export of every playlist that holds tracks to the given
    // directory, and validates what it wrote. Returns an empty string on
    // success, or a description of the problem.
    // Builds the description of the export on the caller's thread. The result
    // is self contained (the analysis data is already loaded), so the actual
    // write can be handed to a worker thread.
    [[nodiscard]] device::ExportLibrary buildExportLibrary(const QList<qint64>& ids = {}, bool all = true,
                                                                  bool useWavForFlac = false,
                                                                  const QString& extensionFile = {}) const;

    // Synchronous export, kept for tests and headless callers. The UI uses
    // ExportController, which does the same work off the GUI thread.
    Q_INVOKABLE QString exportTo(const QVariant& destination);
    Q_INVOKABLE QString validate(const QVariant& destination);

    // Converts a path or a QUrl coming from QML into a local file path.
    [[nodiscard]] static QString localPath(const QVariant& value);

  signals:
    void playlistsChanged();
    void errorChanged();
    void exportFinished(bool success, const QString& message);

  public slots:
    void reload();

  private:
    bool fail(const QString& message);
    QString m_lastError;

    library::DatabaseManager& m_db;
    QList<core::Playlist> m_playlists;
};

} // namespace ui
} // namespace opendeck
