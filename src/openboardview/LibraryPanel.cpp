#include "LibraryPanel.h"

#include <algorithm>
#include <cstdio>
#include <ctime>

#include "BoardLibrary.h"
#include "GUI/Config.h"
#include "I18n.h"
#include "GUI/DPI.h"
#include "confparse.h"
#include "imgui/imgui.h"
#include "imgui/misc/cpp/imgui_stdlib.h"
#include "platform.h"
#include "utils.h"

namespace {

std::string FormatTime(std::time_t value) {
	if (value == 0) return "-";
	std::tm tmv{};
#ifdef _WIN32
	if (localtime_s(&tmv, &value) != 0) return "-";
#else
	if (localtime_r(&value, &tmv) == nullptr) return "-";
#endif
	char buffer[40];
	std::snprintf(buffer,
	              sizeof(buffer),
	              "%04d-%02d-%02d %02d:%02d",
	              tmv.tm_year + 1900,
	              tmv.tm_mon + 1,
	              tmv.tm_mday,
	              tmv.tm_hour,
	              tmv.tm_min);
	return buffer;
}

std::string FormatSize(uintmax_t size) {
	char buffer[40];
	if (size < 1024) {
		std::snprintf(buffer, sizeof(buffer), "%llu B", static_cast<unsigned long long>(size));
	} else if (size < 1024ull * 1024ull) {
		std::snprintf(buffer, sizeof(buffer), "%.1f KB", static_cast<double>(size) / 1024.0);
	} else {
		std::snprintf(buffer, sizeof(buffer), "%.1f MB", static_cast<double>(size) / (1024.0 * 1024.0));
	}
	return buffer;
}

// Keeps the tail of a long path so the file/folder name stays visible.
std::string EllipsizeLeft(const std::string &text, float max_width) {
	if (max_width <= 0.0f) return text;
	if (ImGui::CalcTextSize(text.c_str()).x <= max_width) return text;
	std::string shown = "..." + text;
	size_t skip       = 0;
	while (skip < text.size() && ImGui::CalcTextSize(shown.c_str()).x > max_width) {
		++skip;
		while (skip < text.size() && (static_cast<unsigned char>(text[skip]) & 0xC0) == 0x80) {
			++skip;
		}
		shown = "..." + text.substr(skip);
	}
	return shown;
}

} // namespace

void LibraryPanel::SetStatus(const std::string &message, bool is_error) {
	status_          = message;
	status_is_error_ = is_error;
	status_expire_   = is_error ? 1.0e18 : ImGui::GetTime() + 6.0;
}

void LibraryPanel::RebuildViewIfNeeded(const BoardLibrary &library) {
	if (view_valid_ && view_version_ == library.Version() && view_search_ == search_ && view_sort_field_ == sort_field_ &&
	    view_sort_ascending_ == sort_ascending_) {
		return;
	}

	const auto &boards  = library.Boards();
	const auto &folders = library.Folders();
	const double now_time = ImGui::GetTime();
	if (folder_exists_.size() != folders.size() || folder_exists_check_time_ < 0.0 ||
	    (now_time - folder_exists_check_time_) >= 3.0) {
		folder_exists_.assign(folders.size(), false);
		for (size_t i = 0; i < folders.size(); ++i) {
			folder_exists_[i] = BoardLibrary::FolderExists(folders[i]);
		}
		folder_exists_check_time_ = now_time;
	}

	folder_counts_.assign(folders.size(), 0);
	folder_exists_.assign(folders.size(), false);
	for (size_t i = 0; i < folders.size(); ++i) {
		folder_exists_[i] = BoardLibrary::FolderExists(folders[i]);
	}
	folder_exists_check_time_ = ImGui::GetTime();
	for (const auto &board : boards) {
		for (size_t i = 0; i < folders.size(); ++i) {
			if (BoardLibrary::PathsEqual(board.root, folders[i])) {
				folder_counts_[i]++;
				break;
			}
		}
	}

	view_ = library.Query(search_, static_cast<LibrarySort>(sort_field_), sort_ascending_);

	view_valid_          = true;
	view_version_        = library.Version();
	view_search_         = search_;
	view_sort_field_     = sort_field_;
	view_sort_ascending_ = sort_ascending_;
}

