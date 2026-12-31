#include "McpTools.h"
#include "McpBridge.h"
#include "third_party/json.hpp"

#include <cctype>
#include <cmath>
#include <cstring>
#include <string>
#include <vector>
#include <exception>

using json = nlohmann::json;

namespace {

// Compact reference-designator knowledge base (IEEE 315 / ASME Y14.44 plus
// common ODM laptop/GPU and Apple dialects). Prefixes are hints, not proof:
// classic .brd files store only the part name and geometry, not electrical class.
struct RefdesEntry {
	const char *prefix;
	const char *class_id;
	const char *label;
	const char *note;
	bool power_section;
	bool ambiguous;
};

const RefdesEntry kRefdesTable[] = {
	// Core single-letter classes and common variants.
	{"A", "assembly", "separable assembly/module", "IEEE 315 A = separable assembly; not usually a discrete component.", false, false},
	{"ANT", "antenna", "antenna", "", false, false},
	{"AR", "amplifier", "amplifier/repeater", "", false, false},
	{"AT", "attenuator", "attenuator/isolator", "", false, false},
	{"B", "battery", "battery", "Modern boards use B/BT/BAT; IEEE 315 B also covers blower/motor.", false, true},
	{"BAT", "battery", "battery", "", false, false},
	{"BR", "diode", "bridge rectifier", "Four diodes in one package; often simplified to D.", false, false},
	{"BT", "battery", "battery", "", false, false},
	{"BZ", "speaker_buzzer", "buzzer", "", false, false},
	{"C", "capacitor", "capacitor", "", false, false},
	{"CB", "circuit_breaker", "circuit breaker", "", false, false},
	{"CN", "connector", "connector", "Most modern boards use CN for connector; IEEE 315 CN = capacitor network.", false, true},
	{"CON", "connector", "connector", "", false, false},
	{"CR", "diode", "diode/rectifier (legacy)", "Older IEEE/HP/Tektronix prefix for diodes/rectifiers; modern boards usually use D.", false, false},
	{"D", "diode", "diode (all types)", "Includes rectifier, Schottky, zener, TVS, LED, photodiode and thyristor; CR is an older prefix.", false, false},
	{"DL", "delay_line", "delay line", "", false, false},
	{"DS", "display", "display/lamp/indicator", "IEEE 315 signal/display light or indicator; often LED on modern boards.", false, false},
	{"DZ", "zener_tvs", "zener/TVS diode", "Common in Apple/iPhone schematics for zener or ESD/TVS diodes.", false, false},
	{"E", "ferrite_bead", "ferrite bead/EMI or misc electrical", "IEEE 315 E covers ferrite bead rings, antenna, terminals and misc electrical parts; some boards use E for EMI beads.", false, true},
	{"EC", "capacitor", "electrolytic capacitor", "Non-standard prefix used on some boards.", false, false},
	{"F", "fuse", "fuse", "", false, false},
	{"FB", "ferrite_bead", "ferrite bead", "Sometimes classified or labelled as L (inductor).", false, false},
	{"FD", "fiducial", "fiducial mark", "Optical placement mark; not an electrical component.", false, false},
	{"FID", "fiducial", "fiducial mark", "Optical placement mark; not an electrical component.", false, false},
	{"FL", "filter", "filter/EMI filter/ferrite bead", "Very common in Apple schematics for EMI filters/beads.", false, false},
	{"G", "oscillator", "generator/oscillator", "", false, false},
	{"H", "mounting_hole", "hardware/mounting hole", "", false, false},
	{"IC", "ic", "integrated circuit (IC)", "Older/Japanese schematics use IC; modern CAD usually uses U.", false, false},
	{"J", "connector", "jack/connector (fixed part)", "Usually any board-side connector/jack/socket in practice.", false, false},
	{"JP", "jumper", "jumper/link", "", false, false},
	{"JW", "jumper", "wire link/jumper", "", false, false},
	{"K", "relay", "relay/contactor", "", false, false},
	{"L", "inductor", "inductor/coil/choke/ferrite", "May include ferrite beads if the board does not use FB.", false, false},
	{"LD", "led", "LED", "", false, false},
	{"LED", "led", "LED", "", false, false},
	{"LS", "speaker_buzzer", "loudspeaker/buzzer", "", false, false},
	{"M", "motor", "motor/fan", "IEEE 315 M = motor/blower; old Commodore boards used M for RF modulator.", false, false},
	{"MC", "capacitor", "alternate/co-lay capacitor", "M-prefix co-lay/alternate footprint capacitor.", false, false},
	{"MD", "diode", "diode/ESD array", "M-prefix diode or ESD protection array.", false, false},
	{"MH", "mounting_hole", "mounting hole", "", false, false},
	{"MIC", "microphone", "microphone", "", false, false},
	{"MJ", "connector", "connector/jack", "M-prefix connector/power jack.", false, false},
	{"MK", "microphone", "microphone", "", false, false},
	{"ML", "inductor", "alternate/co-lay inductor", "M-prefix co-lay/alternate footprint inductor.", false, false},
	{"MOV", "varistor", "metal-oxide varistor", "", false, false},
	{"MP", "mechanical", "mechanical part", "Screws, standoffs, fasteners, etc.", false, false},
	{"MR", "resistor", "alternate/co-lay resistor", "M-prefix co-lay/alternate footprint resistor.", false, false},
	{"MT", "mounting_hole", "mounting hole/hardware", "Mechanical mounting hole (MT/MTG).", false, false},
	{"MTG", "mounting_hole", "mounting hole", "Mechanical mounting hole.", false, false},
	{"MU", "ic", "alternate/co-lay IC", "M-prefix co-lay/alternate footprint IC.", false, false},
	{"OP", "opto_isolator", "opto-isolator/op-amp", "Often simplified to U in modern CAD.", false, true},
	{"OSC", "oscillator", "oscillator", "", false, false},
	{"P", "connector", "plug connector", "IEEE 315 P = movable plug; in ODM laptop/GPU schematics a leading P before a class letter marks the power section (PU/PQ/PL/PC/PR/PD/PF/PJ).", false, false},
	{"PAD", "test_point", "test pad", "Informal prefix for a test pad/point.", false, false},
	{"PC", "power_capacitor", "power-section capacitor", "ODM P-prefix convention (not IEEE 315): bulk/decoupling capacitor in a power rail.", true, false},
	{"PD", "power_diode", "power-section diode/TVS", "ODM P-prefix = power diode/TVS; IEEE PD = photodiode.", true, true},
	{"PF", "power_fuse", "power-section fuse", "ODM P-prefix convention.", true, false},
	{"PGC", "power_capacitor", "power-section GFX capacitor", "Compound power-domain prefix (P + GFX + C).", true, false},
	{"PGL", "power_inductor", "power-section GFX inductor", "Compound power-domain prefix (P + GFX + L).", true, false},
	{"PGR", "power_resistor", "power-section GFX resistor", "Compound power-domain prefix (P + GFX + R).", true, false},
	{"PH", "opto_isolator", "optocoupler", "Sony/consumer schematics use PH for optocouplers.", false, false},
	{"PJ", "power_jumper", "power-section jumper/connector", "ODM P-prefix: jumper/connector or solder pads/0-ohm link in the power section.", true, true},
	{"PL", "power_inductor", "power-section inductor", "ODM P-prefix convention: high-current VRM/buck output coil.", true, false},
	{"PMC", "power_capacitor", "power-section memory capacitor", "Compound power-domain prefix (P + Memory + C).", true, false},
	{"PML", "power_inductor", "power-section memory inductor", "Compound power-domain prefix (P + Memory + L).", true, false},
	{"PMR", "power_resistor", "power-section memory resistor", "Compound power-domain prefix (P + Memory + R).", true, false},
	{"PR", "power_resistor", "power-section resistor", "ODM P-prefix convention: current-sense shunt, feedback divider or gate resistor.", true, false},
	{"PQ", "power_transistor", "power-section transistor/MOSFET", "ODM P-prefix convention (not IEEE 315): high-current MOSFET/transistor in a DC-DC or load-switch stage.", true, false},
	{"PS", "power_supply", "power supply assembly", "Complete power-supply module/assembly.", false, false},
	{"PSC", "power_capacitor", "power-section SoC capacitor", "Compound power-domain prefix (P + SoC + C).", true, false},
	{"PSL", "power_inductor", "power-section SoC inductor", "Compound power-domain prefix (P + SoC + L).", true, false},
	{"PSR", "power_resistor", "power-section SoC resistor", "Compound power-domain prefix (P + SoC + R).", true, false},
	{"PTC", "thermistor", "PTC thermistor/resettable fuse", "Common protection part; verify with footprint and nets.", false, true},
	{"PU", "power_ic", "power-section IC", "ODM P-prefix convention (not IEEE 315): VRM controller, buck regulator, DrMOS/power stage, charger or eFuse.", true, false},
	{"Q", "transistor", "transistor/MOSFET/IGBT/SCR", "All types of transistors and 3-terminal semiconductor switches.", false, false},
	{"R", "resistor", "resistor", "Includes 0-ohm links/shunts; networks may use RN/RP/RA/RB.", false, false},
	{"RA", "resistor_network", "resistor network/array", "", false, false},
	{"RB", "resistor_network", "resistor network/array", "", false, false},
	{"RLA", "relay", "relay/contactor", "", false, false},
	{"RN", "resistor_network", "resistor network/array", "", false, false},
	{"RP", "resistor_network", "resistor network/array", "Sometimes called resistor pack.", false, false},
	{"RT", "thermistor", "thermistor", "IEEE 315 standard for thermistor/temperature-sensing resistor.", false, false},
	{"RV", "varistor", "varistor/variable resistor", "", false, false},
	{"RY", "relay", "relay/contactor", "", false, false},
	{"S", "switch", "switch/button", "", false, false},
	{"SER", "resistor", "resistor (ASUS Aura/aux block)", "ASUS secondary-block resistor prefix (not a switch).", false, false},
	{"SET", "test_point", "test point (ASUS Aura/aux block)", "ASUS secondary-block test point prefix (not a switch).", false, false},
	{"SEU", "ic", "IC/MCU (ASUS Aura/aux block)", "ASUS secondary-block IC/MCU prefix (not a switch).", false, false},
	{"SJ", "jumper", "solder jumper pads", "", false, false},
	{"SLED", "led", "status LED", "Status/alert LED (e.g. PCIe power issue LED; not a switch).", false, false},
	{"SPK", "speaker_buzzer", "speaker", "", false, false},
	{"SQ", "transistor", "transistor/MOSFET (aux/status block)", "Secondary-block transistor/MOSFET prefix (not a switch).", false, false},
	{"SW", "switch", "switch/button", "Very common non-standard form of S.", false, false},
	{"T", "transformer", "transformer", "IEEE 315 = transformer; some old/regional boards use T for transistor or test point.", false, true},
	{"TC", "thermocouple", "thermocouple", "", false, false},
	{"TH", "thermistor", "thermistor", "Common non-standard form of RT.", false, false},
	{"TP", "test_point", "test point", "Very common maintenance/test prefix; IEEE 315 notes TP is not a class letter but is widely used.", false, false},
	{"TR", "transformer", "transformer/transducer/transmitter", "Usually transformer in older drawings; can also be transmitter/transducer.", false, true},
	{"TUN", "tuner", "tuner", "", false, false},
	{"TVS", "zener_tvs", "TVS diode", "Descriptive prefix seen on some boards; often D/ZD/DZ instead.", false, false},
	{"TZ", "zener_tvs", "Transzorb/TVS diode", "", false, false},
	{"U", "ic", "integrated circuit (IC)", "IEEE 315 U = inseparable assembly/IC package; PU = power-section IC in ODM schematics.", false, false},
	{"V", "vacuum_tube", "vacuum tube", "Rare on modern PCBs.", false, false},
	{"VR", "voltage_regulator", "voltage regulator or variable resistor", "IEEE 315 VR = voltage regulator (non-tube) or breakdown diode; modern boards also use VR for trimmers/pots (often RV/R).", false, true},
	{"W", "wire", "wire/cable", "", false, false},
	{"X", "crystal", "crystal/resonator or socket", "Asian boards commonly use X/XTAL for crystals; IEEE 315 X = socket/holder (XU/XF/XDS...). SPICE X = subcircuit.", false, true},
	{"XMER", "transformer", "transformer", "", false, false},
	{"XTAL", "crystal", "crystal/resonator", "", false, false},
	{"XW", "wire_link", "wire link/short", "Common in Apple/iPhone schematics for a wire bridge/short.", false, false},
	{"Y", "crystal", "crystal/resonator/oscillator", "IEEE 315 standard for piezoelectric crystal/oscillator.", false, false},
	{"Z", "zener_tvs", "zener diode (or general network)", "KiCad uses Z for zener; IEEE 315 Z = general network; common zener prefixes are ZD/DZ.", false, true},
	{"ZD", "zener_tvs", "zener/TVS diode", "", false, false},
};

struct RefdesHint {
	std::string prefix;
	std::string class_id;
	std::string label;
	std::string note;
	bool known         = false;
	bool power_section = false;
	bool ambiguous     = false;
};

std::string RefdesPrefix(const std::string &refdes) {
	std::string prefix;
	for (char c : refdes) {
		const unsigned char uc = static_cast<unsigned char>(c);
		if (!std::isalpha(uc)) break;
		prefix.push_back(static_cast<char>(std::toupper(uc)));
		if (prefix.size() >= 5) break;
	}
	return prefix;
}

RefdesHint DescribeRefdes(const std::string &refdes) {
	RefdesHint hint;
	hint.prefix = RefdesPrefix(refdes);
	if (hint.prefix.empty()) {
		hint.class_id = "unknown";
		hint.label    = "unclassified reference designator";
		hint.note     = "No leading letter prefix; verify with package, pin count and nets.";
		return hint;
	}

	const RefdesEntry *best = nullptr;
	size_t best_len = 0;
	for (const auto &entry : kRefdesTable) {
		const size_t len = std::strlen(entry.prefix);
		if (len < best_len || len > hint.prefix.size()) continue;
		if (hint.prefix.compare(0, len, entry.prefix) == 0) {
			best     = &entry;
			best_len = len;
		}
	}
	if (best) {
		hint.known         = true;
		hint.class_id      = best->class_id;
		hint.label         = best->label;
		hint.note          = best->note;
		hint.power_section = best->power_section;
		hint.ambiguous     = best->ambiguous;
	} else {
		hint.class_id = "unknown";
		hint.label    = "unclassified reference designator";
		hint.note     = "Unrecognized prefix; verify with package, pin count and nets.";
	}
	return hint;
}

json refdes_hint_json(const std::string &refdes) {
	const RefdesHint hint = DescribeRefdes(refdes);
	json out = json{
		{"prefix", hint.prefix},
		{"class", hint.class_id},
		{"label", hint.label},
	};
	if (!hint.known) out["unknown"] = true;
	if (hint.power_section) out["power_section"] = true;
	if (hint.ambiguous) out["ambiguous"] = true;
	if (!hint.note.empty()) out["note"] = hint.note;
	return out;
}

std::string get_str(const json &j, const char *key) {
	auto it = j.find(key);
	if (it == j.end() || !it->is_string()) return std::string();
	return it->get<std::string>();
}

int get_int(const json &j, const char *key, int def) {
	auto it = j.find(key);
	if (it == j.end() || !it->is_number_integer()) return def;
	return it->get<int>();
}

json position_json(float x, float y) {
	json pos = json::array();
	pos.push_back(x);
	pos.push_back(y);
	return pos;
}

json part_brief(const McpPartInfo &p) {
	return json{
		{"refdes", p.refdes},
		{"refdes_class", DescribeRefdes(p.refdes).class_id},
		{"mfgcode", p.mfgcode},
		{"population", p.population},
		{"has_alternates", p.has_alternates},
		{"pin_count", p.pin_count},
		{"mount_type", p.mount_type},
		{"component_type", p.component_type},
		{"side", p.side},
	};
}

json net_brief(const McpNetInfo &n) {
	return json{
		{"name", n.name},
		{"number", n.number},
		{"is_ground", n.is_ground},
		{"pin_count", n.pin_count},
	};
}

json pin_selected_json(const McpPinInfo &pin) {
	return json{
		{"part", pin.part},
		{"part_refdes_class", DescribeRefdes(pin.part).class_id},
		{"pin", pin.pin},
		{"pin_number", pin.pin_number},
		{"net", pin.net},
		{"pin_type", pin.type},
		{"side", pin.side},
		{"mount_type", pin.mount_type},
		{"mfgcode", pin.mfgcode},
		{"population", pin.population},
		{"position_mm", position_json(pin.x_mm, pin.y_mm)},
	};
}

// Selection block shared by get_context and get_selection outputs.
void fill_selection(json &out, const McpLiveState &live) {
	if (live.has_selection) {
		out["selected_pin"] = pin_selected_json(live.selected_pin);
	} else {
		out["selected_pin"] = nullptr;
	}
	out["selected_net_pin_count"] = live.selected_net_pin_count;

	out["highlighted_parts_count"] = live.highlighted_parts_count;
	json highlighted_parts = json::array();
	for (const auto &part : live.highlighted_parts) {
		highlighted_parts.push_back(part_brief(part));
	}
	out["highlighted_parts"] = std::move(highlighted_parts);

	out["highlighted_pins_count"] = live.highlighted_pins_count;
	json highlighted_pins = json::array();
	for (const auto &pin : live.highlighted_pins) {
		highlighted_pins.push_back(json{
			{"part", pin.part},
			{"pin", pin.pin},
			{"net", pin.net},
		});
	}
	out["highlighted_pins"] = std::move(highlighted_pins);

	json search_terms = json::array();
	for (const auto &term : live.search_terms) {
		search_terms.push_back(term);
	}
	out["search_terms"] = std::move(search_terms);
}

json empty_object_schema() {
	return json{
		{"type", "object"},
		{"properties", json::object()},
	};
}

json integer_schema(int min_value, int max_value, int default_value) {
	json schema = json::object();
	schema["type"]    = "integer";
	schema["minimum"] = min_value;
	if (max_value > 0) {
		schema["maximum"] = max_value;
	}
	schema["default"] = default_value;
	return schema;
}

} // namespace

