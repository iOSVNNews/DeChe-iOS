#pragma once
#include <cstddef>

namespace aoe {
// Verified distinct terrain sections in the two installed campaign collections.
// The ordinal is the scenario's zero-based index in its CPN/CPX directory.
struct PCMap {
	const char *path;
	unsigned ordinal, size;
	const char *title;
	unsigned water_percent, forest_percent;
};
inline constexpr PCMap pc_maps[] = {
	{"campaign/Ascent of Egypt Learning Campaign.cpn", 0, 48, "Hunting", 48, 7},
	{"campaign/Ascent of Egypt Learning Campaign.cpn", 1, 48, "Foraging", 14, 6},
	{"campaign/Ascent of Egypt Learning Campaign.cpn", 2, 48, "Discoveries", 13, 10},
	{"campaign/Ascent of Egypt Learning Campaign.cpn", 3, 48, "Dawn of a New Age", 35, 5},
	{"campaign/Ascent of Egypt Learning Campaign.cpn", 4, 72, "Skirmish", 12, 15},
	{"campaign/Ascent of Egypt Learning Campaign.cpn", 5, 72, "Farming", 13, 2},
	{"campaign/Ascent of Egypt Learning Campaign.cpn", 6, 96, "Trade", 28, 9},
	{"campaign/Ascent of Egypt Learning Campaign.cpn", 7, 72, "Crusade", 1, 17},
	{"campaign/Ascent of Egypt Learning Campaign.cpn", 8, 96, "River Outpost", 25, 14},
	{"campaign/Ascent of Egypt Learning Campaign.cpn", 9, 72, "Naval Battle", 45, 8},
	{"campaign/Ascent of Egypt Learning Campaign.cpn", 10, 120, "A Wonder of the World", 64, 5},
	{"campaign/Ascent of Egypt Learning Campaign.cpn", 11, 96, "Siege In Canaan", 5, 5},
	{"campaign/Expansion 1 rise of rome.cpx", 0, 250, "Birth of Rome", 18, 13},
	{"campaign/Expansion 1 rise of rome.cpx", 1, 144, "Pyrrhus of Epirus", 42, 9},
	{"campaign/Expansion 1 rise of rome.cpx", 2, 144, "Syracuse", 56, 6},
	{"campaign/Expansion 1 rise of rome.cpx", 3, 200, "Metaurus", 13, 16},
	{"campaign/Expansion 1 rise of rome.cpx", 4, 200, "Zama", 4, 15},
	{"campaign/Expansion 1 rise of rome.cpx", 5, 200, "Mithridates", 31, 18},
	{"campaign/Expansion 2 ave caesar.cpx", 0, 200, "Caesar vs Pirates", 51, 13},
	{"campaign/Expansion 2 ave caesar.cpx", 1, 144, "Britain", 29, 12},
	{"campaign/Expansion 2 ave caesar.cpx", 2, 144, "Alesia", 1, 8},
	{"campaign/Expansion 2 ave caesar.cpx", 3, 144, "Caesar vs Pompey", 9, 16},
	{"campaign/Expansion 3 pax romana.cpx", 0, 144, "Actium", 53, 9},
	{"campaign/Expansion 3 pax romana.cpx", 1, 200, "Year of the Four Emperors", 17, 12},
	{"campaign/Expansion 3 pax romana.cpx", 2, 144, "Ctesiphon", 29, 7},
	{"campaign/Expansion 3 pax romana.cpx", 3, 200, "Queen Zenobia", 33, 11},
	{"campaign/Expansion 3 pax romana.cpx", 4, 200, "Coming of the Huns", 7, 17},
	{"campaign/Expansion enemies of rome.cpx", 0, 200, "Crossing the Alps", 2, 16},
	{"campaign/Expansion enemies of rome.cpx", 1, 200, "Third Greek War", 6, 12},
	{"campaign/Expansion enemies of rome.cpx", 2, 200, "Spartacus", 6, 18},
	{"campaign/Expansion enemies of rome.cpx", 3, 144, "Odenathus vs Persians", 2, 14},
	{"campaign/Glory of Greece.cpn", 0, 120, "Land Grab", 13, 14},
	{"campaign/Glory of Greece.cpn", 1, 120, "Citadel", 28, 7},
	{"campaign/Glory of Greece.cpn", 2, 144, "Ionian Expansion", 58, 6},
	{"campaign/Glory of Greece.cpn", 3, 96, "Trojan War", 36, 8},
	{"campaign/Glory of Greece.cpn", 4, 144, "I'll Be Back", 24, 22},
	{"campaign/Glory of Greece.cpn", 5, 144, "Siege of Athens", 52, 2},
	{"campaign/Glory of Greece.cpn", 6, 144, "Xenophon's March", 31, 21},
	{"campaign/Glory of Greece.cpn", 7, 144, "Wonder", 10, 10},
	{"campaign/Voices of Babylon.cpn", 0, 96, "Holy Man", 11, 16},
	{"campaign/Voices of Babylon.cpn", 1, 120, "Tigiris Valley", 49, 8},
	{"campaign/Voices of Babylon.cpn", 2, 120, "Lost", 62, 6},
	{"campaign/Voices of Babylon.cpn", 3, 96, "I Shall Return", 51, 6},
	{"campaign/Voices of Babylon.cpn", 4, 144, "The Great Hunt", 34, 14},
	{"campaign/Voices of Babylon.cpn", 5, 120, "The Caravan", 8, 13},
	{"campaign/Voices of Babylon.cpn", 6, 120, "Lord of the Euphrates", 38, 7},
	{"campaign/Voices of Babylon.cpn", 7, 120, "Nineveh", 34, 18},
	{"campaign/Yamato Empire of the Rising Sun.cpn", 0, 120, "The Assassins", 5, 13},
	{"campaign/Yamato Empire of the Rising Sun.cpn", 1, 96, "Island Hopping", 57, 7},
	{"campaign/Yamato Empire of the Rising Sun.cpn", 2, 120, "Capture", 36, 8},
	{"campaign/Yamato Empire of the Rising Sun.cpn", 3, 96, "Mountain Temple", 20, 9},
	{"campaign/Yamato Empire of the Rising Sun.cpn", 4, 96, "The Canyon of Death", 25, 11},
	{"campaign/Yamato Empire of the Rising Sun.cpn", 5, 120, "Oppression", 23, 9},
	{"campaign/Yamato Empire of the Rising Sun.cpn", 6, 144, "A Friend in Need", 2, 10},
	{"campaign/Yamato Empire of the Rising Sun.cpn", 7, 144, "Tang Invasion", 7, 8},
	{"AOEFULL/campaign/Armies at War a Combat Showcase.cpn", 0, 144, "Bronze Age Art of War", 18, 9},
	{"AOEFULL/campaign/First Punic War.cpx", 0, 96, "Struggle for Sicily (Learning Scenario)", 12, 29},
	{"AOEFULL/campaign/First Punic War.cpx", 1, 120, "Battle of Mylae", 40, 11},
	{"AOEFULL/campaign/First Punic War.cpx", 2, 200, "Battle of Tunes", 46, 15},
	{"AOEFULL/campaign/Reign of the Hittites.cpn", 0, 72, "Homelands", 35, 4},
	{"AOEFULL/campaign/Reign of the Hittites.cpn", 1, 96, "Growing Pains", 10, 13},
	{"AOEFULL/campaign/Reign of the Hittites.cpn", 2, 120, "Opening Moves", 29, 13},
	{"AOEFULL/campaign/Reign of the Hittites.cpn", 3, 120, "Fall of the Mitanni", 22, 10},
	{"AOEFULL/campaign/Reign of the Hittites.cpn", 4, 144, "Battle of Kadesh", 24, 14},
};
inline constexpr int pc_map_count = sizeof(pc_maps)/sizeof(pc_maps[0]);
}
