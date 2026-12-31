#include "BoardLibrary.h"

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <set>
#include <unordered_map>
#include <utility>

#include "FileFormats/BoardFormat.h"
#include "I18n.h"
#include "utils.h"

namespace {

char LowerAscii(char c) {
	return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
}

std::string ToLowerAscii(std::string s) {
	for (char &c : s) c = LowerAscii(c);
	return s;
}

int CompareInsensitive(const std::string &a, const std::string &b) {
	const size_t n = std::min(a.size(), b.size());
	for (size_t i = 0; i < n; ++i) {
		const unsigned char ca = static_cast<unsigned char>(LowerAscii(a[i]));
		const unsigned char cb = static_cast<unsigned char>(LowerAscii(b[i]));
		if (ca != cb) return ca < cb ? -1 : 1;
	}
	if (a.size() == b.size()) return 0;
	return a.size() < b.size() ? -1 : 1;
}

std::vector<std::string> SearchTokens(const std::string &query) {
	std::vector<std::string> tokens;
	std::string current;
	for (char c : query) {
		if (c == ' ' || c == '\t') {
			if (!current.empty()) {
				tokens.push_back(current);
				current.clear();
			}
		} else {
			current.push_back(LowerAscii(c));
		}
	}
	if (!current.empty()) tokens.push_back(current);
	return tokens;
}

std::string TrimLine(const std::string &line) {
	size_t start = 0;
	while (start < line.size() && (line[start] == ' ' || line[start] == '\t')) start++;
	size_t end = line.size();
	while (end > start && (line[end - 1] == '\r' || line[end - 1] == '\n' || line[end - 1] == ' ' || line[end - 1] == '\t')) end--;
	return line.substr(start, end - start);
}

// Key used to detect duplicate files/folders (case-insensitive on Windows).
std::string PathKey(const std::string &path) {
#ifdef _WIN32
	return ToLowerAscii(path);
#else
	return path;
#endif
}

std::time_t FileTimeToTimeT(const filesystem::file_time_type &ft) {
	using namespace std::chrono;
	const auto now_file = filesystem::file_time_type::clock::now();
	const auto now_sys  = system_clock::now();
	auto sctp           = time_point_cast<system_clock::duration>(ft - now_file + now_sys);
	return system_clock::to_time_t(sctp);
}

std::string EscapeField(const std::string &value) {
	std::string out;
	out.reserve(value.size() + 8);
	for (char c : value) {
		switch (c) {
			case '\\': out += "\\\\"; break;
			case '\t': out += "\\t"; break;
			case '\n': out += "\\n"; break;
			case '\r': out += "\\r"; break;
			default: out.push_back(c); break;
		}
	}
	return out;
}

std::string UnescapeField(const std::string &value) {
	std::string out;
	out.reserve(value.size());
	for (size_t i = 0; i < value.size(); ++i) {
		if (value[i] == '\\' && i + 1 < value.size()) {
			const char next = value[++i];
			switch (next) {
				case '\\': out.push_back('\\'); break;
				case 't': out.push_back('\t'); break;
				case 'n': out.push_back('\n'); break;
				case 'r': out.push_back('\r'); break;
				default: out.push_back(next); break;
			}
		} else {
			out.push_back(value[i]);
		}
	}
	return out;
}

std::vector<std::string> SplitTsvLine(const std::string &line) {
	std::vector<std::string> fields;
	size_t start = 0;
	while (true) {
		const size_t pos = line.find('\t', start);
		if (pos == std::string::npos) {
			fields.push_back(line.substr(start));
			break;
		}
		fields.push_back(line.substr(start, pos - start));
		start = pos + 1;
	}
	return fields;
}

void SortBoardsByPath(std::vector<LibraryBoard> &boards) {
	std::sort(boards.begin(), boards.end(), [](const LibraryBoard &a, const LibraryBoard &b) {
		const std::string ka = PathKey(a.path);
		const std::string kb = PathKey(b.path);
		if (ka != kb) return ka < kb;
		return a.path < b.path;
	});
}

bool BoardsEquivalent(const std::vector<LibraryBoard> &a, const std::vector<LibraryBoard> &b) {
	if (a.size() != b.size()) return false;
	for (size_t i = 0; i < a.size(); ++i) {
		const LibraryBoard &x = a[i];
		const LibraryBoard &y = b[i];
		if (x.path != y.path || x.name != y.name || x.extension != y.extension || x.format != y.format || x.root != y.root ||
		    x.folder != y.folder || x.size != y.size || x.modified != y.modified || x.missing != y.missing) {
			return false;
		}
	}
	return true;
}

bool EnsureWritableDirectory(const std::string &dir_utf8) {
	if (dir_utf8.empty()) return false;
	const filesystem::path dir = path_from_utf8(dir_utf8);
	std::error_code ec;
	filesystem::create_directories(dir, ec);
	if (ec) return false;
	if (!filesystem::is_directory(dir, ec) || ec) return false;

	// Verify that files can be created in the directory.
	const filesystem::path probe = dir / ".obv_write_test";
	{
		std::ofstream file(probe, std::ios::out | std::ios::binary | std::ios::trunc);
		if (!file.is_open()) return false;
	}
	filesystem::remove(probe, ec);
	return true;
}

std::string RelativeFolder(const std::string &root_utf8, const std::string &parent_utf8) {
	std::string rel;
	if (parent_utf8.size() > root_utf8.size() && parent_utf8.compare(0, root_utf8.size(), root_utf8) == 0) {
		rel = parent_utf8.substr(root_utf8.size());
		while (!rel.empty() && (rel.front() == '/' || rel.front() == '\\')) rel.erase(rel.begin());
	}
	return rel;
}

} // namespace

