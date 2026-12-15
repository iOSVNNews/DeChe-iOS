#include "pc_ai.hpp"
#include "../game.hpp"

#include <algorithm>
#include <fstream>
#include <sstream>

namespace aoe::pc_ai {

namespace {
using E = EntityType;

// One standard skirmish profile per civilization and terrain family.
// Never turn text from a save, civilization label or script into a path.
struct Source { const char *civ, *land, *sea; };
constexpr Source sources[] = {
	{"Egyptian",     "Egypt chariot archer",    "Egypt water"},
	{"Greek",        "Greek phalanx",           "Greek iron water"},
	{"Babylonian",   "Babylon swordsmen",       "Babylon water"},
	{"Assyrian",     "Assyria archer bronze",   "Assyria iron water"},
	{"Minoan",       "Minoa composite bowmen",  "Minoa iron water"},
	{"Hittite",      "Hittite horse archers",   "Hittite water"},
	{"Phoenician",   "Phoenicia elephants",     "Phoenicia water"},
	{"Sumerian",     "Sumeria catapults",       "Sumeria iron water"},
	{"Persian",      "Persia war elephant",     "Persia iron water"},
	{"Shang",        "Shang heavy cavalry",     "Shang water"},
	{"Yamato",       "Yamato heavy cavalry",    "Yamato iron water"},
	{"Choson",       "Choson swordsmen",        "Choson iron water"},
	{"Roman",        "Rome legion",             "Rome iron water"},
	{"Carthaginian", "Carthage war elephant",   "Carthage iron water"},
	{"Palmyran",     "Palmyra horse archer",    "Palmyra iron water"},
	{"Macedonian",   "Macedon phalanx",         "Macedon iron water"},
};

// Only reorder military producers and labs. Housing, age prerequisites,
// food production and defense remain managed by the economy planner.
E building(unsigned id) {
	switch (id) {
	case 0: return E::academy;
	case 45: return E::dock;
	case 49: return E::siege;
	case 82: return E::government;
	case 87: return E::range;
	case 101: return E::stable;
	case 104: return E::temple;
	default: return E::max;
	}
}

// IDs refer to unit lines. A tier in the data does not grant an upgrade.
E unit(unsigned id) {
	switch (id) {
	case 4: case 5: return E::archer;
	case 11: return E::ballista;
	case 19: case 250: return E::warship;
	case 25: return E::elephant_archer;
	case 35: return E::catapult;
	case 37: return E::cavalry;
	case 39: return E::horse_archer;
	case 40: return E::chariot;
	case 41: return E::chariot_archer;
	case 46: return E::war_elephant;
	case 73: return E::melee1;
	case 75: return E::swordsman;
	case 93: return E::hoplite;
	case 125: return E::priest;
	case 299: return E::scout;
	case 338: return E::camel;
	case 347: return E::slinger;
	case 360: return E::fire_galley;
	default: return E::max;
	}
}

Profile parse(const std::string &bytes) {
	Profile out;
	unsigned age = 1, commands = 0;
	std::istringstream in(bytes);
	std::string line;
	while (std::getline(in, line)) {
		std::istringstream row(line.substr(0, line.find("//")));
		char op;
		if (!(row >> op)) continue;
		unsigned id;
		std::string label;
		if (++commands > 128 || !(row >> id >> label) || id > 999) return {};
		// Some expansion records use two words for the armor upgrade label.
		if (op == 'R' && id == 125 && label == "Armored") row >> label;
		unsigned count;
		int producer;
		if (!(row >> count >> producer) || !count || count > 32 || producer < -1 || producer > 999) return {};
		// Retraining directives may have one final repeat limit. The planner
		// only uses their initial demand; never execute commands or loops.
		row >> std::ws;
		if (!row.eof()) {
			unsigned repeat;
			if ((op != 'T' && op != 'U') || !(row >> repeat) || repeat > 32) return {};
			row >> std::ws;
			if (!row.eof()) return {};
		}
		if (op == 'C') {
			// The selected profiles delimit Tool, Bronze and Iron with C101–103.
			if (age == 4 || id != 100 + age) return {};
			++age;
		} else if (op == 'B') {
			const auto type = building(id);
			if (type != E::max && std::none_of(out.buildings.begin(), out.buildings.end(),
			    [type](const auto &b) { return b.type == type; })) out.buildings.push_back({type, age});
		} else if (op == 'R') {
			for (unsigned i = 0; i < unsigned(Upgrade::count); ++i)
				if (is_upgrade(Upgrade(i)) && pc::techs[i].id == id) {
					out.research.push_back({Upgrade(i), age});
					break;
				}
		} else if (op == 'U' || op == 'T') {
			const auto type = unit(id);
			if (type == E::max) continue;
			auto &stage = out.forces[age - 1];
			auto found = std::find_if(stage.begin(), stage.end(), [type](const auto &u) { return u.type == type; });
			if (found == stage.end()) stage.push_back({type, count});
			else found->weight += count;
		} else return {};
	}
	if (age != 4 || out.buildings.empty() || out.research.empty() || out.forces[3].empty()) return {};
	return out;
}
}

bool naval_map(const std::vector<unsigned char> &tiles) {
	// Use the generated/saved terrain rather than a localized map name.
	// A shallow ford (4) alone does not justify switching to a navy.
	const auto water = std::count_if(tiles.begin(), tiles.end(), [](unsigned char id) {
		return id == 1 || id == 3 || id == 15 || id == 22;
	});
	return !tiles.empty() && size_t(water) * 4 >= tiles.size();
}

Profile load(const std::string &root, const std::string &civilization, bool water) {
	if (root.empty()) return {};
	for (const auto &src : sources) {
		if (civilization != src.civ) continue;
		std::ifstream in(root + "/data2/" + (water ? src.sea : src.land) + ".ai", std::ios::binary | std::ios::ate);
		const auto size = in.tellg();
		if (!in || size <= 0 || size > 16 * 1024) return {};
		std::string bytes(size_t(size), '\0');
		in.seekg(0);
		if (!in.read(bytes.data(), size) || bytes.find('\0') != std::string::npos) return {};
		return parse(bytes);
	}
	return {};
}

}
