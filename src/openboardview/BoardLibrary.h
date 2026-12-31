#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>
#include <ctime>
#include <string>
#include <thread>
#include <vector>

#include "filesystem_impl.h"

enum class LibrarySort {
	Name = 0,
	Folder,
	Format,
	Modified,
	Size,
};

// A board file discovered while scanning the associated folders (or restored
// from the persistent cache).
struct LibraryBoard {
	std::string path;      // absolute UTF-8 path
	std::string name;      // file name including extension
	std::string extension; // lowercase extension, without the dot
	std::string format;    // short detected format name, e.g. "BRD"
	std::string root;      // associated folder this file was found under (UTF-8)
	std::string folder;    // relative sub-folder inside root, empty when directly in root
	uintmax_t size    = 0; // size in bytes
	std::time_t modified = 0; // last write time
	bool missing      = false; // cached entry whose file no longer exists at `path`
};

// Keeps a list of user-associated folders and discovers supported board files
// inside them (recursively) in a background worker thread.
//
// Features:
//  - Persistent cache of the discovered boards (stored next to the executable
//    when possible, with a user-data fallback) so the list survives restarts,
//    including entries whose files disappeared (flagged as `missing`).
//  - Incremental rescans: unchanged files (same path, size and modification
//    time) are reused from memory/cache without reading them again.
//  - Folder watching: CheckWatch() periodically starts an incremental rescan.
//  - Relocation/removal of cached entries that no longer exist on disk.
//
// Threading contract: folders, boards and Save()/Load()/SaveCache()/LoadCache()
// are owned by the UI thread. StartScan()/CancelScan()/Poll()/CheckWatch() must
// be called from the UI thread; only the worker thread touches the pending
// result buffer while a scan runs.
class BoardLibrary {
  public:
	BoardLibrary();
	~BoardLibrary();

	void SetStoragePath(const std::string &path);
	const std::string &StoragePath() const { return storage_path_; }

	// Load/save the associated folder list (one UTF-8 path per line).
	bool Load();
	bool Save() const;

	// Cache directory: tries `primary_utf8` (e.g. <exe dir>/obv_cache), creating
	// it when missing; falls back to `fallback_utf8` when it is not writable.
	void SetCacheDirectory(const std::string &primary_utf8, const std::string &fallback_utf8 = {});
	const std::string &CacheDirectory() const { return cache_dir_; }
	const std::string &CacheFilePath() const { return cache_file_; }
	bool CacheUsingFallback() const { return cache_fallback_; }
	bool HasCacheDirectory() const { return !cache_file_.empty(); }
	// Load/save cached boards. LoadCache() flags entries whose file is missing.
	bool LoadCache();
	bool SaveCache() const;

	const std::vector<std::string> &Folders() const { return folders_; }
	const std::vector<LibraryBoard> &Boards() const { return boards_; }
	// Incremented whenever boards or folders change (used to invalidate UI caches).
	uint64_t Version() const { return version_; }

	// Adds a folder (validating and de-duplicating it). Returns true when added.
	bool AddFolder(const std::string &folder_utf8, std::string *message = nullptr);
	void RemoveFolder(size_t index);
	bool HasFolder(const std::string &folder_utf8) const;

	// Starts a fresh incremental background scan, cancelling any running one.
	void StartScan();
	// Cancels a running scan (blocks briefly until the worker stops).
	void CancelScan();
	// Cancels and releases the worker; call on shutdown.
	void Shutdown() { CancelScan(); }

	// Applies finished scan results. Call every frame from the UI thread.
	// Returns true when new results were applied (the board list may be unchanged).
	bool Poll();

	// Folder watching: periodically triggers an incremental rescan.
	void SetWatchEnabled(bool enabled);
	bool IsWatchEnabled() const { return watch_enabled_; }
	void SetWatchIntervalSeconds(int seconds);
	int WatchIntervalSeconds() const { return watch_interval_seconds_; }
	// Call every main-loop iteration from the UI thread; returns true when it
	// started a scan.
	bool CheckWatch();

	// Returns indices into Boards() matching all whitespace-separated terms of
	// `search` (case-insensitive) in name, folder, root, format or extension,
	// sorted according to `sort`. An empty search returns every board.
	std::vector<size_t> Query(const std::string &search, LibrarySort sort, bool ascending) const;

	// Cache maintenance for entries whose files moved or were deleted.
	bool RelocateBoard(const std::string &old_path_utf8,
	                   const std::string &new_path_utf8,
	                   std::string *message                 = nullptr,
	                   std::string *result_path_utf8        = nullptr);
	bool AutoLocateMissing(const std::string &old_path_utf8,
	                       std::string *found_path_utf8  = nullptr,
	                       std::string *message          = nullptr);
	bool RemoveCachedBoard(const std::string &path_utf8);
	// Bulk cache maintenance: remove every entry flagged missing, try to
	// relocate every missing entry among current associated-folder candidates,
	// or drop every cached board entry while keeping associated folders.
	size_t RemoveMissing();
	size_t RelocateMissing();
	size_t ClearCachedBoards();

	// Helpers shared with the UI.
	static bool IsSupportedExtension(const std::string &ext_lower);
	static bool FolderExists(const std::string &folder_utf8);
	static std::string NormalizeFolder(const std::string &folder_utf8);
	static bool PathsEqual(const std::string &a, const std::string &b);

	bool IsScanning() const { return scanning_.load(); }
	uint64_t EntriesVisited() const { return entries_visited_.load(); }
	uint64_t CandidatesChecked() const { return candidates_checked_.load(); }
	uint64_t FoundCount() const { return found_count_.load(); }
	uint64_t ReusedCount() const { return reused_count_.load(); }

  private:
	void WorkerScan(std::vector<std::string> roots, std::vector<LibraryBoard> known);
	static bool IsRegularFile(const std::string &path_utf8);
	static bool IsPathInsideFolder(const std::string &folder_utf8, const std::string &file_utf8);

	std::string storage_path_;
	std::vector<std::string> folders_;
	std::vector<LibraryBoard> boards_;

	std::string cache_dir_;
	std::string cache_file_;
	bool cache_fallback_ = false;

	bool watch_enabled_         = false;
	int watch_interval_seconds_ = 5;
	std::chrono::steady_clock::time_point next_watch_check_{};

	std::vector<LibraryBoard> pending_boards_;
	std::atomic<bool> pending_ready_{false};
	std::atomic<bool> scanning_{false};
	std::atomic<bool> scan_cancel_{false};
	std::atomic<uint64_t> entries_visited_{0};
	std::atomic<uint64_t> candidates_checked_{0};
	std::atomic<uint64_t> found_count_{0};
	std::atomic<uint64_t> reused_count_{0};
	std::thread worker_;
	uint64_t version_ = 0;
};