BoardLibrary::BoardLibrary() {}

BoardLibrary::~BoardLibrary() {
	CancelScan();
}

void BoardLibrary::SetStoragePath(const std::string &path) {
	storage_path_ = path;
}

bool BoardLibrary::Load() {
	folders_.clear();
	if (storage_path_.empty()) return false;

	ifstream file(path_from_utf8(storage_path_), std::ios::in | std::ios::binary);
	if (!file.is_open()) return false;

	std::string line;
	while (std::getline(file, line)) {
		line = TrimLine(line);
		if (line.empty() || line[0] == '#') continue;
		std::string normalized = NormalizeFolder(line);
		if (normalized.empty()) continue;
		if (HasFolder(normalized)) continue;
		folders_.push_back(normalized);
	}
	file.close();
	++version_;
	return true;
}

bool BoardLibrary::Save() const {
	if (storage_path_.empty()) return false;

	ofstream file(path_from_utf8(storage_path_), std::ios::out | std::ios::binary | std::ios::trunc);
	if (!file.is_open()) return false;
	file << "# Carpetas asociadas a la biblioteca de esquemas de OpenBoardView\n";
	file << "# Una ruta UTF-8 por línea\n";
	for (const auto &folder : folders_) {
		file << folder << "\n";
	}
	file.close();
	return true;
}

void BoardLibrary::SetCacheDirectory(const std::string &primary_utf8, const std::string &fallback_utf8) {
	cache_dir_.clear();
	cache_file_.clear();
	cache_fallback_ = false;

	if (EnsureWritableDirectory(primary_utf8)) {
		cache_dir_ = NormalizeFolder(primary_utf8);
	} else if (EnsureWritableDirectory(fallback_utf8)) {
		cache_dir_      = NormalizeFolder(fallback_utf8);
		cache_fallback_ = true;
	}

	if (!cache_dir_.empty()) {
		const filesystem::path file = path_from_utf8(cache_dir_) / "library_cache.tsv";
		cache_file_                = path_to_utf8(file);
	}
}

