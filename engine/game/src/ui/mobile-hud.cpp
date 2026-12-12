#include "../engine.hpp"
#include "bb_ios.h"
#include <algorithm>
#include <cstdio>

namespace aoe { namespace ui {

void UICache::show_mobile_hud() {
	ImGuiIO &io = ImGui::GetIO();
	const float W = io.DisplaySize.x, H = io.DisplaySize.y, u = H / 600.0f;
	const float top_h = 58 * u, dock_h = 152 * u, dock_y = H - dock_h;
	gmb_top = SDL_Rect{0, 0, (int)W, (int)top_h};
	gmb_bottom = SDL_Rect{0, (int)dock_y, (int)W, (int)dock_h};
	bb::hud_rects(0, 0, W, top_h, 0, dock_y, W, dock_h);
	if (e->cv.playerindex >= e->gv.players.size()) return;
	PlayerView &p = e->gv.players[e->cv.playerindex];
	ImDrawList *dl = ImGui::GetBackgroundDrawList();
	ImFont *font = fnt.copper.fnt ? fnt.copper.fnt : ImGui::GetFont();
	const ImU32 gold = IM_COL32(221, 183, 121, 255), ivory = IM_COL32(255, 238, 205, 255);
	auto label = [&](float x, float y, const char *s, float size, ImU32 color) {
		dl->AddText(font, size * u, ImVec2(x, y), color, s);
	};
	dl->AddRectFilled(ImVec2(0, 0), ImVec2(W, top_h), IM_COL32(24, 19, 15, 244));
	dl->AddLine(ImVec2(0, top_h), ImVec2(W, top_h), IM_COL32(176, 134, 77, 190), u);
	const char *names[] = {"GỖ", "THỰC", "VÀNG", "ĐÁ", "DÂN"};
	const int values[] = {p.res.wood, p.res.food, p.res.gold, p.res.stone};
	unsigned pop = 0, room = 0;
	for (const Entity &ent : e->gv.entities) {
		if (ent.playerid != e->cv.playerindex || !ent.is_alive() || is_resource(ent.type) || ent.type == EntityType::bird1) continue;
		if (is_building(ent.type)) { if (!ent.is_constructing()) room += ent.bld_info().pop; }
		else ++pop;
	}
	room = std::min(room, 50u);
	float chip_w = std::min(122 * u, (W - 162 * u) / 5);
	for (int i = 0; i < 5; ++i) {
		float x = (18 + i * chip_w / u) * u;
		label(x, 7 * u, names[i], 12, gold);
		char value[48];
		if (i < 4) snprintf(value, sizeof value, "%d", values[i]);
		else snprintf(value, sizeof value, "%u / %u", pop, room);
		label(x, 24 * u, value, 21, i == 4 && pop >= room ? IM_COL32(255, 138, 105, 255) : ivory);
	}
	// Only the menu's own area captures input; the rest of the world remains touchable.
	ImGui::SetNextWindowPos(ImVec2(W - 132 * u, 7 * u));
	ImGui::SetNextWindowSize(ImVec2(116 * u, 44 * u));
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
	ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0);
	ImGui::Begin("##match-menu", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoSavedSettings);
	{
		FontGuard fg(fnt.copper);
		if (ImGui::Button("Menu", ImVec2(116 * u, 44 * u))) ImGui::OpenPopup("##match-options");
		if (ImGui::BeginPopup("##match-options")) {
			if (ImGui::MenuItem("Về màn hình chính")) e->quit_game(MenuState::start);
			ImGui::EndPopup();
		}
	}
	ImGui::End();
	ImGui::PopStyleVar(2);

