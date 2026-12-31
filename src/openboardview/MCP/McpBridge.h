#pragma once

#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

struct BoardView;
class BoardLibrary;

struct McpPinInfo {
	std::string part;
	std::string pin;
	std::string pin_number;
	std::string net;
	std::string type;
	std::string side;
	std::string mount_type;
	std::string mfgcode;
	std::string population;
	float x_mm = 0.0f;
	float y_mm = 0.0f;
};

struct McpPartInfo {
	std::string refdes;
	std::string mfgcode;
	std::string population;
	std::string mount_type;
	std::string component_type;
	std::string side;
	float x_mm = 0.0f;
	float y_mm = 0.0f;
	float bbox_min_x_mm = 0.0f;
	float bbox_min_y_mm = 0.0f;
	float bbox_max_x_mm = 0.0f;
	float bbox_max_y_mm = 0.0f;
	bool has_bbox = false;
	bool has_alternates = false;
	int pin_count = 0;
};

struct McpAlternateInfo {
	std::string refdes;
	std::string side;
	std::string population;
	std::string mfgcode;
	std::string relation;
	float overlap = 0.0f;
	int shared_nets = 0;
};

struct McpNetInfo {
	std::string name;
	int number = 0;
	bool is_ground = false;
	int pin_count = 0;
};

struct McpAnnotationInfo {
	int id = 0;
	std::string side;
	std::string net;
	std::string part;
	std::string pin;
	std::string note;
	float x_mm = 0.0f;
	float y_mm = 0.0f;
};

struct McpLiveState {
	bool board_loaded      = false;
	std::string board_path;
	int part_count         = 0;
	int pin_count          = 0;
	int net_count          = 0;
	float board_width_mm   = 0.0f;
	float board_height_mm  = 0.0f;
	int active_side        = 0; // 0 = top, 1 = bottom
	int rotation           = 0;
	bool compare_mode      = false;
	int tab_count          = 0;
	int active_tab         = 0;
	bool has_selection     = false;
	McpPinInfo selected_pin;
	int selected_net_pin_count = 0;
	std::vector<McpPartInfo> highlighted_parts;
	int highlighted_parts_count = 0;
	std::vector<McpPinInfo> highlighted_pins;
	int highlighted_pins_count = 0;
	std::vector<std::string> search_terms;
	std::vector<McpAnnotationInfo> annotations;
};

// Thread-safe in-memory mirror of the active board and viewer state.
// The UI thread calls RefreshBoard()/UpdateLive(); MCP worker threads call the
// read-only query methods.
class McpBridge {
  public:
	McpBridge() = default;
	McpBridge(const McpBridge &)            = delete;
	McpBridge &operator=(const McpBridge &) = delete;

	void RefreshBoard(const BoardView &view);
	void UpdateLive(const BoardView &view);
	void UpdateLibrary(const BoardLibrary &library);
	void Clear();

	struct BoardInfo {
		bool loaded      = false;
		std::string path;
		int parts        = 0;
		int pins         = 0;
		int nets         = 0;
		float width_mm   = 0.0f;
		float height_mm  = 0.0f;
	};
	struct SearchPartsResult {
		uint64_t total = 0;
		std::vector<McpPartInfo> items;
	};
	struct SearchNetsResult {
		uint64_t total = 0;
		std::vector<McpNetInfo> items;
	};
	struct PartResult {
		bool found       = false;
		McpPartInfo part;
		int pin_total    = 0;
		int pin_offset   = 0;
		bool has_more    = false;
		int next_offset  = 0;
		std::vector<McpPinInfo> pins;
		std::vector<std::string> nets; // unique net names across ALL pins of the part
		std::vector<McpAlternateInfo> alternates; // geometric/connectivity overlap candidates
	};
	struct NetResult {
		bool found       = false;
		McpNetInfo net;
		int offset       = 0;
		bool has_more    = false;
		int next_offset  = 0;
		std::vector<McpPinInfo> pins;
	};
	struct PinResult {
		bool found             = false;
		McpPinInfo pin;
		std::string part_mfgcode;
		std::string part_population;
		std::string part_mount_type;
		std::string part_component_type;
		int net_pin_count      = 0;
		bool net_is_ground     = false;
		int net_number         = 0;
		std::vector<McpPinInfo> net_sample;
	};
	struct AnnotationsResult {
		uint64_t total = 0;
		std::vector<McpAnnotationInfo> items;
	};
	struct NeighborPartInfo {
		std::string refdes;
		std::string mfgcode;
		std::string population;
		std::string pin;
		int pin_count = 0;
		std::string other_net; // for 2-pin passives/diodes: the net on the opposite pin
	};
	struct NeighborNetInfo {
		std::string net;
		int pin_count = 0;
		std::vector<std::string> self_pins;
		std::vector<NeighborPartInfo> neighbors;
	};
	struct PartNeighborhoodResult {
		bool found = false;
		McpPartInfo part;
		std::vector<McpAlternateInfo> alternates;
		std::vector<std::string> global_nets; // GND or nets > max_net_pins
		std::vector<NeighborNetInfo> small_nets;
	};
	enum class FocusKind { None = 0, Part, Net };
	struct FocusRequest {
		FocusKind kind = FocusKind::None;
		std::string target;
	};
	struct HighlightItem {
		std::string name;
		std::string role;  // target, power, control, signal, fault, info
		std::string label; // optional short tag
	};
	struct HighlightsState {
		std::vector<HighlightItem> parts;
		std::vector<HighlightItem> nets;
	};
	struct SetHighlightsResult {
		bool ok = false;
		int applied_parts = 0;
		int applied_nets  = 0;
		bool truncated    = false;
		std::vector<std::string> not_found;
	};
	struct LibraryBoardInfo {
		std::string path;
		std::string name;
		std::string folder;
		std::string root;
		std::string format;
		std::string extension;
		uint64_t size = 0;
		bool missing  = false;
	};
	struct SearchLibraryResult {
		std::vector<std::string> folders;
		bool scanning       = false;
		int total_boards    = 0;
		int total_matches   = 0;
		int offset          = 0;
		int limit           = 25;
		bool has_more       = false;
		int next_offset     = 0;
		std::vector<LibraryBoardInfo> items;
	};
	struct OpenBoardRequest {
		std::string path;
		bool new_tab = false;
	};
	struct OpenBoardResult {
		bool ok       = false;
		std::string error;
		std::string path;
		int parts      = 0;
		int pins       = 0;
		int nets       = 0;
		int active_tab = 0;
		int tabs       = 0;
	};