bool BoardLibrary::LoadCache() {
	boards_.clear();
	if (cache_file_.empty()) {
		++version_;
		return false;
	}

	ifstream file(path_from_utf8(cache_file_), std::ios::in | std::ios::binary);
	if (!file.is_open()) {
		++version_;
		return false;
	}

	bool header_ok = false;
	bool valid     = true;
	std::string line;
	while (std::getline(file, line)) {
		if (!line.empty() && line.back() == '\r') line.pop_back();
		if (!header_ok) {
			const std::vector<std::string> fields = SplitTsvLine(line);
			if (fields.size() < 2 || fields[0] != "OBV_LIBRARY_CACHE" || fields[1] != "1") {
				valid = false;
				break;
			}
			header_ok = true;
			continue;
		}
		if (line.empty() || line[0] != 'B') continue;
		const std::vector<std::string> fields = SplitTsvLine(line);
		if (fields.size() < 9 || fields[0] != "B") continue;

		LibraryBoard board;
		board.path      = UnescapeField(fields[1]);
		board.name      = UnescapeField(fields[2]);
		board.extension = UnescapeField(fields[3]);
		board.format    = UnescapeField(fields[4]);
		board.root      = UnescapeField(fields[5]);
		board.folder    = UnescapeField(fields[6]);
		if (board.path.empty() || board.name.empty()) continue;

		errno             = 0;
		char *end         = nullptr;
		const std::string size_str = fields[7];
		board.size        = static_cast<uintmax_t>(std::strtoull(size_str.c_str(), &end, 10));
		if (end == size_str.c_str()) board.size = 0;
		const std::string time_str = fields[8];
		board.modified    = static_cast<std::time_t>(std::strtoll(time_str.c_str(), &end, 10));
		if (end == time_str.c_str()) board.modified = 0;

		board.missing = !IsRegularFile(board.path);
		boards_.push_back(std::move(board));
	}
	file.close();

	if (!header_ok || !valid) {
		boards_.clear();
		++version_;
		return false;
	}

	SortBoardsByPath(boards_);
	++version_;
	return true;
}

bool BoardLibrary::SaveCache() const {
	if (cache_file_.empty()) return false;

	filesystem::path final_path = path_from_utf8(cache_file_);
	filesystem::path tmp_path   = final_path;
	tmp_path += ".tmp";

	{
		ofstream file(tmp_path, std::ios::out | std::ios::binary | std::ios::trunc);
		if (!file.is_open()) return false;
		file << "OBV_LIBRARY_CACHE\t1\n";
		for (const auto &board : boards_) {
			file << "B\t" << EscapeField(board.path) << '\t' << EscapeField(board.name) << '\t' << EscapeField(board.extension) << '\t'
			     << EscapeField(board.format) << '\t' << EscapeField(board.root) << '\t' << EscapeField(board.folder) << '\t'
			     << static_cast<unsigned long long>(board.size) << '\t' << static_cast<long long>(board.modified) << '\n';
		}
		file.flush();
		if (!file.good()) {
			file.close();
			std::error_code ec;
			filesystem::remove(tmp_path, ec);
			return false;
		}
	}

	std::error_code ec;
	filesystem::remove(final_path, ec);
	ec.clear();
	filesystem::rename(tmp_path, final_path, ec);
	if (ec) {
		filesystem::remove(tmp_path, ec);
		return false;
	}
	return true;
}

std::string BoardLibrary::NormalizeFolder(const std::string &folder_utf8) {
	if (folder_utf8.empty()) return {};
	filesystem::path p = path_from_utf8(folder_utf8);
	std::error_code ec;
	filesystem::path normalized = filesystem::weakly_canonical(p, ec);
	if (ec) {
		ec.clear();
		normalized = filesystem::absolute(p, ec);
		if (ec) normalized = p;
	}
	std::string s = path_to_utf8(normalized);
	// Strip trailing separators except for root paths ("/" or "C:\").
	while (s.size() > 1 && (s.back() == '/' || s.back() == '\\')) {
		if (s.size() == 3 && s[1] == ':') break;
		s.pop_back();
	}
	return s;
}

