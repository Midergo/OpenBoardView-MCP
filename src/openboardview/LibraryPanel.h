#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

class BoardLibrary;
class Config;
struct Confparse;

struct LibraryOpenRequest {
	std::string path;
	bool new_tab = false;
};

// ImGui panel that lets the user manage associated folders and search/open the
// board files discovered inside them.
class LibraryPanel {
  public:
	// Requests keyboard focus on the search box during the next Draw().
	void FocusSearch() { focus_search_ = true; }

	// Draws the panel. Returns the board to open (if the user requested one).
	LibraryOpenRequest Draw(BoardLibrary &library,
	                        bool *p_open,
	                        const std::string &current_board_path,
	                        Config &config,
	                        Confparse &obvconfig);

  private:
	enum SortField {
		SortName = 0,
		SortFolder,
		SortFormat,
		SortModified,
		SortSize,
	};

	void RebuildViewIfNeeded(const BoardLibrary &library);
	void SetStatus(const std::string &message, bool is_error);
	void HandleRelocate(BoardLibrary &library, const std::string &old_path);
	void HandleRemoveCached(BoardLibrary &library, const std::string &path);
	void ApplyBulkAction(BoardLibrary &library, int action);

	std::string search_;
	std::string selected_path_;
	std::string status_;
	bool status_is_error_ = false;
	double status_expire_  = 0.0;

	std::string missing_dialog_path_;
	bool open_missing_dialog_ = false;
	int pending_bulk_action_   = 0;
	bool bulk_confirm_open_    = false;

	int sort_field_        = SortName;
	bool sort_ascending_   = true;
	bool focus_search_     = false;
	bool view_valid_       = false;
	uint64_t view_version_ = 0;
	std::string view_search_;
	int view_sort_field_      = -1;
	bool view_sort_ascending_ = true;
	std::vector<size_t> view_;
	std::vector<size_t> folder_counts_;
	std::vector<bool> folder_exists_;
	double folder_exists_check_time_ = -1.0;
};