	dl->AddRectFilled(ImVec2(0, dock_y), ImVec2(W, H), IM_COL32(25, 20, 15, 245));
	dl->AddLine(ImVec2(0, dock_y), ImVec2(W, dock_y), IM_COL32(176, 134, 77, 210), u);
	std::optional<Entity> selected_entity = first_selected_entity();
	state = HudState::start;
	if (selected_entity) {
		const Entity &ent = *selected_entity;
		const EntityInfo &info = entity_info.at((unsigned)ent.type);
		const char *name = info.name.c_str();
		switch (ent.type) {
		case EntityType::villager: name = "Nông dân"; break;
		case EntityType::melee1: name = "Lính chùy"; break;
		case EntityType::town_center: name = "Nhà chính"; break;
		case EntityType::house: name = "Nhà ở"; break;
		case EntityType::barracks: name = "Nhà lính"; break;
		case EntityType::granary: name = "Kho lương"; break;
		case EntityType::storage_pit: name = "Kho chứa"; break;
		default: break;
		}
		label(20 * u, dock_y + 12 * u, name, 20, ivory);
		char health[64]; snprintf(health, sizeof health, "%u / %u", ent.stats.hp, ent.stats.maxhp);
		label(20 * u, dock_y + 38 * u, health, 14, gold);
		float fraction = ent.stats.maxhp ? std::clamp((float)ent.stats.hp / ent.stats.maxhp, 0.0f, 1.0f) : 0;
		dl->AddRectFilled(ImVec2(125 * u, dock_y + 44 * u), ImVec2(230 * u, dock_y + 50 * u), IM_COL32(80, 66, 46, 255), 3 * u);
		dl->AddRectFilled(ImVec2(125 * u, dock_y + 44 * u), ImVec2((125 + 105 * fraction) * u, dock_y + 50 * u), IM_COL32(142, 180, 98, 255), 3 * u);
		if (ent.playerid == e->cv.playerindex && is_worker(ent.type)) {
			state = HudState::worker;
			struct Choice { EntityType type; const char *label; };
			const Choice choices[] = {{EntityType::house, "Nhà ở"}, {EntityType::barracks, "Nhà lính"}, {EntityType::granary, "Kho lương"}, {EntityType::storage_pit, "Kho chứa"}};
			ImGui::SetNextWindowPos(ImVec2(258 * u, dock_y + 10 * u));
			ImGui::SetNextWindowSize(ImVec2(W - 274 * u, 58 * u));
			ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
			ImGui::Begin("##build-choices", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoSavedSettings);
			{
				FontGuard fg(fnt.copper);
				float bw = std::min(144 * u, (W - 310 * u) / 4);
				for (const Choice &choice : choices) {
					if (ImGui::Button(choice.label, ImVec2(bw, 50 * u))) {
						if (p.res.can_afford(entity_info.at((unsigned)choice.type).cost)) { place_type = (int)choice.type; play_sfx(SfxId::hud_click); }
						else { e->add_chat_text("Chưa đủ gỗ để xây nhà này."); play_sfx(SfxId::invalid_select); }
					}
					ImGui::SameLine();
				}
			}
			ImGui::End();
			ImGui::PopStyleVar();
		}
	}
	// Show command feedback, without a permanent tutorial card.
	if (!e->chat.empty()) label(std::min(650 * u, W - 310 * u), dock_y + 15 * u, e->chat.back().c_str(), 12, gold);
	if (place_type >= 0) {
		const char *hint = "Chạm bản đồ để đặt nhà";
		ImVec2 ts = font->CalcTextSizeA(19 * u, 1e6f, 0, hint);
		float x = (W - ts.x) / 2, y = top_h + 18 * u;
		ImDrawList *fg = ImGui::GetForegroundDrawList();
		fg->AddRectFilled(ImVec2(x - 15 * u, y - 8 * u), ImVec2(x + ts.x + 15 * u, y + ts.y + 8 * u), IM_COL32(22, 17, 12, 225), 5 * u);
		fg->AddText(font, 19 * u, ImVec2(x, y), ivory, hint);
	}
	if (e->cv.gameover) str_scream(e->cv.victory ? "CHIẾN THẮNG" : "THẤT BẠI");
	else if (e->client && !e->client->is_running()) str_scream("TẠM DỪNG");
}

} } // namespace aoe::ui