bool BoardLibrary::FolderExists(const std::string &folder_utf8) {
	if (folder_utf8.empty()) return false;
	std::error_code ec;
	return filesystem::is_directory(path_from_utf8(folder_utf8), ec) && !ec;
}

bool BoardLibrary::IsRegularFile(const std::string &path_utf8) {
	if (path_utf8.empty()) return false;
	std::error_code ec;
	return filesystem::is_regular_file(path_from_utf8(path_utf8), ec) && !ec;
}

bool BoardLibrary::IsPathInsideFolder(const std::string &folder_utf8, const std::string &file_utf8) {
	const std::string folder = PathKey(folder_utf8);
	const std::string file   = PathKey(file_utf8);
	if (folder.empty() || file.size() <= folder.size() || file.compare(0, folder.size(), folder) != 0) return false;
	if (folder.back() == '/' || folder.back() == '\\') return true;
	const char sep = file[folder.size()];
	return sep == '/' || sep == '\\';
}

bool BoardLibrary::HasFolder(const std::string &folder_utf8) const {
	const std::string normalized = NormalizeFolder(folder_utf8);
	const std::string key        = PathKey(normalized);
	for (const auto &folder : folders_) {
		if (PathKey(folder) == key) return true;
	}
	return false;
}

bool BoardLibrary::AddFolder(const std::string &folder_utf8, std::string *message) {
	if (folder_utf8.empty() || !FolderExists(folder_utf8)) {
		if (message) *message = Tr("The folder does not exist or is not accessible.");
		return false;
	}
	const std::string normalized = NormalizeFolder(folder_utf8);
	if (normalized.empty()) {
		if (message) *message = Tr("Invalid folder path.");
		return false;
	}
	if (HasFolder(normalized)) {
		if (message) *message = Tr("The folder is already associated.");
		return false;
	}
	folders_.push_back(normalized);
	Save();
	++version_;
	if (message) *message = Tr("Folder associated.");
	return true;
}

void BoardLibrary::RemoveFolder(size_t index) {
	if (index >= folders_.size()) return;
	CancelScan();
	const std::string removed = folders_[index];
	folders_.erase(folders_.begin() + static_cast<std::ptrdiff_t>(index));
	boards_.erase(std::remove_if(boards_.begin(),
	                             boards_.end(),
	                             [&removed](const LibraryBoard &board) { return PathsEqual(board.root, removed); }),
	              boards_.end());
	Save();
	SaveCache();
	++version_;
}

bool BoardLibrary::IsSupportedExtension(const std::string &ext_lower) {
	static const char *const kExtensions[] = {
	    "asc", "bom", "brd", "bdv", "bvr", "cad", "cae", "cst", "fz",
	    "pcb", "pcbdoc", "lst", "gen", "gencad", "xzz",
	};
	for (const char *ext : kExtensions) {
		if (ext_lower == ext) return true;
	}
	return false;
}

bool BoardLibrary::PathsEqual(const std::string &a, const std::string &b) {
	if (a.empty() || b.empty()) return false;
	return PathKey(a) == PathKey(b);
}

void BoardLibrary::SetWatchEnabled(bool enabled) {
	watch_enabled_ = enabled;
	if (enabled) {
		next_watch_check_ = std::chrono::steady_clock::now() + std::chrono::seconds(watch_interval_seconds_);
	}
}

void BoardLibrary::SetWatchIntervalSeconds(int seconds) {
	watch_interval_seconds_ = seconds > 0 ? seconds : 1;
	next_watch_check_       = std::chrono::steady_clock::now() + std::chrono::seconds(watch_interval_seconds_);
}

