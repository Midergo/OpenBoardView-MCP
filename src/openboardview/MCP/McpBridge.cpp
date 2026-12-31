#include "McpBridge.h"
#include "BoardView.h"
#include "Board.h"
#include "BoardLibrary.h"
#include "Annotations.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <sstream>
#include <unordered_map>
#include <unordered_set>
#include <cmath>
#include <utility>

namespace {

// Board coordinates are stored in thou (1/1000 inch); report millimeters.
constexpr float kThouToMm = 0.0254f;

std::string LowerCase(const std::string &value) {
	std::string out = value;
	for (char &c : out) {
		c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
	}
	return out;
}

// Side of the board an element lives on (same mapping for components and pins).
const char *SideToString(EBoardSide side) {
	switch (side) {
		case kBoardSideTop:    return "top";
		case kBoardSideBottom: return "bottom";
		default:               return "both";
	}
}

const char *PinTypeToString(Pin::EPinType type) {
	switch (type) {
		case Pin::kPinTypeNotConnected: return "not_connected";
		case Pin::kPinTypeComponent:    return "component";
		case Pin::kPinTypeVia:          return "via";
		case Pin::kPinTypeTestPad:      return "test_pad";
		case Pin::kPinTypeUnkown:
		default:                        return "unknown";
	}
}

const char *ComponentTypeToString(Component::EComponentType type) {
	switch (type) {
		case Component::kComponentTypeDummy:      return "dummy";
		case Component::kComponentTypeConnector:  return "connector";
		case Component::kComponentTypeIC:         return "ic";
		case Component::kComponentTypeResistor:   return "resistor";
		case Component::kComponentTypeCapacitor:  return "capacitor";
		case Component::kComponentTypeDiode:      return "diode";
		case Component::kComponentTypeTransistor: return "transistor";
		case Component::kComponentTypeCrystal:    return "crystal";
		case Component::kComponentTypeJellyBean:  return "jellybean";
		case Component::kComponentTypeUnknown:
		default:                                  return "unknown";
	}
}

// Snapshot of a single Pin. Positions are thou in the board file, mm on output.
McpPinInfo MakePinInfo(const Pin &pin) {
	McpPinInfo info;
	Component *comp = pin.component.get();
	info.part       = comp ? comp->name : std::string();
	info.pin        = pin.name;
	info.pin_number = pin.number;
	info.net        = pin.net ? pin.net->name : std::string();
	info.type       = PinTypeToString(pin.type);
	info.side       = SideToString(pin.board_side);
	info.mount_type = comp ? comp->mount_type_str() : std::string();
	info.mfgcode    = comp ? comp->mfgcode : std::string();
	info.population = comp ? comp->population_str() : std::string("unknown");
	info.x_mm       = pin.position.x * kThouToMm;
	info.y_mm       = pin.position.y * kThouToMm;
	return info;
}

// Snapshot of a single Component; position is the average of its pin positions.
McpPartInfo MakePartInfo(Component &comp) {
	McpPartInfo info;
	info.refdes         = comp.name;
	info.mfgcode        = comp.mfgcode;
	info.population     = comp.population_str();
	info.mount_type     = comp.mount_type_str();
	info.component_type = ComponentTypeToString(comp.component_type);
	info.side           = SideToString(comp.board_side);
	info.pin_count      = static_cast<int>(comp.pins.size());

	double sum_x = 0.0;
	double sum_y = 0.0;
	size_t count = 0;
	double min_x = 0.0, min_y = 0.0, max_x = 0.0, max_y = 0.0;
	bool first = true;
	for (const auto &pin : comp.pins) {
		if (!pin) continue;
		const double x_mm = pin->position.x * static_cast<double>(kThouToMm);
		const double y_mm = pin->position.y * static_cast<double>(kThouToMm);
		sum_x += x_mm;
		sum_y += y_mm;
		if (first) {
			min_x = max_x = x_mm;
			min_y = max_y = y_mm;
			first = false;
		} else {
			min_x = std::min(min_x, x_mm);
			min_y = std::min(min_y, y_mm);
			max_x = std::max(max_x, x_mm);
			max_y = std::max(max_y, y_mm);
		}
		++count;
	}
	if (count > 0) {
		info.x_mm = static_cast<float>(sum_x / static_cast<double>(count));
		info.y_mm = static_cast<float>(sum_y / static_cast<double>(count));
		info.bbox_min_x_mm = static_cast<float>(min_x);
		info.bbox_min_y_mm = static_cast<float>(min_y);
		info.bbox_max_x_mm = static_cast<float>(max_x);
		info.bbox_max_y_mm = static_cast<float>(max_y);
		info.has_bbox = true;
	}
	return info;
}

int ClampLimit(int limit, int fallback, int max_limit) {
	if (limit <= 0) return fallback;
	return std::min(limit, max_limit);
}

} // namespace