void LibraryPanel::HandleRelocate(BoardLibrary &library, const std::string &old_path) {
	std::string found_path;
	std::string message;
	if (library.AutoLocateMissing(old_path, &found_path, &message)) {
		selected_path_ = found_path;
		SetStatus(message, false);
		return;
	}

	// Not found automatically: let the user browse for the moved file.
	const filesystem::path picked = show_file_picker(true);
	ImGuiIO &io                   = ImGui::GetIO();
	io.MouseDown[0]               = false;
	io.MouseClicked[0]            = false;
	io.MouseClickedPos[0]         = ImVec2(0.0f, 0.0f);
	if (picked.empty()) {
		if (!message.empty()) SetStatus(message, false);
		return;
	}

	std::string relocated_path;
	std::string relocate_message;
	if (library.RelocateBoard(old_path, path_to_utf8(picked), &relocate_message, &relocated_path)) {
		selected_path_ = relocated_path;
		SetStatus(relocate_message, false);
	} else {
		SetStatus(relocate_message, true);
	}
}

void LibraryPanel::HandleRemoveCached(BoardLibrary &library, const std::string &path) {
	if (library.RemoveCachedBoard(path)) {
		if (BoardLibrary::PathsEqual(selected_path_, path)) selected_path_.clear();
		SetStatus(Tr("Entry removed from cache."), false);
	} else {
		SetStatus(Tr("Could not remove the cache entry."), true);
	}
}

void LibraryPanel::ApplyBulkAction(BoardLibrary &library, int action) {
	library.CancelScan();
	char buffer[192];
	if (action == 1) {
		size_t total = 0;
		for (const auto &board : library.Boards()) {
			if (board.missing) ++total;
		}
		const size_t relocated = library.RelocateMissing();
		selected_path_.clear();
		std::snprintf(buffer, sizeof(buffer), Tr("Relocated %zu of %zu missing scheme(s)."), relocated, total);
		SetStatus(buffer, relocated == 0 && total > 0);
	} else if (action == 2) {
		const size_t removed = library.RemoveMissing();
		selected_path_.clear();
		missing_dialog_path_.clear();
		std::snprintf(buffer, sizeof(buffer), Tr("%zu missing schemes removed from cache."), removed);
		SetStatus(buffer, false);
	} else if (action == 3) {
		const size_t removed = library.ClearCachedBoards();
		selected_path_.clear();
		missing_dialog_path_.clear();
		std::snprintf(buffer, sizeof(buffer), Tr("%zu cached entries removed. Associated folders were kept."), removed);
		SetStatus(buffer, false);
	}
}