bool BoardLibrary::CheckWatch() {
	if (!watch_enabled_ || folders_.empty()) return false;
	if (scanning_.load() || pending_ready_.load()) return false;
	const auto now = std::chrono::steady_clock::now();
	if (next_watch_check_.time_since_epoch().count() == 0) {
		next_watch_check_ = now + std::chrono::seconds(watch_interval_seconds_);
		return false;
	}
	if (now < next_watch_check_) return false;
	next_watch_check_ = now + std::chrono::seconds(watch_interval_seconds_);
	StartScan();
	return true;
}

void BoardLibrary::StartScan() {
	CancelScan();
	pending_ready_.store(false);
	scan_cancel_.store(false);

	if (folders_.empty()) {
		scanning_.store(false);
		++version_;
		next_watch_check_ = std::chrono::steady_clock::now() + std::chrono::seconds(watch_interval_seconds_);
		return;
	}

	entries_visited_.store(0);
	candidates_checked_.store(0);
	found_count_.store(0);
	reused_count_.store(0);
	scanning_.store(true);
	std::vector<std::string> roots = folders_;
	std::vector<LibraryBoard> known = boards_;
	worker_                          = std::thread(&BoardLibrary::WorkerScan, this, std::move(roots), std::move(known));
}

void BoardLibrary::CancelScan() {
	scan_cancel_.store(true);
	if (worker_.joinable()) worker_.join();
	scanning_.store(false);
	pending_ready_.store(false);
	pending_boards_.clear();
	next_watch_check_ = std::chrono::steady_clock::now() + std::chrono::seconds(watch_interval_seconds_);
}

bool BoardLibrary::Poll() {
	if (!pending_ready_.exchange(false)) return false;
	if (worker_.joinable()) worker_.join();
	const bool changed = !BoardsEquivalent(boards_, pending_boards_);
	boards_            = std::move(pending_boards_);
	pending_boards_.clear();
	SortBoardsByPath(boards_);
	if (changed) {
		++version_;
		SaveCache();
	}
	next_watch_check_ = std::chrono::steady_clock::now() + std::chrono::seconds(watch_interval_seconds_);
	return true;
}

std::vector<size_t> BoardLibrary::Query(const std::string &search, LibrarySort sort, bool ascending) const {
	const std::vector<std::string> tokens = SearchTokens(search);
	std::vector<size_t> result;
	result.reserve(boards_.size());

	for (size_t i = 0; i < boards_.size(); ++i) {
		const LibraryBoard &board = boards_[i];
		if (!tokens.empty()) {
			const std::string haystack =
			    ToLowerAscii(board.name + "\n" + board.folder + "\n" + board.root + "\n" + board.format + "\n" + board.extension);
			bool matches = true;
			for (const auto &token : tokens) {
				if (haystack.find(token) == std::string::npos) {
					matches = false;
					break;
				}
			}
			if (!matches) continue;
		}
		result.push_back(i);
	}

	std::stable_sort(result.begin(), result.end(), [this, sort, ascending](size_t ia, size_t ib) {
		const LibraryBoard &a = boards_[ia];
		const LibraryBoard &b = boards_[ib];
		int cmp               = 0;
		switch (sort) {
			case LibrarySort::Name:
				cmp = CompareInsensitive(a.name, b.name);
				if (cmp == 0) cmp = CompareInsensitive(a.folder, b.folder);
				break;
			case LibrarySort::Folder:
				cmp = CompareInsensitive(a.folder, b.folder);
				if (cmp == 0) cmp = CompareInsensitive(a.root, b.root);
				if (cmp == 0) cmp = CompareInsensitive(a.name, b.name);
				break;
			case LibrarySort::Format:
				cmp = CompareInsensitive(a.format, b.format);
				if (cmp == 0) cmp = CompareInsensitive(a.name, b.name);
				break;
			case LibrarySort::Modified:
				if (a.modified != b.modified) cmp = a.modified < b.modified ? -1 : 1;
				if (cmp == 0) cmp = CompareInsensitive(a.name, b.name);
				break;
			case LibrarySort::Size:
				if (a.size != b.size) cmp = a.size < b.size ? -1 : 1;
				if (cmp == 0) cmp = CompareInsensitive(a.name, b.name);
				break;
		}
		if (!ascending) cmp = -cmp;
		if (cmp == 0) cmp = CompareInsensitive(a.path, b.path);
		return cmp < 0;
	});
	return result;
}