void McpBridge::RefreshBoard(const BoardView &view) {
	std::lock_guard<std::mutex> lock(mutex_);

	parts_.clear();
	nets_.clear();
	pins_.clear();
	part_index_by_lower_refdes_.clear();
	net_index_by_lower_name_.clear();
	alternate_by_refdes_.clear();
	highlights_.parts.clear();
	highlights_.nets.clear();
	has_snapshot_ = false;
	snapshot_path_.clear();
	snapshot_width_mm_  = 0.0f;
	snapshot_height_mm_ = 0.0f;

	if (!view.m_board) {
		return;
	}

	snapshot_path_       = view.m_currentBoardPath;
	snapshot_width_mm_   = static_cast<float>(view.m_boardWidth)  * kThouToMm;
	snapshot_height_mm_  = static_cast<float>(view.m_boardHeight) * kThouToMm;

	// Nets first so every pin can resolve its net index.
	std::unordered_map<const Net *, int> net_index_by_ptr;
	net_index_by_ptr.reserve(view.m_board->Nets().size());
	for (const auto &net : view.m_board->Nets()) {
		if (!net) continue;
		NetRecord record;
		record.info.name      = net->name;
		record.info.number    = net->number;
		record.info.is_ground = net->is_ground;
		record.info.pin_count = 0;
		const int net_idx = static_cast<int>(nets_.size());
		net_index_by_ptr[net.get()] = net_idx;
		if (!record.info.name.empty()) {
			net_index_by_lower_name_.emplace(LowerCase(record.info.name), net_idx);
		}
		nets_.push_back(std::move(record));
	}

	std::unordered_map<const Component *, int> part_index_by_ptr;
	part_index_by_ptr.reserve(view.m_board->Components().size());
	for (const auto &comp : view.m_board->Components()) {
		if (!comp) continue;
		PartRecord record;
		record.info = MakePartInfo(*comp);
		const int part_idx = static_cast<int>(parts_.size());
		part_index_by_ptr[comp.get()] = part_idx;
		if (!record.info.refdes.empty()) {
			part_index_by_lower_refdes_.emplace(LowerCase(record.info.refdes), part_idx);
		}
		parts_.push_back(std::move(record));
	}

	// Pins() contains every pin in the board; link them into parts and nets.
	for (const auto &pin : view.m_board->Pins()) {
		if (!pin) continue;
		PinRecord record;
		record.info = MakePinInfo(*pin);

		Component *owner = pin->component.get();
		auto part_it = owner ? part_index_by_ptr.find(owner) : part_index_by_ptr.end();
		record.part_index = part_it != part_index_by_ptr.end() ? part_it->second : -1;

		Net *net = pin->net;
		auto net_it = net ? net_index_by_ptr.find(net) : net_index_by_ptr.end();
		record.net_index = net_it != net_index_by_ptr.end() ? net_it->second : -1;

		const int part_index = record.part_index;
		const int net_index  = record.net_index;
		const int pin_index  = static_cast<int>(pins_.size());
		pins_.push_back(std::move(record));

		if (part_index >= 0) {
			parts_[part_index].pin_indices.push_back(pin_index);
		}
		if (net_index >= 0) {
			nets_[net_index].pin_indices.push_back(pin_index);
		}
	}

	for (auto &net : nets_) {
		net.info.pin_count = static_cast<int>(net.pin_indices.size());
	}

	// Per-part meaningful nets (exclude GND and high-fanout global rails).
	for (auto &part : parts_) {
		std::vector<int> all_net_indices;
		all_net_indices.reserve(part.pin_indices.size());
		for (const int pin_index : part.pin_indices) {
			const int net_index = pins_[static_cast<size_t>(pin_index)].net_index;
			if (net_index >= 0 && net_index < static_cast<int>(nets_.size())) {
				all_net_indices.push_back(net_index);
			}
		}
		std::sort(all_net_indices.begin(), all_net_indices.end());
		all_net_indices.erase(std::unique(all_net_indices.begin(), all_net_indices.end()), all_net_indices.end());
		part.meaningful_net_indices.clear();
		for (const int net_index : all_net_indices) {
			const McpNetInfo &net = nets_[static_cast<size_t>(net_index)].info;
			if (net.is_ground || net.pin_count > 50) continue;
			part.meaningful_net_indices.push_back(net_index);
		}
		part.alternates.clear();
		part.info.has_alternates = false;
	}

	auto bbox_area = [](const McpPartInfo &part) -> double {
		const double w = static_cast<double>(part.bbox_max_x_mm) - static_cast<double>(part.bbox_min_x_mm);
		const double h = static_cast<double>(part.bbox_max_y_mm) - static_cast<double>(part.bbox_min_y_mm);
		return (w > 0.0 && h > 0.0) ? (w * h) : 0.0;
	};

	auto shared_net_count = [](const std::vector<int> &a, const std::vector<int> &b) -> int {
		int shared = 0;
		size_t i = 0, j = 0;
		while (i < a.size() && j < b.size()) {
			if (a[i] == b[j]) {
				++shared;
				++i;
				++j;
			} else if (a[i] < b[j]) {
				++i;
			} else {
				++j;
			}
		}
		return shared;
	};

	struct AlternateCandidate {
		size_t index;
		double area;
	};
	std::vector<AlternateCandidate> candidates;
	candidates.reserve(parts_.size());
	for (size_t i = 0; i < parts_.size(); ++i) {
		const auto &p = parts_[i];
		if (p.info.component_type == "dummy" || p.info.refdes == "...") continue;
		if (!p.info.has_bbox || p.info.pin_count <= 0 || p.meaningful_net_indices.empty()) continue;
		const double area = bbox_area(p.info);
		if (area <= 0.0) continue;
		candidates.push_back({i, area});
	}
	std::sort(candidates.begin(), candidates.end(), [this](const AlternateCandidate &lhs, const AlternateCandidate &rhs) {
		return parts_[lhs.index].info.bbox_min_x_mm < parts_[rhs.index].info.bbox_min_x_mm;
	});

	for (size_t ci = 0; ci < candidates.size(); ++ci) {
		auto &a = parts_[candidates[ci].index];
		const double area_a = candidates[ci].area;

		for (size_t cj = ci + 1; cj < candidates.size(); ++cj) {
			auto &b = parts_[candidates[cj].index];
			if (b.info.bbox_min_x_mm >= a.info.bbox_max_x_mm) break;
			const double area_b = candidates[cj].area;

			const double inter_x0 = std::max(static_cast<double>(a.info.bbox_min_x_mm), static_cast<double>(b.info.bbox_min_x_mm));
			const double inter_y0 = std::max(static_cast<double>(a.info.bbox_min_y_mm), static_cast<double>(b.info.bbox_min_y_mm));
			const double inter_x1 = std::min(static_cast<double>(a.info.bbox_max_x_mm), static_cast<double>(b.info.bbox_max_x_mm));
			const double inter_y1 = std::min(static_cast<double>(a.info.bbox_max_y_mm), static_cast<double>(b.info.bbox_max_y_mm));
			if (inter_x1 <= inter_x0 || inter_y1 <= inter_y0) continue;

			const double overlap = ((inter_x1 - inter_x0) * (inter_y1 - inter_y0)) / std::min(area_a, area_b);
			if (overlap < 0.5) continue;

			const int shared = shared_net_count(a.meaningful_net_indices, b.meaningful_net_indices);
			const int min_pins = std::min(a.info.pin_count, b.info.pin_count);
			const int required_shared = (min_pins <= 3) ? 1 : 3;
			if (shared < required_shared) continue;

			const size_t min_nets = std::min(a.meaningful_net_indices.size(), b.meaningful_net_indices.size());
			if (min_nets == 0 || (static_cast<double>(shared) / static_cast<double>(min_nets)) < 0.5) continue;

			const bool a_no_assembled = a.info.population == "no_assembled";
			const bool b_no_assembled = b.info.population == "no_assembled";
			const bool a_assembled = a.info.population == "assembled";
			const bool b_assembled = b.info.population == "assembled";

			std::string relation;
			if (a_no_assembled || b_no_assembled) {
				if (a_no_assembled && b_no_assembled) {
					relation = "alternate_unpopulated";
				} else if ((a_no_assembled && b_assembled) || (b_no_assembled && a_assembled)) {
					relation = "alternate_footprint";
				} else {
					relation = "alternate_candidate";
				}
			} else if (a_assembled && b_assembled) {
				relation = (a.info.side == b.info.side) ? "same_side_overlap" : "overlap_candidate";
			} else {
				relation = "overlap_candidate";
			}

			McpAlternateInfo alt_a;
			alt_a.refdes = b.info.refdes;
			alt_a.side = b.info.side;
			alt_a.population = b.info.population;
			alt_a.mfgcode = b.info.mfgcode;
			alt_a.relation = relation;
			alt_a.overlap = static_cast<float>(overlap);
			alt_a.shared_nets = shared;
			a.alternates.push_back(std::move(alt_a));

			McpAlternateInfo alt_b;
			alt_b.refdes = a.info.refdes;
			alt_b.side = a.info.side;
			alt_b.population = a.info.population;
			alt_b.mfgcode = a.info.mfgcode;
			alt_b.relation = relation;
			alt_b.overlap = static_cast<float>(overlap);
			alt_b.shared_nets = shared;
			b.alternates.push_back(std::move(alt_b));
		}
	}

	for (auto &part : parts_) {
		std::sort(part.alternates.begin(), part.alternates.end(), [](const McpAlternateInfo &lhs, const McpAlternateInfo &rhs) {
			if (lhs.relation != rhs.relation) return lhs.relation < rhs.relation;
			if (lhs.overlap != rhs.overlap) return lhs.overlap > rhs.overlap;
			return lhs.refdes < rhs.refdes;
		});
		part.info.has_alternates = !part.alternates.empty();
		alternate_by_refdes_[part.info.refdes] = part.info.has_alternates;
	}

	has_snapshot_ = true;
}

