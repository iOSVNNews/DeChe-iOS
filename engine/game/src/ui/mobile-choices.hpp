#pragma once

#include "../localization.hpp"

#include "bb_ios.h"
#include "../world/entity_info.hpp"
#include "../world/techtree.hpp"

namespace aoe::ui {

struct BuildChoice { int action; EntityType type; const char *name; };
inline constexpr BuildChoice building_choices[] = {
	{bb::house,EntityType::house,"Nhà ở"},
	{bb::barracks,EntityType::barracks,"Nhà lính"},
	{bb::granary,EntityType::granary,"Kho lương"},
	{bb::storage,EntityType::storage_pit,"Kho chứa"},
	{bb::market,EntityType::market,"Chợ"},
	{bb::farm,EntityType::farm,"Ruộng"},
	{bb::range,EntityType::range,"Nhà cung"},
	{bb::stable,EntityType::stable,"Nhà ngựa"},
	{bb::temple,EntityType::temple,"Đền phù thủy"},
	{bb::academy,EntityType::academy,"Học viện"},
	{bb::siege,EntityType::siege,"Nhà pháo"},
	{bb::government,EntityType::government,"Nhà chính phủ"},
	{bb::dock,EntityType::dock,"Bến thuyền"},
	{bb::tower,EntityType::tower,"Chòi canh"},
	{bb::wall,EntityType::wall,"Tường"},
	{bb::extra_center,EntityType::town_center,"Nhà chính"},
	{bb::wonder,EntityType::wonder,"Kỳ quan"},
	{bb::gate,EntityType::gate,"Cổng thành"},
};
constexpr unsigned choice_count=sizeof(building_choices)/sizeof(BuildChoice);
constexpr unsigned build_pages=(choice_count+3)/4;

inline std::string price_label(Resources c) {
	std::string s;
	auto add=[&](int value,const char *name) {
		if (value) s+=(s.empty()?"":" ")+std::to_string(value)+name;
	};
	add(c.food,tr(" thực"));
	add(c.wood,tr(" gỗ"));
	add(c.gold,tr(" vàng"));
	add(c.stone,tr(" đá"));
	return s;
}

template<class Entities>
std::string build_requirement(EntityType type, const Development &dev, unsigned player, const Entities &all, const std::string &civ = {}) {
	if (!civ.empty() && !civ_allows_unit(civ, type)) return tr("Văn minh khóa");
	auto need = prerequisite(type);
	std::string need_name;
	bool need_missing = false;
	if (need != EntityType::max) {
		for (const auto &choice : building_choices)
			if (choice.type == need) { need_name = tr(choice.name); break; }
		need_missing = true;
		for (const auto &e : all)
			if (e.playerid == player && e.type == need && e.state == EntityState::alive) { need_missing = false; break; }
	}
	unsigned age_req = unlock_age(type);
	if (dev.age < age_req) {
		std::string s = tr("Đời ") + std::to_string(age_req);
		if (need_missing && !need_name.empty()) s += " + " + need_name;
		if (!dev.permits(type)) s += tr(" + Kho lương");
		return s;
	}
	if (!dev.permits(type)) return tr("Nâng ở Kho lương");
	if (need_missing && !need_name.empty()) return tr("Cần ") + need_name;
	return {};
}

} // namespace aoe::ui