bool BoardLibrary::RelocateBoard(const std::string &old_path_utf8,
                                 const std::string &new_path_utf8,
                                 std::string *message,
                                 std::string *result_path_utf8) {
	if (new_path_utf8.empty() || !IsRegularFile(new_path_utf8)) {
		if (message) *message = Tr("The selected file does not exist or is not accessible.");
		return false;
	}

	size_t old_index = boards_.size();
	for (size_t i = 0; i < boards_.size(); ++i) {
		if (PathsEqual(boards_[i].path, old_path_utf8)) {
			old_index = i;
			break;
		}
	}
	if (old_index == boards_.size()) {
		if (message) *message = Tr("The entry no longer exists in the library.");
		return false;
	}

	const filesystem::path new_path = path_from_utf8(new_path_utf8);
	std::string ext                 = ToLowerAscii(path_to_utf8(new_path.extension()));
	if (!ext.empty() && ext[0] == '.') ext.erase(ext.begin());
	if (!IsSupportedExtension(ext)) {
		if (message) *message = Tr("The file extension does not match a supported board format.");
		return false;
	}

	BoardFormat format = DetectTrustedExtensionFormat(new_path);
	if (format == BoardFormat::Unknown) {
		std::string read_error;
		std::vector<char> buffer = file_as_buffer(new_path, read_error);
		if (buffer.empty()) {
			if (message) *message = read_error.empty() ? Tr("The selected file could not be read.") : read_error;
			return false;
		}
		format = DetectBoardFormat(new_path, buffer);
	}
	if (format == BoardFormat::Unknown || format == BoardFormat::Allegro) {
		if (message) *message = Tr("The selected file is not a supported board format.");
		return false;
	}

	std::error_code ec;
	filesystem::path canonical = filesystem::weakly_canonical(new_path, ec);
	if (ec) {
		ec.clear();
		canonical = filesystem::absolute(new_path, ec);
		if (ec) canonical = new_path;
	}

	LibraryBoard board;
	board.path      = path_to_utf8(canonical);
	board.name      = path_to_utf8(canonical.filename());
	board.extension = ext;
	board.format    = BoardFormatName(format);
	board.missing   = false;

	ec.clear();
	board.size = filesystem::file_size(canonical, ec);
	if (ec) board.size = 0;
	ec.clear();
	const auto write_time = filesystem::last_write_time(canonical, ec);
	board.modified        = ec ? 0 : FileTimeToTimeT(write_time);

	for (const auto &folder : folders_) {
		if (IsPathInsideFolder(folder, board.path)) {
			board.root   = folder;
			board.folder = RelativeFolder(folder, path_to_utf8(canonical.parent_path()));
			break;
		}
	}
	if (board.root.empty()) {
		board.root   = NormalizeFolder(path_to_utf8(canonical.parent_path()));
		board.folder.clear();
	}

	// If another entry already points to the new path, drop the stale entry.
	for (size_t i = 0; i < boards_.size(); ++i) {
		if (i != old_index && PathsEqual(boards_[i].path, board.path)) {
			boards_.erase(boards_.begin() + static_cast<std::ptrdiff_t>(old_index));
			SaveCache();
			++version_;
			if (result_path_utf8) *result_path_utf8 = board.path;
			if (message) *message = Tr("The file was already in the library; the old entry was removed.");
			return true;
		}
	}

	boards_[old_index] = board;
	SortBoardsByPath(boards_);
	SaveCache();
	++version_;
	if (result_path_utf8) *result_path_utf8 = board.path;
	if (message) *message = Tr("Board relocated successfully.");
	return true;
}

