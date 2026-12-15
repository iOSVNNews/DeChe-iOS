#pragma once

namespace aoe::classic_cheats {

// Microsoft Age of Empires 1.0 KB Q175343. These are set values, not bonuses.
// The old save fields carry the markers without changing the save layout.
inline constexpr unsigned icbm_range = 100;
inline constexpr unsigned big_bertha_range = 16;
// The pinned RoR empires.dat unit 235 is named Big Bertha by language.dll
// string 5317. It defines a blast width of 5 (a diameter of 10 per the KB).
inline constexpr float big_bertha_blast_radius = 5.f;
inline constexpr unsigned big_bertha_hp = 200;
inline constexpr unsigned big_bertha_attack = 65;
inline constexpr unsigned hoyohoyo_hp = 600;
inline constexpr float hoyohoyo_speed = 6.f;

} // namespace aoe::classic_cheats