void McpBridge::UpdateLive(const BoardView &view) {
	McpLiveState s;

	s.board_loaded = view.m_validBoard && view.m_board != nullptr;
	s.board_path   = view.m_currentBoardPath;

	if (view.m_board) {
		s.part_count = static_cast<int>(view.m_board->Components().size());
		s.pin_count  = static_cast<int>(view.m_board->Pins().size());
		s.net_count  = static_cast<int>(view.m_board->Nets().size());
	}

	s.board_width_mm  = static_cast<float>(view.m_boardWidth)  * kThouToMm;
	s.board_height_mm = static_cast<float>(view.m_boardHeight) * kThouToMm;
	s.active_side     = view.m_current_side;
	s.rotation        = view.m_rotation;
	s.compare_mode    = view.m_compareMode;
	s.tab_count       = static_cast<int>(view.m_tabs.size());
	s.active_tab      = static_cast<int>(view.m_activeTab);

	for (int i = 0; i < 3; ++i) {
		if (view.m_search[i][0] != '\0') {
			s.search_terms.emplace_back(view.m_search[i]);
		}
	}

	for (const auto &ann : view.m_annotations.annotations) {
		McpAnnotationInfo info;
		info.id    = ann.id;
		info.side  = ann.side == 0 ? "top" : "bottom";
		info.net   = ann.net;
		info.part  = ann.part;
		info.pin   = ann.pin;
		info.note  = ann.note;
		info.x_mm  = static_cast<float>(ann.x * kThouToMm);
		info.y_mm  = static_cast<float>(ann.y * kThouToMm);
		s.annotations.push_back(std::move(info));
	}

	if (view.m_pinSelected) {
		s.has_selection = true;
		s.selected_pin  = MakePinInfo(*view.m_pinSelected);
		s.selected_net_pin_count = view.m_pinSelected->net
			? static_cast<int>(view.m_pinSelected->net->pins.size())
			: 0;
	}

	s.highlighted_parts_count = static_cast<int>(view.m_partHighlighted.size());
	const size_t part_copy_limit = std::min<size_t>(static_cast<size_t>(s.highlighted_parts_count), 24);
	for (size_t i = 0; i < part_copy_limit; ++i) {
		const auto &comp = view.m_partHighlighted[i];
		if (!comp) continue;
		s.highlighted_parts.push_back(MakePartInfo(*comp));
	}

	s.highlighted_pins_count = static_cast<int>(view.m_pinHighlighted.size());
	const size_t pin_copy_limit = std::min<size_t>(static_cast<size_t>(s.highlighted_pins_count), 24);
	for (size_t i = 0; i < pin_copy_limit; ++i) {
		const auto &pin = view.m_pinHighlighted[i];
		if (!pin) continue;
		s.highlighted_pins.push_back(MakePinInfo(*pin));
	}

	std::lock_guard<std::mutex> lock(mutex_);
	for (auto &part : s.highlighted_parts) {
		auto it = alternate_by_refdes_.find(part.refdes);
		part.has_alternates = (it != alternate_by_refdes_.end()) && it->second;
	}
	live_ = std::move(s);
}