bool BoardLibrary::AutoLocateMissing(const std::string &old_path_utf8, std::string *found_path_utf8, std::string *message) {
	size_t old_index = boards_.size();
	for (size_t i = 0; i < boards_.size(); ++i) {
		if (PathsEqual(boards_[i].path, old_path_utf8)) {
			old_index = i;
			break;
		}
	}
	if (old_index == boards_.size()) {
		if (message) *message = Tr("The entry no longer exists in the library.");
		return false;
	}

	const LibraryBoard &old = boards_[old_index];
	const std::string wanted_name = ToLowerAscii(old.name);

	size_t best_index     = boards_.size();
	bool best_same_size   = false;
	for (size_t i = 0; i < boards_.size(); ++i) {
		if (i == old_index) continue;
		const LibraryBoard &candidate = boards_[i];
		if (candidate.missing) continue;
		if (ToLowerAscii(candidate.name) != wanted_name) continue;
		if (!IsRegularFile(candidate.path)) continue;
		const bool same_size = old.size != 0 && candidate.size == old.size;
		if (best_index == boards_.size() || (same_size && !best_same_size)) {
			best_index     = i;
			best_same_size = same_size;
		}
	}

	if (best_index == boards_.size()) {
		if (message) *message = Tr("No other file with the same name was found in the associated folders.");
		return false;
	}

	std::string relocate_msg;
	std::string relocated_path;
	if (!RelocateBoard(old_path_utf8, boards_[best_index].path, &relocate_msg, &relocated_path)) {
		if (message) *message = relocate_msg;
		return false;
	}
	if (found_path_utf8) *found_path_utf8 = relocated_path;
	if (message) *message = relocate_msg;
	return true;
}

bool BoardLibrary::RemoveCachedBoard(const std::string &path_utf8) {
	for (size_t i = 0; i < boards_.size(); ++i) {
		if (PathsEqual(boards_[i].path, path_utf8)) {
			boards_.erase(boards_.begin() + static_cast<std::ptrdiff_t>(i));
			SaveCache();
			++version_;
			return true;
		}
	}
	return false;
}

size_t BoardLibrary::RemoveMissing() {
	const size_t before = boards_.size();
	boards_.erase(std::remove_if(boards_.begin(), boards_.end(), [](const LibraryBoard &board) { return board.missing; }), boards_.end());
	const size_t removed = before - boards_.size();
	if (removed > 0) {
		SaveCache();
		++version_;
	}
	return removed;
}

size_t BoardLibrary::RelocateMissing() {
	std::vector<std::string> missing_paths;
	missing_paths.reserve(boards_.size());
	for (const auto &board : boards_) {
		if (board.missing) missing_paths.push_back(board.path);
	}
	size_t relocated = 0;
	for (const auto &old_path : missing_paths) {
		if (AutoLocateMissing(old_path)) ++relocated;
	}
	return relocated;
}

size_t BoardLibrary::ClearCachedBoards() {
	const size_t removed = boards_.size();
	if (removed == 0) return 0;
	boards_.clear();
	SaveCache();
	++version_;
	return removed;
}