const char *McpServerInstructions() {
	return "OpenBoardView MCP bridge (read-only) for the running viewer. The user is inspecting a PCB boardview schematic/layout. Never request or assume the whole board. Call get_context first to see the loaded board and current selection. For focused questions use search_parts, get_part (paginated pinout), get_pin, search_nets, get_net and get_annotations. For datasheets, pin functions, expected voltages or behavior, use your own web search first and then contrast with the local pin/net connections returned by these tools. Keep every call small and targeted. "
	       "REFERENCE-DESIGNATOR CRITERIA: leading letters follow IEEE 315/ASME Y14.44 plus vendor dialects; treat refdes_hint/refdes_class in outputs as strong clues, never as proof. Core: R resistor; C capacitor; L inductor/coil/choke/ferrite; FB ferrite bead; FL filter/EMI bead; U or IC integrated circuit; Q transistor/MOSFET/IGBT/SCR; D diode (LED/zener/TVS/Schottky/rectifier); CR legacy diode/rectifier; ZD/DZ/Z/TVS zener or TVS; Y/X/XTAL/OSC crystal or oscillator; J/P/CN/CON connector; JP/JW jumper; XW wire link/short; RN/RP/RA/RB resistor network; RT/TH/PTC thermistor or resettable fuse; RV/MOV varistor; VR voltage regulator or variable resistor; F fuse; SW/S switch; K/RY relay; T transformer; TP/PAD test point; FD/FID fiducial; H/MH mounting hole; BT/BAT/B battery; LED LED; LS/SPK/BZ speaker/buzzer. "
	       "ODM laptop/GPU power-section P+letter prefix: PU power IC (VRM controller/buck/DrMOS/charger/eFuse); PQ power MOSFET/transistor; PL power inductor; PC power capacitor; PR power resistor; PD power diode/TVS; PF fuse; PJ jumper/connector pads. Apple/iPhone schematics also use FL filter, DZ zener/TVS and XW wire short; PP... is a power net name, not a component. "
	       "Ambiguities to check: CN (usually connector on modern boards, IEEE 315 capacitor network); X (crystal vs socket); T (transformer vs transistor/test point); VR; PD (power diode vs photodiode); PJ; PTC. Classic .brd stores only part name and geometry, not electrical class, so verify hints with pin_count, mount_type/package and net connectivity: 2 pins across rail-GND = decoupling capacitor or TVS; 2 pins in series with a rail = inductor/ferrite or shunt resistor; 3 pins with gate/drain/source nets = MOSFET; multi-pin with rails/control signals = IC; VRM phase nets (PWM/PHASE/VCC_DRV/BOOT) = power stage.";
}