void McpBridge::Clear() {
	std::lock_guard<std::mutex> lock(mutex_);

	parts_.clear();
	nets_.clear();
	pins_.clear();
	part_index_by_lower_refdes_.clear();
	net_index_by_lower_name_.clear();
	alternate_by_refdes_.clear();
	highlights_.parts.clear();
	highlights_.nets.clear();
	has_snapshot_ = false;
	snapshot_path_.clear();
	snapshot_width_mm_  = 0.0f;
	snapshot_height_mm_ = 0.0f;
	live_ = McpLiveState{};
}

McpBridge::BoardInfo McpBridge::GetBoardInfo() const {
	std::lock_guard<std::mutex> lock(mutex_);

	BoardInfo info;
	info.loaded    = has_snapshot_;
	info.path      = snapshot_path_;
	info.parts     = static_cast<int>(parts_.size());
	info.pins      = static_cast<int>(pins_.size());
	info.nets      = static_cast<int>(nets_.size());
	info.width_mm  = snapshot_width_mm_;
	info.height_mm = snapshot_height_mm_;
	return info;
}

McpLiveState McpBridge::GetLiveState() const {
	std::lock_guard<std::mutex> lock(mutex_);
	return live_;
}

McpBridge::SearchPartsResult McpBridge::SearchParts(const std::string &query, int limit) const {
	std::lock_guard<std::mutex> lock(mutex_);

	SearchPartsResult result;
	const std::string q = LowerCase(query);
	if (q.empty()) {
		return result;
	}

	const int max_items = ClampLimit(limit, 15, 50);
	for (const auto &part : parts_) {
		if (part.info.component_type == "dummy" || part.info.refdes == "...") {
			continue;
		}
		const bool match = LowerCase(part.info.refdes).find(q) != std::string::npos ||
		                   LowerCase(part.info.mfgcode).find(q) != std::string::npos;
		if (!match) continue;
		++result.total;
		if (static_cast<int>(result.items.size()) < max_items) {
			result.items.push_back(part.info);
		}
	}
	return result;
}

McpBridge::SearchNetsResult McpBridge::SearchNets(const std::string &query, int limit) const {
	std::lock_guard<std::mutex> lock(mutex_);

	SearchNetsResult result;
	const std::string q = LowerCase(query);
	if (q.empty()) {
		return result;
	}

	const int max_items = ClampLimit(limit, 15, 50);
	for (const auto &net : nets_) {
		if (LowerCase(net.info.name).find(q) == std::string::npos) continue;
		++result.total;
		if (static_cast<int>(result.items.size()) < max_items) {
			result.items.push_back(net.info);
		}
	}
	return result;
}