void BoardLibrary::WorkerScan(std::vector<std::string> roots, std::vector<LibraryBoard> known) {
	std::unordered_map<std::string, const LibraryBoard *> known_by_key;
	known_by_key.reserve(known.size() * 2 + 1);
	for (const auto &board : known) known_by_key[PathKey(board.path)] = &board;

	std::set<std::string> seen_candidates;
	std::vector<LibraryBoard> found;

	for (const auto &root_utf8 : roots) {
		if (scan_cancel_.load()) break;

		const filesystem::path root = path_from_utf8(root_utf8);
		std::error_code ec;
		if (!filesystem::is_directory(root, ec) || ec) continue;

		ec.clear();
		filesystem::recursive_directory_iterator it(root, ec);
		const filesystem::recursive_directory_iterator end;
		if (ec) continue;

		for (; it != end; it.increment(ec)) {
			if (ec) {
				ec.clear();
				continue;
			}
			if (scan_cancel_.load()) break;

			const filesystem::directory_entry &entry = *it;
			std::error_code entry_ec;
			if (entry.is_directory(entry_ec) || entry_ec) continue;

			entry_ec.clear();
			if (!entry.is_regular_file(entry_ec) || entry_ec) continue;

			entries_visited_.fetch_add(1);

			const filesystem::path filepath = entry.path();
			const std::string ext           = ToLowerAscii(path_to_utf8(filepath.extension()));
			if (ext.size() < 2 || ext[0] != '.') continue;
			const std::string ext_no_dot = ext.substr(1);
			if (!IsSupportedExtension(ext_no_dot)) continue;

			candidates_checked_.fetch_add(1);

			const std::string file_utf8 = path_to_utf8(filepath);
			const std::string file_key  = PathKey(file_utf8);
			// Overlapping associated folders (parent + child) must not process a file twice.
			if (seen_candidates.count(file_key)) continue;
			seen_candidates.insert(file_key);

			uintmax_t file_size = 0;
			entry_ec.clear();
			file_size = entry.file_size(entry_ec);
			if (entry_ec) {
				file_size = 0;
				entry_ec.clear();
			}

			bool have_mtime = false;
			std::time_t file_mtime = 0;
			entry_ec.clear();
			const auto write_time = entry.last_write_time(entry_ec);
			if (!entry_ec) {
				file_mtime = FileTimeToTimeT(write_time);
				have_mtime = true;
			}

			const std::string parent = path_to_utf8(filepath.parent_path());
			const std::string rel    = RelativeFolder(root_utf8, parent);

			// Incremental reuse: unchanged cached entry needs no file read.
			const auto known_it = known_by_key.find(file_key);
			if (known_it != known_by_key.end() && known_it->second != nullptr) {
				const LibraryBoard &cached = *known_it->second;
				if (!cached.missing && have_mtime && !cached.format.empty() && cached.size == file_size && cached.modified == file_mtime) {
					LibraryBoard board = cached;
					board.root         = root_utf8;
					board.folder       = rel;
					board.missing      = false;
					found.push_back(std::move(board));
					found_count_.fetch_add(1);
					reused_count_.fetch_add(1);
					continue;
				}
			}

			BoardFormat format = DetectTrustedExtensionFormat(filepath);
			if (format == BoardFormat::Unknown) {
				std::string read_error;
				std::vector<char> buffer = file_as_buffer(filepath, read_error);
				if (buffer.empty()) continue;
				format = DetectBoardFormat(filepath, buffer);
			}
			// Unknown = not a supported board, Allegro = recognized but unusable placeholder.
			if (format == BoardFormat::Unknown || format == BoardFormat::Allegro) continue;

			LibraryBoard board;
			board.path      = file_utf8;
			board.name      = path_to_utf8(filepath.filename());
			board.extension = ext_no_dot;
			board.format    = BoardFormatName(format);
			board.root      = root_utf8;
			board.folder    = rel;
			board.size      = file_size;
			board.modified  = have_mtime ? file_mtime : 0;
			board.missing   = false;

			found.push_back(std::move(board));
			found_count_.fetch_add(1);
		}
	}

	if (!scan_cancel_.load()) {
		// Keep cached entries that were not seen under the scanned folders:
		// existing files outside the roots stay available, missing files keep
		// their entry flagged as `missing` until the user relocates or removes it.
		std::vector<LibraryBoard> merged = std::move(found);
		for (const auto &old : known) {
			const std::string key = PathKey(old.path);
			if (seen_candidates.count(key)) continue; // already handled (valid or no longer valid)
			LibraryBoard board = old;
			board.missing      = !IsRegularFile(board.path);
			merged.push_back(std::move(board));
		}
		SortBoardsByPath(merged);
		pending_boards_ = std::move(merged);
		pending_ready_.store(true);
	}
	scanning_.store(false);
}