const char *McpToolsListJson() {
	static const std::string cached = [] {
		json tools = json::array();

		json get_context = json{
			{"name", "get_context"},
			{"description", "Compact snapshot of the loaded board and current viewer state: board path/size/counts, active side/rotation/tabs, selected pin (part, part_refdes_class, pin, net, type, position_mm), highlighted parts (with refdes_class)/pins, active search terms and annotations count. Call this first; it never dumps the whole board."},
			{"inputSchema", empty_object_schema()},
		};
		tools.push_back(std::move(get_context));

		json get_selection = json{
			{"name", "get_selection"},
			{"description", "Current viewer selection only: loaded board path, selected pin (with part_refdes_class), highlighted parts (with refdes_class)/pins and active search terms."},
			{"inputSchema", empty_object_schema()},
		};
		tools.push_back(std::move(get_selection));

		json search_parts_schema = json{
			{"type", "object"},
			{"properties", json{
				{"query", json{{"type", "string"}}},
				{"limit", integer_schema(1, 50, 15)},
			}},
			{"required", json::array({"query"})},
		};
		json search_parts = json{
			{"name", "search_parts"},
			{"description", "Search components by refdes or mfgcode (case-insensitive substring; includes resolved GenCAD part descriptions). Returns at most limit matches plus total match count; each result includes refdes_class inferred from the reference-designator prefix and population (unknown/assembled/no_assembled)."},
			{"inputSchema", std::move(search_parts_schema)},
		};
		tools.push_back(std::move(search_parts));

		json search_nets_schema = json{
			{"type", "object"},
			{"properties", json{
				{"query", json{{"type", "string"}}},
				{"limit", integer_schema(1, 50, 15)},
			}},
			{"required", json::array({"query"})},
		};
		json search_nets = json{
			{"name", "search_nets"},
			{"description", "Search nets by name (case-insensitive substring). Returns at most limit matches plus total match count."},
			{"inputSchema", std::move(search_nets_schema)},
		};
		tools.push_back(std::move(search_nets));

		json get_part_schema = json{
			{"type", "object"},
			{"properties", json{
				{"refdes", json{{"type", "string"}}},
				{"pin_offset", integer_schema(0, -1, 0)},
				{"pin_limit", integer_schema(1, 200, 60)},
			}},
			{"required", json::array({"refdes"})},
		};
		json get_part = json{
			{"name", "get_part"},
			{"description", "Get one component's metadata (including resolved mfgcode, population: unknown/assembled/no_assembled, position_mm, bbox_mm, and alternates: geometrically overlapping parts with shared nets, classified as alternate_footprint/alternate_unpopulated/alternate_candidate/overlap_candidate/same_side_overlap) and a paginated page of its pins (pin name/number, net, pin type). Includes refdes_hint (inferred class, power-section flag, ambiguity and caveat from the reference-designator prefix). Use pin_offset and pin_limit to page large pinouts; never loads the entire board."},
			{"inputSchema", std::move(get_part_schema)},
		};
		tools.push_back(std::move(get_part));

		json get_net_schema = json{
			{"type", "object"},
			{"properties", json{
				{"name", json{{"type", "string"}}},
				{"offset", integer_schema(0, -1, 0)},
				{"limit", integer_schema(1, 200, 60)},
			}},
			{"required", json::array({"name"})},
		};
		json get_net = json{
			{"name", "get_net"},
			{"description", "Get one net and a paginated page of connected pins (part, pin, pin number, type). Use offset/limit for large nets such as GND."},
			{"inputSchema", std::move(get_net_schema)},
		};
		tools.push_back(std::move(get_net));

		json get_pin_schema = json{
			{"type", "object"},
			{"properties", json{
				{"refdes", json{{"type", "string"}}},
				{"pin", json{{"type", "string"}}},
			}},
			{"required", json::array({"refdes", "pin"})},
		};
		json get_pin = json{
			{"name", "get_pin"},
			{"description", "Get one pin of a component (matched by pin name or pin number), its net, pin type, position in mm, part mfgcode/population/mount type, part_refdes_hint (inferred class/caveat), and a small sample of other pins on the same net."},
			{"inputSchema", std::move(get_pin_schema)},
		};
		tools.push_back(std::move(get_pin));

		json get_annotations_schema = json{
			{"type", "object"},
			{"properties", json{
				{"part", json{{"type", "string"}}},
				{"net", json{{"type", "string"}}},
				{"limit", integer_schema(1, 100, 20)},
			}},
		};
		json get_annotations = json{
			{"name", "get_annotations"},
			{"description", "Get user annotations stored for the active board, optionally filtered by part refdes or net name substring."},
			{"inputSchema", std::move(get_annotations_schema)},
		};
		tools.push_back(std::move(get_annotations));

		json get_part_neighborhood_schema = json{
			{"type", "object"},
			{"properties", json{
				{"refdes", json{{"type", "string"}}},
				{"max_net_pins", integer_schema(2, 50, 15)},
				{"max_neighbors", integer_schema(1, 80, 30)},
			}},
			{"required", json::array({"refdes"})},
		};
		tools.push_back(json{
			{"name", "get_part_neighborhood"},
			{"description", "One-shot compact topology of a component: metadata, alternates, global nets (GND or >max_net_pins), and for each small net its connected neighbor parts (refdes, refdes_class, mfgcode, population, pin, and for 2-pin passives/inductors/diodes the opposite pin's net as other_net). Ideal for identifying a component's role in 1 call."},
			{"inputSchema", std::move(get_part_neighborhood_schema)},
		});

		json get_parts_batch_schema = json{
			{"type", "object"},
			{"properties", json{
				{"refdes_list", json{{"type", "array"}, {"items", json{{"type", "string"}}}}},
				{"pin_limit", integer_schema(0, 60, 15)},
			}},
			{"required", json::array({"refdes_list"})},
		};
		tools.push_back(json{
			{"name", "get_parts_batch"},
			{"description", "Batch lookup of up to 10 components by refdes in a single call, returning metadata, refdes_class, nets list, alternates, and up to pin_limit pins per part."},
			{"inputSchema", std::move(get_parts_batch_schema)},
		});

		json get_nets_batch_schema = json{
			{"type", "object"},
			{"properties", json{
				{"names", json{{"type", "array"}, {"items", json{{"type", "string"}}}}},
				{"limit", integer_schema(1, 60, 20)},
			}},
			{"required", json::array({"names"})},
		};
		tools.push_back(json{
			{"name", "get_nets_batch"},
			{"description", "Batch lookup of up to 10 nets by name in a single call, returning metadata and up to limit connected pins per net."},
			{"inputSchema", std::move(get_nets_batch_schema)},
		});

		json focus_part_schema = json{
			{"type", "object"},
			{"properties", json{
				{"refdes", json{{"type", "string"}}},
			}},
			{"required", json::array({"refdes"})},
		};
		tools.push_back(json{
			{"name", "focus_part"},
			{"description", "Highlight/select a component in the running OpenBoardView viewer UI (visual navigation only; does not modify board files or annotations)."},
			{"inputSchema", std::move(focus_part_schema)},
		});

		json focus_net_schema = json{
			{"type", "object"},
			{"properties", json{
				{"name", json{{"type", "string"}}},
			}},
			{"required", json::array({"name"})},
		};
		tools.push_back(json{
			{"name", "focus_net"},
			{"description", "Highlight a net in the running OpenBoardView viewer UI (visual navigation only; does not modify board files or annotations)."},
			{"inputSchema", std::move(focus_net_schema)},
		});

		json highlight_elements_schema = json{
			{"type", "object"},
			{"properties", json{
				{"parts", json{
					{"type", "array"},
					{"items", json{
						{"type", "object"},
						{"properties", json{
							{"refdes", json{{"type", "string"}}},
							{"role", json{{"type", "string"}, {"enum", json::array({"target", "power", "control", "signal", "fault", "info"})}}},
							{"label", json{{"type", "string"}}},
						}},
						{"required", json::array({"refdes"})},
					}},
				}},
				{"nets", json{
					{"type", "array"},
					{"items", json{
						{"type", "object"},
						{"properties", json{
							{"name", json{{"type", "string"}}},
							{"role", json{{"type", "string"}, {"enum", json::array({"target", "power", "control", "signal", "fault", "info"})}}},
							{"label", json{{"type", "string"}}},
						}},
						{"required", json::array({"name"})},
					}},
				}},
				{"focus_first", json{{"type", "boolean"}, {"default", false}}},
			}},
		};
		tools.push_back(json{
			{"name", "highlight_elements"},
			{"description", "Highlight up to 6 components and 4 nets simultaneously in the OpenBoardView viewer using an AI-only color overlay distinct from the user's selection (target=cyan, power=amber, control=magenta, signal=lime, fault=coral, info=lavender). Replaces any previous AI highlight set to keep the view clean."},
			{"inputSchema", std::move(highlight_elements_schema)},
		});

		tools.push_back(json{
			{"name", "clear_highlights"},
			{"description", "Clear all AI highlight overlays from the OpenBoardView viewer (does not affect the user's own selection)."},
			{"inputSchema", empty_object_schema()},
		});

		json search_library_schema = json{
			{"type", "object"},
			{"properties", json{
				{"query", json{{"type", "string"}, {"default", ""}}},
				{"format", json{{"type", "string"}}},
				{"include_missing", json{{"type", "boolean"}, {"default", false}}},
				{"offset", integer_schema(0, -1, 0)},
				{"limit", integer_schema(1, 100, 25)},
			}},
		};
		tools.push_back(json{
			{"name", "search_library"},
			{"description", "Search or browse boards in the user's configured OpenBoardView library. Supports whitespace-separated case-insensitive terms (matching name, folder, root, format or extension), optional format filter, and pagination."},
			{"inputSchema", std::move(search_library_schema)},
		});

		json open_library_board_schema = json{
			{"type", "object"},
			{"properties", json{
				{"path", json{{"type", "string"}}},
				{"new_tab", json{{"type", "boolean"}, {"default", false}}},
			}},
			{"required", json::array({"path"})},
		};
		tools.push_back(json{
			{"name", "open_library_board"},
			{"description", "Open a board from the user's configured library in the running OpenBoardView viewer (replaces the active tab unless new_tab is true or the active tab is locked). Only paths returned by search_library are allowed."},
			{"inputSchema", std::move(open_library_board_schema)},
		});

		return tools.dump();
	}();
	return cached.c_str();
}