McpBridge::PartResult McpBridge::GetPart(const std::string &refdes, int pin_offset, int pin_limit) const {
	std::lock_guard<std::mutex> lock(mutex_);

	PartResult result;
	const std::string want = LowerCase(refdes);
	const auto pit = part_index_by_lower_refdes_.find(want);
	if (pit == part_index_by_lower_refdes_.end()) {
		return result;
	}
	const PartRecord *found_part = &parts_[static_cast<size_t>(pit->second)];

	result.found    = true;
	result.part     = found_part->info;
	result.pin_total = static_cast<int>(found_part->pin_indices.size());
	result.pin_offset = std::clamp(pin_offset, 0, result.pin_total);

	const int limit = ClampLimit(pin_limit, 60, 200);
	const int remaining = result.pin_total - result.pin_offset;
	const int page_size = std::min(limit, remaining);
	for (int i = 0; i < page_size; ++i) {
		const int pin_index = found_part->pin_indices[static_cast<size_t>(result.pin_offset + i)];
		result.pins.push_back(pins_[static_cast<size_t>(pin_index)].info);
	}
	result.has_more   = (result.pin_offset + static_cast<int>(result.pins.size())) < result.pin_total;
	result.next_offset = result.has_more ? result.pin_offset + static_cast<int>(result.pins.size()) : 0;
	result.alternates = found_part->alternates;

	// Aggregate unique non-empty net names across ALL pins of the part (not just this page).
	std::vector<std::string> all_nets;
	for (const int pin_index : found_part->pin_indices) {
		const int net_index = pins_[static_cast<size_t>(pin_index)].net_index;
		if (net_index < 0 || net_index >= static_cast<int>(nets_.size())) {
			continue;
		}
		const std::string &net_name = nets_[static_cast<size_t>(net_index)].info.name;
		if (net_name.empty()) {
			continue;
		}
		if (std::find(all_nets.begin(), all_nets.end(), net_name) == all_nets.end()) {
			all_nets.push_back(net_name);
		}
	}
	std::sort(all_nets.begin(), all_nets.end());
	result.nets = std::move(all_nets);
	return result;
}

McpBridge::NetResult McpBridge::GetNet(const std::string &name, int offset, int limit) const {
	std::lock_guard<std::mutex> lock(mutex_);

	NetResult result;
	const std::string want = LowerCase(name);
	const auto nit = net_index_by_lower_name_.find(want);
	if (nit == net_index_by_lower_name_.end()) {
		return result;
	}
	const NetRecord *found_net = &nets_[static_cast<size_t>(nit->second)];

	result.found  = true;
	result.net    = found_net->info;
	const int total = static_cast<int>(found_net->pin_indices.size());
	result.offset   = std::clamp(offset, 0, total);

	const int limit_clamped = ClampLimit(limit, 60, 200);
	const int remaining = total - result.offset;
	const int page_size = std::min(limit_clamped, remaining);
	for (int i = 0; i < page_size; ++i) {
		const int pin_index = found_net->pin_indices[static_cast<size_t>(result.offset + i)];
		result.pins.push_back(pins_[static_cast<size_t>(pin_index)].info);
	}
	result.has_more   = (result.offset + static_cast<int>(result.pins.size())) < total;
	result.next_offset = result.has_more ? result.offset + static_cast<int>(result.pins.size()) : 0;
	return result;
}

McpBridge::PinResult McpBridge::GetPin(const std::string &refdes, const std::string &pin) const {
	std::lock_guard<std::mutex> lock(mutex_);

	PinResult result;
	const std::string want_part = LowerCase(refdes);
	const std::string want_pin  = LowerCase(pin);

	const auto pit = part_index_by_lower_refdes_.find(want_part);
	if (pit == part_index_by_lower_refdes_.end()) {
		return result;
	}
	const PartRecord *found_part = &parts_[static_cast<size_t>(pit->second)];

	int found_pin_index = -1;
	for (const int pin_index : found_part->pin_indices) {
		const PinRecord &record = pins_[static_cast<size_t>(pin_index)];
		if (LowerCase(record.info.pin) == want_pin ||
		    LowerCase(record.info.pin_number) == want_pin) {
			found_pin_index = pin_index;
			break;
		}
	}
	if (found_pin_index < 0) {
		return result;
	}

	const PinRecord &record = pins_[static_cast<size_t>(found_pin_index)];
	result.found = true;
	result.pin   = record.info;
	result.part_mfgcode        = found_part->info.mfgcode;
	result.part_population     = found_part->info.population;
	result.part_mount_type     = found_part->info.mount_type;
	result.part_component_type = found_part->info.component_type;

	if (record.net_index >= 0) {
		const NetRecord &net = nets_[static_cast<size_t>(record.net_index)];
		result.net_pin_count = static_cast<int>(net.pin_indices.size());
		result.net_is_ground = net.info.is_ground;
		result.net_number    = net.info.number;
		for (const int other_index : net.pin_indices) {
			if (other_index == found_pin_index) continue;
			if (static_cast<int>(result.net_sample.size()) >= 12) break;
			result.net_sample.push_back(pins_[static_cast<size_t>(other_index)].info);
		}
	}
	return result;
}