LibraryOpenRequest LibraryPanel::Draw(BoardLibrary &library,
                                      bool *p_open,
                                      const std::string &current_board_path,
                                      Config &config,
                                      Confparse &obvconfig) {
	LibraryOpenRequest request;
	if (!p_open || !*p_open) return request;

	ImGuiIO &io = ImGui::GetIO();
	ImGui::SetNextWindowSize(ImVec2(DPIF(940), DPIF(640)), ImGuiCond_FirstUseEver);
	ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f),
	                        ImGuiCond_FirstUseEver,
	                        ImVec2(0.5f, 0.5f));

	if (!ImGui::Begin((std::string(Tr("Board Library")) + "###BoardLibrary").c_str(), p_open, ImGuiWindowFlags_NoCollapse)) {
		ImGui::End();
		return request;
	}

	const auto &boards  = library.Boards();
	const auto &folders = library.Folders();
	const double now_time = ImGui::GetTime();
	if (folder_exists_.size() != folders.size() || folder_exists_check_time_ < 0.0 ||
	    (now_time - folder_exists_check_time_) >= 3.0) {
		folder_exists_.assign(folders.size(), false);
		for (size_t i = 0; i < folders.size(); ++i) {
			folder_exists_[i] = BoardLibrary::FolderExists(folders[i]);
		}
		folder_exists_check_time_ = now_time;
	}
	const size_t missing_count =
	    static_cast<size_t>(std::count_if(boards.begin(), boards.end(), [](const LibraryBoard &board) { return board.missing; }));

	ImGui::Text(Tr("Schemes: %zu | Folders: %zu"), boards.size(), folders.size());
	if (missing_count > 0) {
		ImGui::SameLine();
		ImGui::TextColored(ImVec4(0.95f, 0.48f, 0.38f, 1.0f), Tr("Not found: %zu"), missing_count);
	}

	// ---------------------------------------------------------------- folders
	const ImGuiTreeNodeFlags folder_header_flags = ImGuiTreeNodeFlags_DefaultOpen;
	if (ImGui::CollapsingHeader((std::string(Tr("Associated folders")) + "###libraryFolders").c_str(), folder_header_flags)) {
		if (!folders.empty()) {
			const float row_height = ImGui::GetFrameHeightWithSpacing();
			const float list_height =
			    std::min(DPIF(96.0f), row_height * static_cast<float>(folders.size()) + ImGui::GetStyle().WindowPadding.y * 2.0f + DPIF(4.0f));
			ImGui::BeginChild("##libraryFolderList", ImVec2(0.0f, list_height), true);
			for (size_t i = 0; i < folders.size(); ++i) {
				ImGui::PushID(static_cast<int>(i));
				ImGui::AlignTextToFramePadding();
				if (ImGui::SmallButton(Tr("Remove"))) {
					library.CancelScan();
					library.RemoveFolder(i);
					selected_path_.clear();
					library.StartScan();
					SetStatus(Tr("Folder removed. Updating library..."), false);
					ImGui::PopID();
					break;
				}
				ImGui::SameLine();

				const bool exists       = i < folder_exists_.size() ? folder_exists_[i] : false;
				const std::string shown = EllipsizeLeft(folders[i], ImGui::GetContentRegionAvail().x - DPIF(220.0f));
				if (!exists) ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.95f, 0.48f, 0.38f, 1.0f));
				ImGui::TextUnformatted(shown.c_str());
				if (!exists) ImGui::PopStyleColor();
				if (ImGui::IsItemHovered()) {
					ImGui::SetTooltip("%s%s", folders[i].c_str(), exists ? "" : Tr("\n(not found)"));
				}
				ImGui::SameLine();
				if (!exists) {
					ImGui::TextDisabled("%s", Tr("(not found)"));
				} else {
					const size_t count = i < folder_counts_.size() ? folder_counts_[i] : 0;
					ImGui::TextDisabled(Tr("(%zu scheme%s)"), count, count == 1 ? "" : "s");
				}
				ImGui::PopID();
			}
			ImGui::EndChild();
		} else {
			ImGui::TextDisabled("%s", Tr("No associated folders yet. Add a folder to discover schemes automatically."));
		}

		if (ImGui::Button(Tr("Add folder..."))) {
			const filesystem::path picked = show_folder_picker();
			io.MouseDown[0]       = false;
			io.MouseClicked[0]    = false;
			io.MouseClickedPos[0] = ImVec2(0.0f, 0.0f);
			if (!picked.empty()) {
				std::string message;
				if (library.AddFolder(path_to_utf8(picked), &message)) {
					library.StartScan();
					SetStatus(message, false);
				} else {
					SetStatus(message, true);
				}
			}
		}
		ImGui::SameLine();
		if (ImGui::Button(Tr("Rescan"))) {
			status_.clear();
			library.StartScan();
		}
		if (library.IsScanning()) {
			ImGui::SameLine();
			if (ImGui::Button(Tr("Stop"))) {
				library.CancelScan();
				SetStatus(Tr("Scan stopped."), false);
			}
		}
		ImGui::SameLine();
		if (ImGui::Checkbox(Tr("Watch for changes"), &config.libraryAutoScan)) {
			obvconfig.WriteBool("libraryAutoScan", config.libraryAutoScan);
			library.SetWatchEnabled(config.libraryAutoScan);
		}
		if (ImGui::IsItemHovered()) {
			ImGui::SetTooltip(Tr("Automatically checks for new, modified or deleted files every %d s.\n"
			                     "Unchanged files are not read again (incremental scan).\n"
			                     "Disabled by default: use Rescan to update manually."),
			                  library.WatchIntervalSeconds());
		}

		if (library.IsScanning()) {
			static const char spinner[] = "|/-\\";
			const char frame            = spinner[static_cast<int>(ImGui::GetTime() * 8.0) & 3];
			ImGui::TextDisabled(Tr("%c Scanning for changes... %llu files checked, %llu schemes found (%llu unchanged)"),
			                    frame,
			                    static_cast<unsigned long long>(library.EntriesVisited()),
			                    static_cast<unsigned long long>(library.FoundCount()),
			                    static_cast<unsigned long long>(library.ReusedCount()));
		} else if (!status_.empty() && ImGui::GetTime() < status_expire_) {
			const ImVec4 color = status_is_error_ ? ImVec4(0.95f, 0.45f, 0.35f, 1.0f) : ImVec4(0.45f, 0.85f, 0.55f, 1.0f);
			ImGui::TextColored(color, "%s", status_.c_str());
		}

		if (!library.CacheDirectory().empty()) {
			if (library.CacheUsingFallback()) {
				ImGui::TextColored(ImVec4(0.92f, 0.72f, 0.32f, 1.0f),
				                   Tr("Cache: %s (no write permission in the executable folder; using user data folder)"),
				                   library.CacheDirectory().c_str());
			} else {
				ImGui::TextDisabled(Tr("Cache: %s"), library.CacheDirectory().c_str());
			}
			if (ImGui::IsItemHovered()) {
				ImGui::SetTooltip(Tr("Cache file:\n%s\nCreated automatically if missing."), library.CacheFilePath().c_str());
			}
		} else {
			ImGui::TextDisabled("%s", Tr("Cache: unavailable (could not create the cache folder)"));
		}

		ImGui::Separator();
		ImGui::BeginDisabled(missing_count == 0);
		if (ImGui::Button(Tr("Relocate missing"))) {
			ApplyBulkAction(library, 1);
		}
		if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
			ImGui::SetTooltip("%s", Tr("Try to automatically locate all missing schemes by matching file names in the associated folders."));
		}
		ImGui::SameLine();
		if (ImGui::Button(Tr("Remove missing"))) {
			pending_bulk_action_ = 2;
			bulk_confirm_open_   = true;
		}
		ImGui::EndDisabled();
		ImGui::SameLine();
		ImGui::BeginDisabled(boards.empty());
		if (ImGui::Button(Tr("Clear cache"))) {
			pending_bulk_action_ = 3;
			bulk_confirm_open_   = true;
		}
		if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
			ImGui::SetTooltip("%s", Tr("Remove all cached entries. Associated folders are kept and no files are deleted."));
		}
		ImGui::EndDisabled();
	}

	// ----------------------------------------------------------------- search
	ImGui::SeparatorText(Tr("Available schemes"));

	const ImGuiStyle &style = ImGui::GetStyle();
	const float clear_width = ImGui::CalcTextSize(Tr("Clear")).x + style.FramePadding.x * 2.0f;
	const float sort_width  = DPIF(122.0f);
	const float dir_width   = ImGui::CalcTextSize("DESC").x + style.FramePadding.x * 2.0f;
	float input_width = ImGui::GetContentRegionAvail().x - clear_width - sort_width - dir_width - style.ItemSpacing.x * 3.0f -
	                    DPIF(6.0f);
	if (input_width < DPIF(140.0f)) input_width = DPIF(140.0f);

	ImGui::SetNextItemWidth(input_width);
	if (focus_search_) {
		ImGui::SetKeyboardFocusHere();
		focus_search_ = false;
	}
	const bool search_enter =
	    ImGui::InputTextWithHint("##librarySearch", Tr("Search by name, folder or format..."), &search_, ImGuiInputTextFlags_EnterReturnsTrue);

	ImGui::SameLine();
	ImGui::BeginDisabled(search_.empty());
	if (ImGui::Button(Tr("Clear"))) {
		search_.clear();
	}
	ImGui::EndDisabled();

	ImGui::SameLine();
	const char *const kSortLabels[] = {Tr("Name"), Tr("Folder"), Tr("Format"), Tr("Modified"), Tr("Size")};
	ImGui::SetNextItemWidth(sort_width);
	ImGui::Combo("##librarySort", &sort_field_, kSortLabels, static_cast<int>(sizeof(kSortLabels) / sizeof(kSortLabels[0])));

	ImGui::SameLine();
	if (ImGui::Button((std::string(Tr(sort_ascending_ ? "ASC" : "DESC")) + "##librarySortDir").c_str())) {
		sort_ascending_ = !sort_ascending_;
	}
	if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", Tr("Change sort direction"));

	RebuildViewIfNeeded(library);

	if (search_enter && !view_.empty()) {
		const LibraryBoard &first = boards[view_.front()];
		selected_path_            = first.path;
		if (first.missing) {
			missing_dialog_path_ = first.path;
			open_missing_dialog_ = true;
		} else {
			request.path    = first.path;
			request.new_tab = io.KeyCtrl;
		}
	}

	if (search_.empty()) {
		ImGui::TextDisabled(Tr("%zu schemes"), view_.size());
	} else {
		ImGui::TextDisabled(Tr("%zu of %zu schemes match"), view_.size(), boards.size());
	}
	ImGui::SameLine();
	ImGui::TextDisabled("%s", Tr("- Enter opens the first result (Ctrl+Enter: new tab), double click opens the selected one"));

	// ------------------------------------------------------------------ table
	const float footer_height = ImGui::GetFrameHeightWithSpacing() + style.ItemSpacing.y + DPIF(4.0f);
	float table_height        = ImGui::GetContentRegionAvail().y - footer_height;
	if (table_height < DPIF(90.0f)) table_height = DPIF(90.0f);

	if (view_.empty()) {
		ImGui::BeginChild("##libraryEmpty", ImVec2(0.0f, table_height), true);
		if (boards.empty()) {
			if (library.IsScanning()) {
				ImGui::TextWrapped("%s", Tr("Scanning associated folders for schemes..."));
			} else if (folders.empty()) {
				ImGui::TextWrapped("%s", Tr("No associated folders yet. Use \"Add folder...\" or drag a folder onto the window to "
				                            "discover schemes automatically."));
			} else {
				ImGui::TextWrapped("%s", Tr("No compatible schemes were found in the associated folders."));
			}
		} else {
			ImGui::TextWrapped(Tr("No scheme matches the search \"%s\"."), search_.c_str());
			if (ImGui::Button(Tr("Clear search"))) {
				search_.clear();
			}
		}
		ImGui::EndChild();
	} else {
		const ImGuiTableFlags table_flags = ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY |
		                                    ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_Resizable;
		if (ImGui::BeginTable("##libraryTable", 5, table_flags, ImVec2(0.0f, table_height))) {
			ImGui::TableSetupScrollFreeze(0, 1);
			ImGui::TableSetupColumn(Tr("Scheme"), ImGuiTableColumnFlags_WidthStretch, 0.42f);
			ImGui::TableSetupColumn(Tr("Folder"), ImGuiTableColumnFlags_WidthStretch, 0.34f);
			ImGui::TableSetupColumn(Tr("Format"), ImGuiTableColumnFlags_WidthFixed, DPIF(82.0f));
			ImGui::TableSetupColumn(Tr("Modified"), ImGuiTableColumnFlags_WidthFixed, DPIF(164.0f));
			ImGui::TableSetupColumn(Tr("Size"), ImGuiTableColumnFlags_WidthFixed, DPIF(84.0f));
			ImGui::TableHeadersRow();

			ImGuiListClipper clipper;
			clipper.Begin(static_cast<int>(view_.size()));
			while (clipper.Step()) {
				for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row) {
					const size_t board_index = view_[static_cast<size_t>(row)];
					const LibraryBoard &board = boards[board_index];
					const bool is_current     = BoardLibrary::PathsEqual(board.path, current_board_path);
					const bool is_missing     = board.missing;
					const bool is_selected    = BoardLibrary::PathsEqual(board.path, selected_path_);

					ImGui::TableNextRow();
					ImGui::TableSetColumnIndex(0);
					ImGui::PushID(static_cast<int>(board_index));
					if (is_missing) {
						ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.95f, 0.48f, 0.38f, 1.0f));
					} else if (is_current) {
						ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.38f, 0.86f, 0.50f, 1.0f));
					}
					std::string label = board.name;
					if (is_missing) {
						label = std::string(Tr("[not found] ")) + board.name;
					} else if (is_current) {
						label = std::string(Tr("[open] ")) + board.name;
					}
					if (ImGui::Selectable(label.c_str(),
					                      is_selected,
					                      ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowDoubleClick)) {
						selected_path_ = board.path;
						if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
							if (is_missing) {
								missing_dialog_path_ = board.path;
								open_missing_dialog_ = true;
							} else {
								request.path    = board.path;
								request.new_tab = io.KeyCtrl;
							}
						}
					}
					if (is_missing) {
						ImGui::PopStyleColor();
						ImGui::SetItemTooltip(Tr("File not found at:\n%s\nUse Find/Relocate or Remove from cache."), board.path.c_str());
					} else if (is_current) {
						ImGui::PopStyleColor();
						ImGui::SetItemTooltip(Tr("Currently open scheme\n%s"), board.path.c_str());
					} else if (ImGui::IsItemHovered()) {
						ImGui::SetTooltip("%s", board.path.c_str());
					}
					ImGui::PopID();

					ImGui::TableSetColumnIndex(1);
					const std::string folder_text = board.folder.empty() ? "." : board.folder;
					ImGui::TextUnformatted(folder_text.c_str());

					ImGui::TableSetColumnIndex(2);
					ImGui::TextUnformatted(board.format.c_str());

					ImGui::TableSetColumnIndex(3);
					ImGui::TextUnformatted(FormatTime(board.modified).c_str());

					ImGui::TableSetColumnIndex(4);
					const std::string size_text = FormatSize(board.size);
					const float cell_avail      = ImGui::GetContentRegionAvail().x;
					const float text_width      = ImGui::CalcTextSize(size_text.c_str()).x;
					if (cell_avail > text_width) ImGui::SetCursorPosX(ImGui::GetCursorPosX() + cell_avail - text_width);
					ImGui::TextUnformatted(size_text.c_str());
				}
			}
			clipper.End();
			ImGui::EndTable();
		}
	}

	// ----------------------------------------------------------------- footer
	ImGui::Separator();
	const LibraryBoard *selected = nullptr;
	if (!selected_path_.empty()) {
		for (const auto &board : boards) {
			if (BoardLibrary::PathsEqual(board.path, selected_path_)) {
				selected = &board;
				break;
			}
		}
	}

	const float footer_avail = ImGui::GetContentRegionAvail().x;
	ImGui::AlignTextToFramePadding();
	if (selected && selected->missing) {
		const float relocate_width = ImGui::CalcTextSize(Tr("Find / Relocate...")).x + style.FramePadding.x * 2.0f;
		const float remove_width   = ImGui::CalcTextSize(Tr("Remove from cache")).x + style.FramePadding.x * 2.0f;
		const float buttons_width  = relocate_width + remove_width + style.ItemSpacing.x;
		const std::string shown_path = EllipsizeLeft(selected->path, footer_avail - buttons_width - DPIF(16.0f));
		ImGui::TextColored(ImVec4(0.95f, 0.48f, 0.38f, 1.0f), "%s", shown_path.c_str());
		if (ImGui::IsItemHovered()) ImGui::SetTooltip(Tr("Not found:\n%s"), selected->path.c_str());
		const float button_x = ImGui::GetWindowContentRegionMax().x - buttons_width;
		ImGui::SameLine(button_x > 0.0f ? button_x : 0.0f);
		const std::string old_path = selected->path;
		if (ImGui::Button(Tr("Find / Relocate..."))) {
			HandleRelocate(library, old_path);
		}
		ImGui::SameLine();
		if (ImGui::Button(Tr("Remove from cache"))) {
			HandleRemoveCached(library, old_path);
		}
	} else {
		const float open_width    = ImGui::CalcTextSize(Tr("Open")).x + style.FramePadding.x * 2.0f;
		const float open_new_width = ImGui::CalcTextSize(Tr("Open in a new tab")).x + style.FramePadding.x * 2.0f;
		const float buttons_width = open_width + open_new_width + style.ItemSpacing.x;
		if (selected) {
			const std::string shown_path = EllipsizeLeft(selected->path, footer_avail - buttons_width - DPIF(16.0f));
			ImGui::TextUnformatted(shown_path.c_str());
			if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", selected->path.c_str());
		} else {
			ImGui::TextDisabled("%s", Tr("Select a scheme from the list or type a search and press Enter."));
		}
		const float button_x = ImGui::GetWindowContentRegionMax().x - buttons_width;
		ImGui::SameLine(button_x > 0.0f ? button_x : 0.0f);
		ImGui::BeginDisabled(selected == nullptr);
		if (ImGui::Button(Tr("Open"), ImVec2(open_width, 0.0f)) && selected != nullptr) {
			request.path    = selected->path;
			request.new_tab = false;
		}
		ImGui::SameLine();
		if (ImGui::Button(Tr("Open in a new tab"), ImVec2(open_new_width, 0.0f)) && selected != nullptr) {
			request.path    = selected->path;
			request.new_tab = true;
		}
		ImGui::EndDisabled();
	}

	// ------------------------------------------------- missing entry dialog
	if (open_missing_dialog_) {
		ImGui::OpenPopup((std::string(Tr("Scheme not found")) + "###libraryMissing").c_str());
		open_missing_dialog_ = false;
	}
	if (ImGui::BeginPopupModal((std::string(Tr("Scheme not found")) + "###libraryMissing").c_str(), nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
		ImGui::TextUnformatted(Tr("The file is no longer at its original location:"));
		ImGui::PushTextWrapPos(DPIF(520.0f));
		ImGui::TextUnformatted(missing_dialog_path_.c_str());
		ImGui::PopTextWrapPos();
		ImGui::Spacing();
		ImGui::PushTextWrapPos(DPIF(520.0f));
		ImGui::TextUnformatted(Tr("You can look for it in the associated folders or choose its new location. If you deleted it, remove the "
		                          "entry from the cache list."));
		ImGui::PopTextWrapPos();
		ImGui::Spacing();
		if (ImGui::Button(Tr("Find / Relocate..."))) {
			const std::string old_path = missing_dialog_path_;
			ImGui::CloseCurrentPopup();
			HandleRelocate(library, old_path);
		}
		ImGui::SameLine();
		if (ImGui::Button(Tr("Remove from cache"))) {
			const std::string old_path = missing_dialog_path_;
			ImGui::CloseCurrentPopup();
			HandleRemoveCached(library, old_path);
		}
		ImGui::SameLine();
		if (ImGui::Button(Tr("Cancel")) || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
			ImGui::CloseCurrentPopup();
		}
		ImGui::EndPopup();
	}

	// -------------------------------------------- bulk cache confirmation
	const std::string bulk_popup_id = std::string(Tr("Confirm cache action")) + "###libraryBulkConfirm";
	if (bulk_confirm_open_) {
		ImGui::OpenPopup(bulk_popup_id.c_str());
		bulk_confirm_open_ = false;
	}
	if (ImGui::BeginPopupModal(bulk_popup_id.c_str(), nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
		ImGui::PushTextWrapPos(DPIF(520.0f));
		if (pending_bulk_action_ == 2) {
			ImGui::TextUnformatted(Tr("Remove all entries marked as not found from the cache? No files will be deleted."));
		} else if (pending_bulk_action_ == 3) {
			ImGui::TextUnformatted(Tr("Remove all cached entries? Associated folders are kept and no files will be deleted."));
		}
		ImGui::PopTextWrapPos();
		ImGui::Spacing();
		if (ImGui::Button(Tr("Confirm"))) {
			const int action     = pending_bulk_action_;
			pending_bulk_action_ = 0;
			ApplyBulkAction(library, action);
			ImGui::CloseCurrentPopup();
		}
		ImGui::SameLine();
		if (ImGui::Button(Tr("Cancel")) || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
			pending_bulk_action_ = 0;
			ImGui::CloseCurrentPopup();
		}
		ImGui::EndPopup();
	}

	ImGui::End();
	return request;
}