McpToolResult McpCallTool(const std::string &name, const std::string &arguments_json, McpBridge &bridge) {
	try {
		json args = json::parse(arguments_json, nullptr, false);
		if (args.is_discarded() || !args.is_object()) {
			args = json::object();
		}

		if (name == "get_context") {
			const auto board = bridge.GetBoardInfo();
			const auto live  = bridge.GetLiveState();

			json board_json = json::object();
			board_json["loaded"] = board.loaded;
			board_json["path"]   = board.path;
			if (board.loaded) {
				board_json["parts"]        = board.parts;
				board_json["pins"]         = board.pins;
				board_json["nets"]         = board.nets;
				board_json["size_mm"]      = position_json(board.width_mm, board.height_mm);
				board_json["active_side"]  = live.active_side == 1 ? "bottom" : "top";
				board_json["rotation"]     = live.rotation;
				board_json["tabs"]         = live.tab_count;
				board_json["active_tab"]   = live.active_tab;
				board_json["compare_mode"] = live.compare_mode;
			}

			json out = json::object();
			out["board"] = std::move(board_json);

			json selection = json::object();
			fill_selection(selection, live);
			out["selection"] = std::move(selection);

			out["annotations_count"] = static_cast<int>(live.annotations.size());
			return {false, out.dump()};
		}

		if (name == "get_selection") {
			const auto live = bridge.GetLiveState();

			json out = json::object();
			out["board_loaded"] = live.board_loaded;
			out["board_path"]   = live.board_path;
			fill_selection(out, live);
			return {false, out.dump()};
		}

		if (name == "search_parts") {
			const std::string query = get_str(args, "query");
			if (query.empty()) {
				return {true, "Missing required argument: query"};
			}
			const int limit = get_int(args, "limit", 15);

			const auto res = bridge.SearchParts(query, limit);
			json results = json::array();
			for (const auto &part : res.items) {
				results.push_back(part_brief(part));
			}

			json out = json::object();
			out["query"]   = query;
			out["total"]   = res.total;
			out["count"]   = static_cast<int>(res.items.size());
			out["results"] = std::move(results);
			return {false, out.dump()};
		}

		if (name == "search_nets") {
			const std::string query = get_str(args, "query");
			if (query.empty()) {
				return {true, "Missing required argument: query"};
			}
			const int limit = get_int(args, "limit", 15);

			const auto res = bridge.SearchNets(query, limit);
			json results = json::array();
			for (const auto &net : res.items) {
				results.push_back(net_brief(net));
			}

			json out = json::object();
			out["query"]   = query;
			out["total"]   = res.total;
			out["count"]   = static_cast<int>(res.items.size());
			out["results"] = std::move(results);
			return {false, out.dump()};
		}

		if (name == "get_part") {
			const std::string refdes = get_str(args, "refdes");
			if (refdes.empty()) {
				return {true, "Missing required argument: refdes"};
			}
			const int pin_offset = get_int(args, "pin_offset", 0);
			const int pin_limit  = get_int(args, "pin_limit", 60);

			const auto res = bridge.GetPart(refdes, pin_offset, pin_limit);
			if (!res.found) {
				return {true, "Part not found: " + refdes + ". Use search_parts to find component names."};
			}

			json pins = json::array();
			for (const auto &pin : res.pins) {
				pins.push_back(json{
					{"pin", pin.pin},
					{"number", pin.pin_number},
					{"net", pin.net},
					{"type", pin.type},
				});
			}

			json out = json::object();
			out["found"]          = true;
			out["refdes"]         = res.part.refdes;
			out["mfgcode"]        = res.part.mfgcode;
			out["population"]     = res.part.population;
			out["mount_type"]     = res.part.mount_type;
			out["component_type"] = res.part.component_type;
			out["refdes_hint"]    = refdes_hint_json(res.part.refdes);
			out["side"]           = res.part.side;
			out["position_mm"]    = position_json(res.part.x_mm, res.part.y_mm);
			json bbox = json::array();
			if (res.part.has_bbox) {
				bbox.push_back(res.part.bbox_min_x_mm);
				bbox.push_back(res.part.bbox_min_y_mm);
				bbox.push_back(res.part.bbox_max_x_mm);
				bbox.push_back(res.part.bbox_max_y_mm);
			}
			out["bbox_mm"]        = std::move(bbox);
			json alternates = json::array();
			for (const auto &alt : res.alternates) {
				alternates.push_back(json{
					{"refdes", alt.refdes},
					{"side", alt.side},
					{"population", alt.population},
					{"mfgcode", alt.mfgcode},
					{"overlap", alt.overlap},
					{"shared_nets", alt.shared_nets},
					{"relation", alt.relation},
				});
			}
			out["alternates"]     = std::move(alternates);
			out["pin_count"]      = res.part.pin_count;
			out["pin_offset"]     = res.pin_offset;
			out["pin_limit"]      = pin_limit;
			out["returned"]       = static_cast<int>(res.pins.size());
			out["has_more"]       = res.has_more;
			out["next_offset"]    = res.next_offset;
			out["pins"]           = std::move(pins);
			json nets = json::array();
			for (const auto &net_name : res.nets) {
				nets.push_back(net_name);
			}
			out["nets"] = std::move(nets);
			return {false, out.dump()};
		}

		if (name == "get_net") {
			const std::string net_name = get_str(args, "name");
			if (net_name.empty()) {
				return {true, "Missing required argument: name"};
			}
			const int offset = get_int(args, "offset", 0);
			const int limit  = get_int(args, "limit", 60);

			const auto res = bridge.GetNet(net_name, offset, limit);
			if (!res.found) {
				return {true, "Net not found: " + net_name + ". Use search_nets to find net names."};
			}

			json pins = json::array();
			for (const auto &pin : res.pins) {
				pins.push_back(json{
					{"part", pin.part},
					{"pin", pin.pin},
					{"number", pin.pin_number},
					{"type", pin.type},
				});
			}

			json out = json::object();
			out["found"]      = true;
			out["name"]       = res.net.name;
			out["number"]     = res.net.number;
			out["is_ground"]  = res.net.is_ground;
			out["pin_count"]  = res.net.pin_count;
			out["offset"]     = res.offset;
			out["limit"]      = limit;
			out["returned"]   = static_cast<int>(res.pins.size());
			out["has_more"]   = res.has_more;
			out["next_offset"] = res.next_offset;
			out["pins"]       = std::move(pins);
			return {false, out.dump()};
		}

		if (name == "get_pin") {
			const std::string refdes = get_str(args, "refdes");
			if (refdes.empty()) {
				return {true, "Missing required argument: refdes"};
			}
			const std::string pin = get_str(args, "pin");
			if (pin.empty()) {
				return {true, "Missing required argument: pin"};
			}

			const auto res = bridge.GetPin(refdes, pin);
			if (!res.found) {
				return {true, "Pin not found: " + refdes + "." + pin + ". Use get_part to list the component pins."};
			}

			json sample = json::array();
			for (const auto &pin_entry : res.net_sample) {
				sample.push_back(json{
					{"part", pin_entry.part},
					{"pin", pin_entry.pin},
					{"pin_number", pin_entry.pin_number},
				});
			}

			json out = json::object();
			out["found"]           = true;
			out["part"]            = refdes;
			out["pin"]             = res.pin.pin;
			out["pin_number"]      = res.pin.pin_number;
			out["net"]             = res.pin.net;
			out["pin_type"]        = res.pin.type;
			out["side"]            = res.pin.side;
			out["position_mm"]     = position_json(res.pin.x_mm, res.pin.y_mm);
			out["mount_type"]      = res.part_mount_type;
			out["mfgcode"]         = res.part_mfgcode;
			out["population"]      = res.part_population;
			out["component_type"]  = res.part_component_type;
			out["part_refdes_hint"] = refdes_hint_json(res.pin.part.empty() ? refdes : res.pin.part);
			out["net_number"]      = res.net_number;
			out["net_is_ground"]   = res.net_is_ground;
			out["net_pin_count"]   = res.net_pin_count;
			out["net_sample"]      = std::move(sample);
			return {false, out.dump()};
		}

		if (name == "get_annotations") {
			const std::string part_filter = get_str(args, "part");
			const std::string net_filter  = get_str(args, "net");
			const int limit               = get_int(args, "limit", 20);

			const auto res = bridge.GetAnnotations(part_filter, net_filter, limit);
			json items = json::array();
			for (const auto &ann : res.items) {
				items.push_back(json{
					{"id", ann.id},
					{"side", ann.side},
					{"net", ann.net},
					{"part", ann.part},
					{"pin", ann.pin},
					{"pos_mm", position_json(ann.x_mm, ann.y_mm)},
					{"note", ann.note},
				});
			}

			json out = json::object();
			out["total"] = res.total;
			out["count"] = static_cast<int>(res.items.size());
			out["items"] = std::move(items);
			return {false, out.dump()};
		}

		if (name == "get_part_neighborhood") {
			const std::string refdes = get_str(args, "refdes");
			if (refdes.empty()) {
				return {true, "Missing required argument: refdes"};
			}
			const int max_net_pins  = get_int(args, "max_net_pins", 15);
			const int max_neighbors = get_int(args, "max_neighbors", 30);

			const auto res = bridge.GetPartNeighborhood(refdes, max_net_pins, max_neighbors);
			if (!res.found) {
				return {true, "Part not found: " + refdes + ". Use search_parts to find component names."};
			}

			json alternates = json::array();
			for (const auto &alt : res.alternates) {
				alternates.push_back(json{
					{"refdes", alt.refdes},
					{"side", alt.side},
					{"population", alt.population},
					{"mfgcode", alt.mfgcode},
					{"overlap", alt.overlap},
					{"shared_nets", alt.shared_nets},
					{"relation", alt.relation},
				});
			}

			json small_nets = json::array();
			for (const auto &sn : res.small_nets) {
				json nbs = json::array();
				for (const auto &nb : sn.neighbors) {
					json item = json{
						{"refdes", nb.refdes},
						{"refdes_class", DescribeRefdes(nb.refdes).class_id},
						{"mfgcode", nb.mfgcode},
						{"population", nb.population},
						{"pin", nb.pin},
						{"pin_count", nb.pin_count},
					};
					if (!nb.other_net.empty()) {
						item["other_net"] = nb.other_net;
					}
					nbs.push_back(std::move(item));
				}
				small_nets.push_back(json{
					{"net", sn.net},
					{"pin_count", sn.pin_count},
					{"self_pins", sn.self_pins},
					{"neighbors", std::move(nbs)},
				});
			}

			json out = json::object();
			out["found"]       = true;
			out["part"]        = part_brief(res.part);
			out["refdes_hint"] = refdes_hint_json(res.part.refdes);
			out["alternates"]  = std::move(alternates);
			out["global_nets"] = res.global_nets;
			out["small_nets"]  = std::move(small_nets);
			return {false, out.dump()};
		}

		if (name == "get_parts_batch") {
			auto it = args.find("refdes_list");
			if (it == args.end() || !it->is_array() || it->empty()) {
				return {true, "Missing required array argument: refdes_list"};
			}
			const int pin_limit = get_int(args, "pin_limit", 15);
			json items = json::array();
			size_t count = 0;
			for (const auto &el : *it) {
				if (count >= 10) break;
				if (!el.is_string()) continue;
				const std::string refdes = el.get<std::string>();
				++count;
				const auto res = bridge.GetPart(refdes, 0, pin_limit > 0 ? pin_limit : 1);
				if (!res.found) {
					items.push_back(json{{"refdes", refdes}, {"found", false}});
					continue;
				}
				json pins = json::array();
				if (pin_limit > 0) {
					for (const auto &pin : res.pins) {
						pins.push_back(json{{"pin", pin.pin}, {"number", pin.pin_number}, {"net", pin.net}});
					}
				}
				items.push_back(json{
					{"found", true},
					{"part", part_brief(res.part)},
					{"nets", res.nets},
					{"pins", std::move(pins)},
					{"has_more_pins", res.has_more},
				});
			}
			return {false, json{{"count", items.size()}, {"items", std::move(items)}}.dump()};
		}

		if (name == "get_nets_batch") {
			auto it = args.find("names");
			if (it == args.end() || !it->is_array() || it->empty()) {
				return {true, "Missing required array argument: names"};
			}
			const int limit = get_int(args, "limit", 20);
			json items = json::array();
			size_t count = 0;
			for (const auto &el : *it) {
				if (count >= 10) break;
				if (!el.is_string()) continue;
				const std::string net_name = el.get<std::string>();
				++count;
				const auto res = bridge.GetNet(net_name, 0, limit);
				if (!res.found) {
					items.push_back(json{{"name", net_name}, {"found", false}});
					continue;
				}
				json pins = json::array();
				for (const auto &pin : res.pins) {
					pins.push_back(json{{"part", pin.part}, {"pin", pin.pin}, {"number", pin.pin_number}});
				}
				items.push_back(json{
					{"found", true},
					{"net", net_brief(res.net)},
					{"pins", std::move(pins)},
					{"has_more", res.has_more},
				});
			}
			return {false, json{{"count", items.size()}, {"items", std::move(items)}}.dump()};
		}

		if (name == "focus_part") {
			const std::string refdes = get_str(args, "refdes");
			if (refdes.empty()) {
				return {true, "Missing required argument: refdes"};
			}
			if (!bridge.RequestFocus(McpBridge::FocusKind::Part, refdes)) {
				return {true, "Part not found or no board loaded: " + refdes};
			}
			return {false, json{{"ok", true}, {"focused_part", refdes}}.dump()};
		}

		if (name == "focus_net") {
			const std::string net_name = get_str(args, "name");
			if (net_name.empty()) {
				return {true, "Missing required argument: name"};
			}
			if (!bridge.RequestFocus(McpBridge::FocusKind::Net, net_name)) {
				return {true, "Net not found or no board loaded: " + net_name};
			}
			return {false, json{{"ok", true}, {"focused_net", net_name}}.dump()};
		}

		if (name == "highlight_elements") {
			std::vector<McpBridge::HighlightItem> parts_req;
			std::vector<McpBridge::HighlightItem> nets_req;

			auto pit = args.find("parts");
			if (pit != args.end() && pit->is_array()) {
				for (const auto &el : *pit) {
					if (!el.is_object()) continue;
					McpBridge::HighlightItem item;
					item.name  = get_str(el, "refdes");
					item.role  = get_str(el, "role");
					item.label = get_str(el, "label");
					if (!item.name.empty()) parts_req.push_back(std::move(item));
				}
			}
			auto nit = args.find("nets");
			if (nit != args.end() && nit->is_array()) {
				for (const auto &el : *nit) {
					if (!el.is_object()) continue;
					McpBridge::HighlightItem item;
					item.name  = get_str(el, "name");
					item.role  = get_str(el, "role");
					item.label = get_str(el, "label");
					if (!item.name.empty()) nets_req.push_back(std::move(item));
				}
			}

			const auto res = bridge.SetHighlights(parts_req, nets_req);
			if (!res.ok) {
				return {true, "No board loaded"};
			}
			const bool focus_first = args.contains("focus_first") && args["focus_first"].is_boolean() && args["focus_first"].get<bool>();
			if (focus_first) {
				const auto applied = bridge.GetHighlights();
				if (!applied.parts.empty()) {
					bridge.RequestFocus(McpBridge::FocusKind::Part, applied.parts.front().name);
				} else if (!applied.nets.empty()) {
					bridge.RequestFocus(McpBridge::FocusKind::Net, applied.nets.front().name);
				}
			}
			json out = json{
				{"ok", true},
				{"applied_parts", res.applied_parts},
				{"applied_nets", res.applied_nets},
				{"max_parts", McpBridge::kMaxHighlightParts},
				{"max_nets", McpBridge::kMaxHighlightNets},
				{"truncated", res.truncated},
				{"not_found", res.not_found},
			};
			return {false, out.dump()};
		}

		if (name == "clear_highlights") {
			bridge.ClearHighlights();
			return {false, json{{"ok", true}}.dump()};
		}

		if (name == "search_library") {
			const std::string query         = get_str(args, "query");
			const std::string format_filter = get_str(args, "format");
			const bool include_missing      = args.contains("include_missing") && args["include_missing"].is_boolean() && args["include_missing"].get<bool>();
			const int offset                = get_int(args, "offset", 0);
			const int limit                 = get_int(args, "limit", 25);

			const auto res = bridge.SearchLibrary(query, format_filter, include_missing, offset, limit);
			json items = json::array();
			for (const auto &b : res.items) {
				items.push_back(json{
					{"path", b.path},
					{"name", b.name},
					{"folder", b.folder},
					{"format", b.format},
					{"size", b.size},
					{"missing", b.missing},
				});
			}
			json out = json{
				{"folders", res.folders},
				{"scanning", res.scanning},
				{"total_boards", res.total_boards},
				{"total_matches", res.total_matches},
				{"offset", res.offset},
				{"limit", res.limit},
				{"returned", static_cast<int>(res.items.size())},
				{"has_more", res.has_more},
				{"next_offset", res.next_offset},
				{"items", std::move(items)},
			};
			return {false, out.dump()};
		}

		if (name == "open_library_board") {
			const std::string path = get_str(args, "path");
			if (path.empty()) {
				return {true, "Missing required argument: path"};
			}
			const bool new_tab = args.contains("new_tab") && args["new_tab"].is_boolean() && args["new_tab"].get<bool>();
			const auto res = bridge.RequestOpenBoard(path, new_tab);
			if (!res.ok) {
				return {true, res.error.empty() ? "Failed to open board" : res.error};
			}
			json out = json{
				{"ok", true},
				{"path", res.path},
				{"parts", res.parts},
				{"pins", res.pins},
				{"nets", res.nets},
				{"active_tab", res.active_tab},
				{"tabs", res.tabs},
			};
			return {false, out.dump()};
		}

		return {true, "Unknown tool: " + name};
	} catch (const std::exception &e) {
		return {true, "Tool error: " + std::string(e.what())};
	}
}