McpBridge::AnnotationsResult McpBridge::GetAnnotations(const std::string &part_filter,
                                                        const std::string &net_filter,
                                                        int limit) const {
	std::lock_guard<std::mutex> lock(mutex_);

	AnnotationsResult result;
	const std::string part_q = LowerCase(part_filter);
	const std::string net_q  = LowerCase(net_filter);
	const int max_items = ClampLimit(limit, 20, 100);

	for (const auto &ann : live_.annotations) {
		if (!part_q.empty() && LowerCase(ann.part).find(part_q) == std::string::npos) continue;
		if (!net_q.empty() && LowerCase(ann.net).find(net_q) == std::string::npos) continue;
		++result.total;
		if (static_cast<int>(result.items.size()) < max_items) {
			result.items.push_back(ann);
		}
	}
	return result;
}

McpBridge::PartNeighborhoodResult McpBridge::GetPartNeighborhood(const std::string &refdes,
                                                                 int max_net_pins,
                                                                 int max_neighbors) const {
	std::lock_guard<std::mutex> lock(mutex_);

	PartNeighborhoodResult result;
	const std::string want = LowerCase(refdes);
	const auto pit = part_index_by_lower_refdes_.find(want);
	if (pit == part_index_by_lower_refdes_.end()) {
		return result;
	}
	const int found_part_index = pit->second;

	const int net_pin_cap  = ClampLimit(max_net_pins, 15, 50);
	const int neighbor_cap = ClampLimit(max_neighbors, 30, 80);

	const PartRecord &part = parts_[static_cast<size_t>(found_part_index)];
	result.found      = true;
	result.part       = part.info;
	result.alternates = part.alternates;

	// Group this part's pins by net_index.
	std::unordered_map<int, std::vector<std::string>> self_pins_by_net;
	std::vector<int> unique_nets;
	for (const int pin_index : part.pin_indices) {
		const PinRecord &pin_rec = pins_[static_cast<size_t>(pin_index)];
		if (pin_rec.net_index < 0 || pin_rec.net_index >= static_cast<int>(nets_.size())) continue;
		auto &vec = self_pins_by_net[pin_rec.net_index];
		if (vec.empty()) unique_nets.push_back(pin_rec.net_index);
		vec.push_back(pin_rec.info.pin.empty() ? pin_rec.info.pin_number : pin_rec.info.pin);
	}

	std::sort(unique_nets.begin(), unique_nets.end(), [this](int a, int b) {
		return nets_[static_cast<size_t>(a)].info.name < nets_[static_cast<size_t>(b)].info.name;
	});

	int total_neighbors = 0;
	for (const int net_index : unique_nets) {
		const NetRecord &net_rec = nets_[static_cast<size_t>(net_index)];
		if (net_rec.info.name.empty()) continue;

		const int net_pins = static_cast<int>(net_rec.pin_indices.size());
		if (net_rec.info.is_ground || net_pins > net_pin_cap) {
			result.global_nets.push_back(net_rec.info.name);
			continue;
		}
		if (net_pins <= 1) continue; // NC / single-pin net

		NeighborNetInfo ninfo;
		ninfo.net       = net_rec.info.name;
		ninfo.pin_count = net_pins;
		ninfo.self_pins = self_pins_by_net[net_index];
		std::sort(ninfo.self_pins.begin(), ninfo.self_pins.end());
		ninfo.self_pins.erase(std::unique(ninfo.self_pins.begin(), ninfo.self_pins.end()), ninfo.self_pins.end());

		std::unordered_map<int, bool> seen_neighbor_part;
		for (const int other_pin_idx : net_rec.pin_indices) {
			if (total_neighbors >= neighbor_cap) break;
			const PinRecord &other_pin = pins_[static_cast<size_t>(other_pin_idx)];
			if (other_pin.part_index < 0 || other_pin.part_index == found_part_index) continue;
			if (seen_neighbor_part.count(other_pin.part_index)) continue;
			seen_neighbor_part[other_pin.part_index] = true;

			const PartRecord &other_part = parts_[static_cast<size_t>(other_pin.part_index)];
			if (other_part.info.component_type == "dummy" || other_part.info.refdes == "...") continue;
			if (LowerCase(other_part.info.refdes) == want) continue;

			NeighborPartInfo nb;
			nb.refdes     = other_part.info.refdes;
			nb.mfgcode    = other_part.info.mfgcode;
			nb.population = other_part.info.population;
			nb.pin        = other_pin.info.pin.empty() ? other_pin.info.pin_number : other_pin.info.pin;
			nb.pin_count  = other_part.info.pin_count;

			// For 2-pin passives/diodes/inductors/fuses (including boards with duplicated pin entries),
			// expose the opposite pin's net directly.
			if (other_part.pin_indices.size() >= 2 && other_part.pin_indices.size() <= 4) {
				std::unordered_set<std::string> unique_pins;
				int opp_net = -1;
				for (const int p2_idx : other_part.pin_indices) {
					const PinRecord &p2 = pins_[static_cast<size_t>(p2_idx)];
					const std::string p2_label = p2.info.pin.empty() ? p2.info.pin_number : p2.info.pin;
					unique_pins.insert(p2_label);
					if (p2_label != nb.pin && p2.net_index >= 0 && p2.net_index < static_cast<int>(nets_.size())) {
						opp_net = p2.net_index;
					}
				}
				if (unique_pins.size() == 2 && opp_net >= 0) {
					nb.other_net = nets_[static_cast<size_t>(opp_net)].info.name;
				}
			}

			ninfo.neighbors.push_back(std::move(nb));
			++total_neighbors;
		}
		if (!ninfo.neighbors.empty()) {
			result.small_nets.push_back(std::move(ninfo));
		}
	}

	return result;
}

