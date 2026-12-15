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
std::string build_requirement(EntityType type, const Development &dev, unsigned player, const Entities &all, const std::string &civ = {}, bool can_found_nomad_center = false) {
	if (!civ.empty() && !civ_allows_unit(civ, type)) return tr("Văn minh khóa");
	if (type == EntityType::town_center && can_found_nomad_center) return {};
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

inline std::string training_requirement(EntityType type, const Development &dev, const std::string &civ) {
	if (!civ_allows_unit(civ, type)) return tr("Văn minh khóa");
	if (dev.age < unlock_age(type)) return tr("Cần đời ") + std::to_string(unlock_age(type));
	if (!dev.permits(type)) {
		const auto required = training_technology(type);
		const char *name = required == Upgrade::wheel ? tr("Bánh xe") :
			required == Upgrade::catapult_trireme ? tr("Thuyền cẩu đá") :
			required == Upgrade::short_sword ? tr("Kiếm ngắn") : tr("Thuyền 2");
		return std::string(tr("Cần ")) + name;
	}
	return {};
}

struct UnitCardLook { unsigned icon; const char *name; };

// Portrait indices follow the upgrade effect targets in Rise of Rome's
// empires.dat. The training order stays the same after research.
inline UnitCardLook unit_card_look(EntityType type, const TechMask &tech) {
	using E = EntityType;
	using U = Upgrade;
	struct Variant { E type; U upgrade; unsigned icon; const char *name; };
	static constexpr Variant variants[] = {
		{E::melee1,U::axeman,3,"Lính rìu"},
		{E::swordsman,U::legion,49,"Quân đoàn (Thần)"},
		{E::swordsman,U::long_sword,27,"Kiếm dài"},
		{E::swordsman,U::broad_sword,5,"Kiếm rộng"},
		{E::archer,U::composite_bow,8,"Cung 3"},
		{E::archer,U::improved_bow,7,"Cung 2"},
		{E::horse_archer,U::heavy_horse_archer,48,"Cung ngựa 2 (Thần)"},
		{E::chariot,U::scythe_chariot,59,"Ngựa R2"},
		{E::cavalry,U::cataphract,54,"Ngựa giáp (Thần)"},
		{E::cavalry,U::heavy_cavalry,13,"Ngựa chém 2"},
		{E::war_elephant,U::armored_elephant,58,"Voi điên (Thần)"},
		{E::hoplite,U::centurion,50,"Xiên thần"},
		{E::hoplite,U::phalanx,17,"Xiên 2"},
		{E::catapult,U::massive_catapult,51,"Cẩu đá thần"},
		{E::catapult,U::heavy_catapult,15,"Cẩu đá 2"},
		{E::ballista,U::helepolis,53,"Pháo thần"},
		{E::fishing_boat,U::fishing_ship,20,"Thuyền cá 2"},
		{E::transport_boat,U::heavy_transport,25,"Thuyền chở 2"},
		{E::trade_boat,U::merchant_ship,23,"Thuyền buôn 2"},
		{E::catapult_trireme,U::juggernaught,52,"Thuyền cẩu đá thần"},
		{E::warship,U::trireme,26,"Thuyền 3"},
		{E::warship,U::war_galley,24,"Thuyền 2"},
	};
	for (const auto &variant : variants)
		if (type == variant.type && tech.has(variant.upgrade))
			return {variant.icon, tr(variant.name)};
	const auto &info = entity_info.at(static_cast<unsigned>(type));
	return {info.icon, type == E::melee1 ? tr("Lính chùy") : tr(info.name.c_str())};
}

} // namespace aoe::ui