	static constexpr int kMaxHighlightParts = 6;
	static constexpr int kMaxHighlightNets  = 4;

	BoardInfo GetBoardInfo() const;
	McpLiveState GetLiveState() const;
	SearchPartsResult SearchParts(const std::string &query, int limit) const;
	SearchNetsResult SearchNets(const std::string &query, int limit) const;
	PartResult GetPart(const std::string &refdes, int pin_offset, int pin_limit) const;
	PartNeighborhoodResult GetPartNeighborhood(const std::string &refdes, int max_net_pins, int max_neighbors) const;
	NetResult GetNet(const std::string &name, int offset, int limit) const;
	PinResult GetPin(const std::string &refdes, const std::string &pin) const;
	AnnotationsResult GetAnnotations(const std::string &part_filter, const std::string &net_filter, int limit) const;
	SearchLibraryResult SearchLibrary(const std::string &query,
	                                  const std::string &format_filter,
	                                  bool include_missing,
	                                  int offset,
	                                  int limit) const;

	// Thread-safe UI navigation, board-opening & AI highlight overlay requests.
	bool HasPendingActions() const;
	bool RequestFocus(FocusKind kind, const std::string &target);
	bool ConsumeFocusRequest(FocusRequest &out);
	OpenBoardResult RequestOpenBoard(const std::string &path, bool new_tab, int timeout_ms = 8000);
	bool ConsumeOpenBoardRequest(OpenBoardRequest &out);
	void CompleteOpenBoardRequest(const OpenBoardResult &result);
	SetHighlightsResult SetHighlights(const std::vector<HighlightItem> &parts, const std::vector<HighlightItem> &nets);
	void ClearHighlights();
	HighlightsState GetHighlights() const;
	bool ConsumeHighlightsDirty();

  private:
	struct PinRecord {
		McpPinInfo info;
		int part_index = -1;
		int net_index  = -1;
	};
	struct PartRecord {
		McpPartInfo info;
		std::vector<int> pin_indices;
		std::vector<int> meaningful_net_indices; // unique, excluding GND and >50-pin global nets
		std::vector<McpAlternateInfo> alternates;
	};
	struct NetRecord {
		McpNetInfo info;
		std::vector<int> pin_indices;
	};

	mutable std::mutex mutex_;
	bool has_snapshot_           = false;
	std::string snapshot_path_;
	float snapshot_width_mm_     = 0.0f;
	float snapshot_height_mm_    = 0.0f;
	std::vector<PartRecord> parts_;
	std::vector<NetRecord> nets_;
	std::vector<PinRecord> pins_;
	std::unordered_map<std::string, int> part_index_by_lower_refdes_;
	std::unordered_map<std::string, int> net_index_by_lower_name_;
	std::unordered_map<std::string, bool> alternate_by_refdes_;
	McpLiveState live_;
	FocusRequest pending_focus_;
	HighlightsState highlights_;
	bool highlights_dirty_ = false;

	uint64_t library_version_ = UINT64_MAX;
	bool library_scanning_    = false;
	std::vector<std::string> library_folders_;
	std::vector<LibraryBoardInfo> library_boards_;

	std::condition_variable open_cv_;
	bool open_pending_     = false;
	bool open_in_progress_ = false;
	bool open_done_        = false;
	OpenBoardRequest pending_open_;
	OpenBoardResult last_open_result_;
};