bool McpBridge::RequestFocus(FocusKind kind, const std::string &target) {
	std::lock_guard<std::mutex> lock(mutex_);
	if (!has_snapshot_ || target.empty()) return false;
	const std::string want = LowerCase(target);
	if (kind == FocusKind::Part) {
		const auto pit = part_index_by_lower_refdes_.find(want);
		if (pit != part_index_by_lower_refdes_.end()) {
			pending_focus_.kind   = FocusKind::Part;
			pending_focus_.target = parts_[static_cast<size_t>(pit->second)].info.refdes;
			return true;
		}
		return false;
	}
	if (kind == FocusKind::Net) {
		const auto nit = net_index_by_lower_name_.find(want);
		if (nit != net_index_by_lower_name_.end()) {
			pending_focus_.kind   = FocusKind::Net;
			pending_focus_.target = nets_[static_cast<size_t>(nit->second)].info.name;
			return true;
		}
		return false;
	}
	return false;
}

bool McpBridge::ConsumeFocusRequest(FocusRequest &out) {
	std::lock_guard<std::mutex> lock(mutex_);
	if (pending_focus_.kind == FocusKind::None) return false;
	out = std::move(pending_focus_);
	pending_focus_ = FocusRequest{};
	return true;
}

McpBridge::SetHighlightsResult McpBridge::SetHighlights(const std::vector<HighlightItem> &parts,
                                                        const std::vector<HighlightItem> &nets) {
	std::lock_guard<std::mutex> lock(mutex_);
	SetHighlightsResult res;
	if (!has_snapshot_) return res;

	HighlightsState next;
	std::unordered_set<std::string> seen_parts;
	for (const auto &req : parts) {
		if (static_cast<int>(next.parts.size()) >= kMaxHighlightParts) {
			res.truncated = true;
			break;
		}
		const std::string want = LowerCase(req.name);
		if (want.empty() || !seen_parts.insert(want).second) continue;
		const auto pit = part_index_by_lower_refdes_.find(want);
		if (pit == part_index_by_lower_refdes_.end()) {
			res.not_found.push_back(req.name);
			continue;
		}
		const PartRecord *found = &parts_[static_cast<size_t>(pit->second)];
		HighlightItem item;
		item.name  = found->info.refdes;
		item.role  = req.role.empty() ? "target" : LowerCase(req.role);
		item.label = req.label;
		next.parts.push_back(std::move(item));
	}

	std::unordered_set<std::string> seen_nets;
	for (const auto &req : nets) {
		if (static_cast<int>(next.nets.size()) >= kMaxHighlightNets) {
			res.truncated = true;
			break;
		}
		const std::string want = LowerCase(req.name);
		if (want.empty() || !seen_nets.insert(want).second) continue;
		const auto nit = net_index_by_lower_name_.find(want);
		if (nit == net_index_by_lower_name_.end()) {
			res.not_found.push_back(req.name);
			continue;
		}
		const NetRecord *found = &nets_[static_cast<size_t>(nit->second)];
		HighlightItem item;
		item.name  = found->info.name;
		item.role  = req.role.empty() ? "signal" : LowerCase(req.role);
		item.label = req.label;
		next.nets.push_back(std::move(item));
	}

	res.applied_parts = static_cast<int>(next.parts.size());
	res.applied_nets  = static_cast<int>(next.nets.size());
	res.ok            = true;
	highlights_       = std::move(next);
	highlights_dirty_ = true;
	return res;
}

void McpBridge::ClearHighlights() {
	std::lock_guard<std::mutex> lock(mutex_);
	if (!highlights_.parts.empty() || !highlights_.nets.empty()) {
		highlights_.parts.clear();
		highlights_.nets.clear();
		highlights_dirty_ = true;
	}
}

McpBridge::HighlightsState McpBridge::GetHighlights() const {
	std::lock_guard<std::mutex> lock(mutex_);
	return highlights_;
}

bool McpBridge::ConsumeHighlightsDirty() {
	std::lock_guard<std::mutex> lock(mutex_);
	const bool d = highlights_dirty_;
	highlights_dirty_ = false;
	return d;
}

