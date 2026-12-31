#include <cassert>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <string>
#include <thread>
#include <vector>

#include "BoardLibrary.h"
#include "FileFormats/BoardFormat.h"
#include "I18n.h"
#include "utils.h"

// ---------------------------------------------------------------------------
// Minimal stubs so the library model can be tested without SDL / parsers.
// ---------------------------------------------------------------------------
std::string path_to_utf8(const filesystem::path &path) {
	return path.u8string();
}

filesystem::path path_from_utf8(const std::string &path) {
	return filesystem::u8path(path);
}

std::vector<char> file_as_buffer(const filesystem::path &filepath, std::string &error_msg) {
	std::ifstream f(filepath, std::ios::binary);
	if (!f) {
		error_msg = "cannot open";
		return {};
	}
	return std::vector<char>((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}

BoardFormat DetectTrustedExtensionFormat(const filesystem::path &filepath) {
	const std::string ext = filepath.extension().u8string();
	if (ext == ".fz") return BoardFormat::FZ;
	if (ext == ".cae") return BoardFormat::CAE;
	if (ext == ".asc" || ext == ".bom") return BoardFormat::ASC;
	if (ext == ".cst") return BoardFormat::CST;
	return BoardFormat::Unknown;
}

BoardFormat DetectBoardFormat(const filesystem::path &, std::vector<char> &buffer) {
	const std::string content(buffer.begin(), buffer.end());
	if (content.find("VALIDBRD") != std::string::npos) return BoardFormat::BRD;
	if (content.find("VALIDBVR") != std::string::npos) return BoardFormat::BVR;
	if (content.find("VALIDGENCAD") != std::string::npos) return BoardFormat::GenCAD;
	return BoardFormat::Unknown;
}

const char *BoardFormatName(BoardFormat format) {
	switch (format) {
		case BoardFormat::BRD: return "BRD";
		case BoardFormat::BVR: return "BVR";
		case BoardFormat::GenCAD: return "GenCAD";
		case BoardFormat::FZ: return "FZ";
		case BoardFormat::CAE: return "CAE";
		case BoardFormat::ASC: return "ASC";
		case BoardFormat::CST: return "CST";
		default: return "Desconocido";
	}
}

// ---------------------------------------------------------------------------

static int failures = 0;
#define CHECK(cond)                                                              \
	do {                                                                         \
		if (!(cond)) {                                                           \
			std::cerr << "FAIL line " << __LINE__ << ": " << #cond << std::endl; \
			++failures;                                                          \
		}                                                                        \
	} while (0)

static void write_file(const filesystem::path &p, const std::string &content) {
	filesystem::create_directories(p.parent_path());
	std::ofstream f(p, std::ios::binary | std::ios::trunc);
	f << content;
}

static void wait_scan(BoardLibrary &lib) {
	for (int i = 0; i < 500 && lib.IsScanning(); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(10));
	CHECK(!lib.IsScanning());
	lib.Poll();
}

static const LibraryBoard *find_by_name(const BoardLibrary &lib, const std::string &name) {
	for (const auto &b : lib.Boards())
		if (b.name == name) return &b;
	return nullptr;
}

static const LibraryBoard *find_by_path(const BoardLibrary &lib, const std::string &path) {
	for (const auto &b : lib.Boards())
		if (BoardLibrary::PathsEqual(b.path, path)) return &b;
	return nullptr;
}

static size_t count_missing(const BoardLibrary &lib) {
	size_t n = 0;
	for (const auto &b : lib.Boards())
		if (b.missing) ++n;
	return n;
}

int main() {
	SetUiLanguage("en"); // library status messages are asserted in English
	std::error_code ec;
	const filesystem::path root = filesystem::temp_directory_path(ec) / "obv_library_unit";
	filesystem::remove_all(root, ec);
	CHECK(!ec);

	const filesystem::path lenovo = root / "Lenovo";
	const filesystem::path asus   = root / "ASUS";

	// Fixture tree: nested folders, valid and invalid candidates.
	write_file(lenovo / "T420" / "Lenovo_T420.brd", "VALIDBRD");
	write_file(lenovo / "X1" / "ThinkPad_X1_Carbon.brd", "VALIDBRD extra");
	write_file(lenovo / "T420" / "fake.brd", "not a board");
	write_file(lenovo / "T420" / "readme.txt", "ignore me");
	write_file(asus / "X550" / "ASUS_X550_Lenovo.brd", "VALIDBRD");
	write_file(asus / "X550" / "BVR_Sample.bvr", "VALIDBVR");
	write_file(asus / "X550" / "sub extra" / "Nested.BRD", "VALIDBRD");
	write_file(asus / "X550" / "sub extra" / "Ignored.bin", "bin");
	write_file(asus / "X550" / "sub extra" / "GenCAD.cad", "VALIDGENCAD");
	write_file(asus / "X550" / "FZ_encrypted.fz", "any bytes");
	write_file(asus / "X550" / "Garbage.cad", "nope");

	BoardLibrary lib;
	const filesystem::path storage    = root / "obv.library";
	const filesystem::path cache_dir  = root / "cache";
	const filesystem::path fallback   = root / "fallback_cache";
	lib.SetStoragePath(path_to_utf8(storage));
	CHECK(!lib.IsWatchEnabled()); // periodic watching is opt-in: disabled by default

	// ---- Cache directory creation, fallback and cache file ----
	lib.SetCacheDirectory(path_to_utf8(cache_dir), path_to_utf8(fallback));
	CHECK(lib.HasCacheDirectory());
	CHECK(!lib.CacheUsingFallback());
	CHECK(BoardLibrary::PathsEqual(lib.CacheDirectory(), path_to_utf8(cache_dir)));
	CHECK(filesystem::is_directory(cache_dir));
	CHECK(lib.CacheFilePath().find("library_cache.tsv") != std::string::npos);

	{
		// Primary "directory" is actually a file -> fallback must be used.
		const filesystem::path blocked = root / "blocked_cache";
		write_file(blocked, "I am a file");
		BoardLibrary fallback_lib;
		fallback_lib.SetCacheDirectory(path_to_utf8(blocked), path_to_utf8(fallback));
		CHECK(fallback_lib.HasCacheDirectory());
		CHECK(fallback_lib.CacheUsingFallback());
		CHECK(BoardLibrary::PathsEqual(fallback_lib.CacheDirectory(), path_to_utf8(fallback)));
		CHECK(filesystem::is_directory(fallback));
	}

	// ---- Folder management ----
	std::string msg;
	CHECK(!lib.AddFolder("", &msg));
	CHECK(!lib.AddFolder(path_to_utf8(root / "does_not_exist"), &msg));
	CHECK(lib.AddFolder(path_to_utf8(lenovo) + "/", &msg)); // trailing separator normalized
	CHECK(msg == "Folder associated.");
	CHECK(lib.AddFolder(path_to_utf8(asus), &msg));
	CHECK(lib.Folders().size() == 2);
	CHECK(!lib.AddFolder(path_to_utf8(lenovo), &msg)); // duplicate
	CHECK(msg == "The folder is already associated.");
	CHECK(lib.Folders().size() == 2);
	CHECK(!lib.Folders()[0].empty() && lib.Folders()[0].back() != '/' && lib.Folders()[0].back() != '\\');

	// Persistence of folders
	BoardLibrary lib2;
	lib2.SetStoragePath(path_to_utf8(storage));
	CHECK(lib2.Load());
	CHECK(lib2.Folders().size() == 2);
	CHECK(lib2.Folders()[0] == lib.Folders()[0]);
	CHECK(lib2.Folders()[1] == lib.Folders()[1]);

	// ---- Background scan + persistent cache ----
	const uint64_t version_before = lib.Version();
	lib.StartScan();
	CHECK(lib.IsScanning());
	wait_scan(lib);
	CHECK(lib.Version() > version_before);
	CHECK(lib.Boards().size() == 7); // 7 valid files; excludes fake.brd, Garbage.cad, .txt, .bin

	const LibraryBoard *t420 = find_by_name(lib, "Lenovo_T420.brd");
	CHECK(t420 != nullptr);
	if (t420) {
		CHECK(t420->format == "BRD");
		CHECK(t420->extension == "brd");
		CHECK(t420->folder == "T420");
		CHECK(!t420->missing);
		CHECK(t420->size > 0);
	}
	const LibraryBoard *nested = find_by_name(lib, "Nested.BRD");
	CHECK(nested != nullptr);
	if (nested) {
		CHECK(nested->extension == "brd");
		CHECK(nested->format == "BRD");
		CHECK(nested->folder.find("sub extra") != std::string::npos);
	}
	CHECK(find_by_name(lib, "fake.brd") == nullptr);
	CHECK(find_by_name(lib, "Garbage.cad") == nullptr);
	CHECK(find_by_name(lib, "Ignored.bin") == nullptr);
	CHECK(find_by_name(lib, "FZ_encrypted.fz") != nullptr && find_by_name(lib, "FZ_encrypted.fz")->format == "FZ");
	CHECK(find_by_name(lib, "GenCAD.cad") != nullptr);
	CHECK(filesystem::is_regular_file(cache_dir / "library_cache.tsv"));

	// Cache survives a restart
	{
		BoardLibrary cached;
		cached.SetCacheDirectory(path_to_utf8(cache_dir), path_to_utf8(fallback));
		CHECK(cached.LoadCache());
		CHECK(cached.Boards().size() == 7);
		CHECK(count_missing(cached) == 0);
		const LibraryBoard *ct = find_by_name(cached, "Lenovo_T420.brd");
		CHECK(ct != nullptr && ct->format == "BRD" && ct->folder == "T420");
	}

	// ---- Incremental scan: unchanged files are reused, version stays stable ----
	{
		const uint64_t v = lib.Version();
		lib.StartScan();
		wait_scan(lib);
		CHECK(lib.Boards().size() == 7);
		CHECK(lib.ReusedCount() == 7);
		CHECK(lib.FoundCount() == 7);
		CHECK(lib.EntriesVisited() >= 7);
		CHECK(lib.Version() == v); // no change -> no version bump / cache rewrite
	}

	// ---- Modified file is re-detected, unchanged ones reused ----
	{
		const filesystem::path changed = lenovo / "X1" / "ThinkPad_X1_Carbon.brd";
		write_file(changed, "VALIDBVR changed content with a different size");
		const uint64_t v = lib.Version();
		lib.StartScan();
		wait_scan(lib);
		CHECK(lib.Version() > v);
		CHECK(lib.ReusedCount() == 6);
		const LibraryBoard *b = find_by_name(lib, "ThinkPad_X1_Carbon.brd");
		CHECK(b != nullptr && b->format == "BVR" && !b->missing);
		BoardLibrary cached;
		cached.SetCacheDirectory(path_to_utf8(cache_dir));
		CHECK(cached.LoadCache());
		const LibraryBoard *cb = find_by_name(cached, "ThinkPad_X1_Carbon.brd");
		CHECK(cb != nullptr && cb->format == "BVR");
	}

	// ---- New file detected ----
	{
		write_file(asus / "Nuevo" / "Nuevo_Esquema.brd", "VALIDBRD new");
		lib.StartScan();
		wait_scan(lib);
		CHECK(lib.Boards().size() == 8);
		const LibraryBoard *n = find_by_name(lib, "Nuevo_Esquema.brd");
		CHECK(n != nullptr && n->folder.find("Nuevo") != std::string::npos && !n->missing);
		CHECK(lib.ReusedCount() == 7);
	}

	// ---- Deleted file stays in cache flagged as missing ----
	const std::string deleted_path = path_to_utf8(asus / "X550" / "ASUS_X550_Lenovo.brd");
	filesystem::remove(asus / "X550" / "ASUS_X550_Lenovo.brd", ec);
	CHECK(!ec);
	{
		const uint64_t v = lib.Version();
		lib.StartScan();
		wait_scan(lib);
		CHECK(lib.Version() > v);
		CHECK(lib.Boards().size() == 8);
		CHECK(count_missing(lib) == 1);
		const LibraryBoard *m = find_by_path(lib, deleted_path);
		CHECK(m != nullptr && m->missing);
		CHECK(lib.ReusedCount() == 7);

		// Missing flag is persisted implicitly: reloaded cache checks disk again.
		BoardLibrary cached;
		cached.SetCacheDirectory(path_to_utf8(cache_dir));
		CHECK(cached.LoadCache());
		CHECK(cached.Boards().size() == 8);
		CHECK(count_missing(cached) == 1);
		const LibraryBoard *cm = find_by_path(cached, deleted_path);
		CHECK(cm != nullptr && cm->missing);

		// Existing file outside roots must not be marked missing on rescan.
		lib.StartScan();
		wait_scan(lib);
		CHECK(count_missing(lib) == 1);
	}

	// ---- Auto-locate missing entry by filename in associated folders ----
	{
		const filesystem::path relocated = asus / "X550" / "Reubicados" / "ASUS_X550_Lenovo.brd";
		write_file(relocated, "VALIDBRD"); // same content/size as the missing entry
		lib.StartScan();
		wait_scan(lib);
		CHECK(lib.Boards().size() == 9); // new file found + old missing entry kept
		CHECK(count_missing(lib) == 1);

		std::string found, message;
		CHECK(lib.AutoLocateMissing(deleted_path, &found, &message));
		CHECK(BoardLibrary::PathsEqual(found, path_to_utf8(relocated)));
		CHECK(count_missing(lib) == 0);
		CHECK(lib.Boards().size() == 8); // duplicate path collapsed into the relocated entry
		const LibraryBoard *r = find_by_path(lib, path_to_utf8(relocated));
		CHECK(r != nullptr && !r->missing && r->folder.find("Reubicados") != std::string::npos);
		CHECK(!filesystem::exists(path_to_utf8(deleted_path)));
	}

	// ---- Manual relocation to a path outside associated folders ----
	{
		const filesystem::path old_bvr = asus / "X550" / "BVR_Sample.bvr";
		const std::string old_bvr_path = path_to_utf8(old_bvr);
		filesystem::remove(old_bvr, ec);
		lib.StartScan();
		wait_scan(lib);
		const LibraryBoard *missing = find_by_path(lib, old_bvr_path);
		CHECK(missing != nullptr && missing->missing);
		std::string message;

		// Invalid file must be rejected
		const filesystem::path garbage = root / "Externo" / "Garbage.bvr";
		write_file(garbage, "not valid");
		CHECK(!lib.RelocateBoard(old_bvr_path, path_to_utf8(garbage), &message));
		CHECK(find_by_path(lib, old_bvr_path) != nullptr);

		const filesystem::path moved = root / "Externo" / "Movido.bvr";
		write_file(moved, "VALIDBVR moved content");
		std::string result_path;
		CHECK(lib.RelocateBoard(old_bvr_path, path_to_utf8(moved), &message, &result_path));
		CHECK(BoardLibrary::PathsEqual(result_path, path_to_utf8(moved)));
		CHECK(find_by_path(lib, old_bvr_path) == nullptr);
		const LibraryBoard *relocated = find_by_path(lib, path_to_utf8(moved));
		CHECK(relocated != nullptr && !relocated->missing && relocated->format == "BVR");
		CHECK(relocated->extension == "bvr");
		CHECK(BoardLibrary::PathsEqual(relocated->root, path_to_utf8(root / "Externo")));
		CHECK(count_missing(lib) == 0);

		// Rescan keeps the relocated entry (file exists outside roots)
		lib.StartScan();
		wait_scan(lib);
		CHECK(lib.Boards().size() == 8);
		CHECK(find_by_path(lib, path_to_utf8(moved)) != nullptr);
		CHECK(count_missing(lib) == 0);

		// If the relocated file is later deleted, it becomes missing again.
		filesystem::remove(moved, ec);
		lib.StartScan();
		wait_scan(lib);
		const LibraryBoard *missing_again = find_by_path(lib, path_to_utf8(moved));
		CHECK(missing_again != nullptr && missing_again->missing);
		// ... and can be removed from the cache list.
		CHECK(lib.RemoveCachedBoard(path_to_utf8(moved)));
		CHECK(find_by_path(lib, path_to_utf8(moved)) == nullptr);
		CHECK(lib.Boards().size() == 7);
	}

	// ---- Query: search + sort ----
	{
		std::vector<size_t> all = lib.Query("", LibrarySort::Name, true);
		CHECK(all.size() == lib.Boards().size());
		for (size_t i = 1; i < all.size(); ++i) {
			const std::string &prev = lib.Boards()[all[i - 1]].name;
			const std::string &cur  = lib.Boards()[all[i]].name;
			std::string p = prev, c = cur;
			for (auto &ch : p) ch = (char)tolower((unsigned char)ch);
			for (auto &ch : c) ch = (char)tolower((unsigned char)ch);
			CHECK(p <= c);
		}

		auto names_of = [&](const std::string &q) {
			std::vector<std::string> out;
			for (size_t i : lib.Query(q, LibrarySort::Name, true)) out.push_back(lib.Boards()[i].name);
			return out;
		};

		CHECK(names_of("T420").size() == 1);
		CHECK(names_of("T420")[0] == "Lenovo_T420.brd");
		CHECK(names_of("lenovo").size() == 3); // 2 boards inside Lenovo root + ASUS_X550_Lenovo.brd
		CHECK(names_of("thinkpad x1").size() == 1);
		CHECK(names_of("sub extra").size() == 2);
		CHECK(names_of("no_existe_xyz").empty());
		CHECK(names_of("brd").size() == 5); // 4 BRD files + ThinkPad rewritten as BVR but still .brd extension
		CHECK(names_of("bvr").size() == 1); // ThinkPad was rewritten as BVR
		CHECK(names_of("gencad").size() == 1);
		CHECK(names_of("x550 brd").size() == 2);
		CHECK(names_of("  ").size() == lib.Boards().size());

		std::vector<size_t> by_size = lib.Query("", LibrarySort::Size, false);
		for (size_t i = 1; i < by_size.size(); ++i) CHECK(lib.Boards()[by_size[i - 1]].size >= lib.Boards()[by_size[i]].size);
		std::vector<size_t> by_format = lib.Query("", LibrarySort::Format, true);
		for (size_t i = 1; i < by_format.size(); ++i) {
			std::string a = lib.Boards()[by_format[i - 1]].format, b = lib.Boards()[by_format[i]].format;
			for (auto &ch : a) ch = (char)tolower((unsigned char)ch);
			for (auto &ch : b) ch = (char)tolower((unsigned char)ch);
			CHECK(a <= b);
		}
	}

	// ---- Overlapping folders must not duplicate files ----
	CHECK(lib.AddFolder(path_to_utf8(lenovo / "T420"), &msg));
	lib.StartScan();
	wait_scan(lib);
	CHECK(lib.Boards().size() == 7);
	CHECK(lib.Query("", LibrarySort::Name, true).size() == 7);

	// ---- Remove folder prunes its cached entries ----
	{
		const size_t lenovo_index = BoardLibrary::PathsEqual(lib.Folders()[0], path_to_utf8(lenovo)) ? 0 : 1;
		lib.RemoveFolder(lenovo_index);
		CHECK(lib.Folders().size() == 2); // ASUS + explicit Lenovo/T420
		// Lenovo/T420 was added explicitly, so its board (Lenovo_T420.brd) is found again.
		lib.StartScan();
		wait_scan(lib);
		const LibraryBoard *x1 = find_by_name(lib, "ThinkPad_X1_Carbon.brd");
		CHECK(x1 == nullptr); // its folder Lenovo/X1 is not part of the nested Lenovo/T420 association
		CHECK(find_by_name(lib, "Lenovo_T420.brd") != nullptr);
		BoardLibrary cached;
		cached.SetCacheDirectory(path_to_utf8(cache_dir));
		CHECK(cached.LoadCache());
		CHECK(cached.Boards().size() == lib.Boards().size());
	}

	// ---- Remove all folders: cached entries are pruned, scan clears ----
	lib.RemoveFolder(0);
	lib.RemoveFolder(0);
	CHECK(lib.Folders().empty());
	lib.StartScan();
	CHECK(!lib.IsScanning());
	lib.Poll();
	// Entries from removed folders are pruned; relocated-outside-roots entries (already removed) are not present.
	CHECK(lib.Boards().empty());
	CHECK(lib.Query("", LibrarySort::Name, true).empty());

	// ---- Cancel + restart + watch ----
	CHECK(lib.AddFolder(path_to_utf8(root), &msg));
	lib.StartScan();
	lib.StartScan(); // restart while running must not deadlock or leave scanning stuck
	wait_scan(lib);
	CHECK(lib.Boards().size() == 7);

	lib.SetWatchEnabled(false);
	CHECK(!lib.CheckWatch());
	lib.SetWatchIntervalSeconds(1);
	lib.SetWatchEnabled(true);
	CHECK(!lib.CheckWatch()); // first check scheduled one interval ahead
	std::this_thread::sleep_for(std::chrono::milliseconds(1100));
	CHECK(lib.CheckWatch());
	CHECK(lib.IsScanning());
	wait_scan(lib);
	CHECK(lib.Boards().size() == 7);

	lib.CancelScan();
	CHECK(!lib.IsScanning());

	// Corrupt cache is ignored without crashing
	{
		write_file(cache_dir / "library_cache.tsv", "garbage");
		BoardLibrary cached;
		cached.SetCacheDirectory(path_to_utf8(cache_dir));
		CHECK(!cached.LoadCache());
		CHECK(cached.Boards().empty());
	}

	filesystem::remove_all(root, ec);

	if (failures == 0) {
		std::cout << "ALL TESTS PASSED" << std::endl;
		return 0;
	}
	std::cout << failures << " TEST(S) FAILED" << std::endl;
	return 1;
}