void McpBridge::UpdateLibrary(const BoardLibrary &library) {
	const uint64_t ver  = library.Version();
	const bool scanning = library.IsScanning();
	{
		std::lock_guard<std::mutex> lock(mutex_);
		if (library_version_ == ver && library_scanning_ == scanning) {
			return;
		}
	}

	std::vector<std::string> folders = library.Folders();
	std::vector<LibraryBoardInfo> boards;
	const auto &src_boards = library.Boards();
	boards.reserve(src_boards.size());
	for (const auto &b : src_boards) {
		LibraryBoardInfo info;
		info.path      = b.path;
		info.name      = b.name;
		info.folder    = b.folder;
		info.root      = b.root;
		info.format    = b.format;
		info.extension = b.extension;
		info.size      = static_cast<uint64_t>(b.size);
		info.missing   = b.missing;
		boards.push_back(std::move(info));
	}

	std::lock_guard<std::mutex> lock(mutex_);
	library_version_  = ver;
	library_scanning_ = scanning;
	library_folders_  = std::move(folders);
	library_boards_   = std::move(boards);
}

McpBridge::SearchLibraryResult McpBridge::SearchLibrary(const std::string &query,
                                                        const std::string &format_filter,
                                                        bool include_missing,
                                                        int offset,
                                                        int limit) const {
	std::lock_guard<std::mutex> lock(mutex_);

	SearchLibraryResult result;
	result.folders      = library_folders_;
	result.scanning     = library_scanning_;
	result.total_boards = static_cast<int>(library_boards_.size());
	result.limit        = ClampLimit(limit, 25, 100);

	std::vector<std::string> terms;
	{
		std::istringstream iss(LowerCase(query));
		std::string tok;
		while (iss >> tok) {
			terms.push_back(std::move(tok));
		}
	}
	const std::string fmt_want = LowerCase(format_filter);

	std::vector<const LibraryBoardInfo *> matched;
	matched.reserve(library_boards_.size());
	for (const auto &b : library_boards_) {
		if (!include_missing && b.missing) continue;
		if (!fmt_want.empty() && LowerCase(b.format) != fmt_want) continue;

		if (!terms.empty()) {
			const std::string hay = LowerCase(b.name + " " + b.folder + " " + b.root + " " + b.format + " " + b.extension);
			bool all_match = true;
			for (const auto &t : terms) {
				if (hay.find(t) == std::string::npos) {
					all_match = false;
					break;
				}
			}
			if (!all_match) continue;
		}
		matched.push_back(&b);
	}

	result.total_matches = static_cast<int>(matched.size());
	result.offset        = std::clamp(offset, 0, result.total_matches);
	const int remaining  = result.total_matches - result.offset;
	const int page_size  = std::min(result.limit, remaining);
	result.items.reserve(static_cast<size_t>(page_size));
	for (int i = 0; i < page_size; ++i) {
		result.items.push_back(*matched[static_cast<size_t>(result.offset + i)]);
	}
	result.has_more    = (result.offset + static_cast<int>(result.items.size())) < result.total_matches;
	result.next_offset = result.has_more ? result.offset + static_cast<int>(result.items.size()) : 0;
	return result;
}

bool McpBridge::HasPendingActions() const {
	std::lock_guard<std::mutex> lock(mutex_);
	return open_pending_ || pending_focus_.kind != FocusKind::None || highlights_dirty_;
}

McpBridge::OpenBoardResult McpBridge::RequestOpenBoard(const std::string &path, bool new_tab, int timeout_ms) {
	OpenBoardResult res;
	if (path.empty()) {
		res.error = "Missing required argument: path";
		return res;
	}

	std::unique_lock<std::mutex> lock(mutex_);

	// Only allow opening boards that exist in the configured library.
	std::string resolved_path;
	bool found_in_library = false;
	bool is_missing       = false;
	for (const auto &b : library_boards_) {
		if (BoardLibrary::PathsEqual(b.path, path)) {
			found_in_library = true;
			is_missing       = b.missing;
			resolved_path    = b.path;
			break;
		}
	}
	if (!found_in_library) {
		res.error = "Board not found in library. Use search_library to get valid board paths.";
		return res;
	}
	if (is_missing) {
		res.error = "Board file is marked missing in the library: " + resolved_path;
		return res;
	}
	if (open_pending_ || open_in_progress_) {
		res.error = "Another board open request is already in progress.";
		return res;
	}

	pending_open_.path    = resolved_path;
	pending_open_.new_tab = new_tab;
	open_pending_         = true;
	open_done_            = false;
	last_open_result_     = OpenBoardResult{};

	const bool completed = open_cv_.wait_for(lock, std::chrono::milliseconds(timeout_ms), [this] { return open_done_; });
	if (!completed) {
		open_pending_ = false;
		res.error = "Timed out waiting for viewer UI to load board (is the window minimized?).";
		return res;
	}
	return last_open_result_;
}

bool McpBridge::ConsumeOpenBoardRequest(OpenBoardRequest &out) {
	std::lock_guard<std::mutex> lock(mutex_);
	if (!open_pending_) return false;
	out               = std::move(pending_open_);
	pending_open_     = OpenBoardRequest{};
	open_pending_     = false;
	open_in_progress_ = true;
	return true;
}

void McpBridge::CompleteOpenBoardRequest(const OpenBoardResult &result) {
	{
		std::lock_guard<std::mutex> lock(mutex_);
		last_open_result_ = result;
		open_in_progress_ = false;
		open_done_        = true;
	}
	open_cv_.notify_all();
}