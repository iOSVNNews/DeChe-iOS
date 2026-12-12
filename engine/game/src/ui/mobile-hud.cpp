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
	bb::begin_controls();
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
	room = std::min(room, e->cv.scn.popcap);
	auto *host = dynamic_cast<Server *>(e->server.get());
	Development dev = host ? host->development(player_index()) : Development{};
	const float inset = W > 1.95f * H ? 66 * u : 12 * u;
	const float chip_w = (W - 2 * inset - 212 * u) / 6;
	for (int i = 0; i < 6; ++i) {
		float x = inset + i * chip_w;
		label(x, 6 * u, i == 5 ? "ĐỜI" : names[i], 14, gold);
		char value[48];
		if (i < 4) snprintf(value, sizeof value, "%d", values[i]);
		else if (i == 4) snprintf(value, sizeof value, "%u/%u", pop, room);
		else snprintf(value, sizeof value, "%u", dev.age);
		label(x, 24 * u, value, 22, i == 4 && pop >= room ? IM_COL32(255, 138, 105, 255) : ivory);
	}
	auto centered = [&](float x, float y, float w, float h, std::string s, float size, ImU32 color) {
		float fs = size * u;
		ImVec2 ts = font->CalcTextSizeA(fs, 1e6f, 0, s.c_str());
		if (ts.x > w - 8*u) {
			fs *= (w - 8*u) / ts.x;
			ts = font->CalcTextSizeA(fs, 1e6f, 0, s.c_str());
		}
		dl->AddText(font, fs, ImVec2(x + (w-ts.x)/2, y + (h-ts.y)/2), color, s.c_str());
	};
	auto button = [&](int action, float x, float y, float w, float h, const char *name, bool active=false) {
		bool pressed = bb::touch_target(action, x, y, w, h);
		ImVec2 a(x, y), b(x+w, y+h);
		dl->AddRectFilled(a, b, pressed ? IM_COL32(172,111,48,255) : active ? IM_COL32(109,70,32,255) : IM_COL32(56,40,26,255), 7*u);
		dl->AddRect(a, b, active || pressed ? gold : IM_COL32(141,102,57,240), 7*u, 0, 1.4f*u);
		centered(x,y,w,h,name,19,ivory);
	};
	bool paused = e->client && !e->client->is_running();
	if (!e->cv.gameover) button(bb::pause, W-inset-212*u, 4*u, 113*u, 50*u, paused ? "Tiếp tục" : "Tạm dừng", paused);
	button(bb::leave_menu, W-inset-91*u, 4*u, 91*u, 50*u, "Menu", mobile_panel == bb::leave_menu);
	dl->AddRectFilled(ImVec2(0,dock_y), ImVec2(W,H), IM_COL32(25,20,15,247));
	dl->AddLine(ImVec2(0,dock_y), ImVec2(W,dock_y), gold, u);

	// The minimap uses map axes, independent of camera zoom and elevation.
	const float side = 130*u, my = dock_y + 8*u;
	Terrain &map = e->gv.t;
	if (map.w > 1 && map.h > 1) {
		bb::map_target(inset, my, side, side);
		dl->AddRectFilled(ImVec2(inset,my), ImVec2(inset+side,my+side), IM_COL32(60,78,45,255));
		float sx = side/(map.w-1), sy = side/(map.h-1);
		dl->PushClipRect(ImVec2(inset,my), ImVec2(inset+side,my+side),true);
		for (unsigned y=0; y<map.h; y+=3) for (unsigned x=0; x<map.w; x+=3)
			if (is_water(Terrain::tile_type(map.tile_at(x,y))))
				dl->AddRectFilled(ImVec2(inset+x*sx,my+y*sy), ImVec2(inset+(x+3)*sx,my+(y+3)*sy), IM_COL32(47,93,122,255));
		const ImU32 colors[] = {IM_COL32(235,87,60,255), IM_COL32(99,193,255,255), IM_COL32(255,116,86,255), IM_COL32(238,144,255,255)};
		for (const Entity &ent : e->gv.entities) {
			if (!ent.is_alive() || !ent.playerid || is_resource(ent.type)) continue;
			ImVec2 pt(inset+ent.x*sx, my+ent.y*sy);
			dl->AddCircleFilled(pt, (ent.type == EntityType::town_center ? 4 : 2)*u, colors[ent.playerid%4], 8);
		}
		auto point = [&](float x, float y) {
			float sum = (x-left)/(e->tw/2), diff = (y-top)/(e->th/2);
			return ImVec2(inset + (sum+diff)*sx/2, my + (sum-diff)*sy/2);
		};
		if (e->tw>1 && e->th>1) dl->AddQuad(point(0,top_h),point(W,top_h),point(W,dock_y),point(0,dock_y),ivory,1.5f*u);
		dl->PopClipRect();
		dl->AddRect(ImVec2(inset,my), ImVec2(inset+side,my+side), gold);
	}

	const float start = inset + side + 12*u, width = W - inset - start;
	const float cell = (width+7*u)/5;
	auto key = [&](int col, int row, int action, const char *title, bool active=false) {
		button(action, start + cell*col, dock_y + (30+58*row)*u, cell-7*u, 52*u, title, active);
	};
	std::string info = "Giữ rồi kéo để chọn nhóm";
	auto ent = first_selected_entity();
	if (selected.size() > 1) info = "Đang chọn " + std::to_string(selected.size()) + " đơn vị";
	else if (ent) {
		const char *name = is_worker(ent->type) ? "Dân" : "Đơn vị";
		switch (ent->type) {
		case EntityType::town_center: name="Nhà chính"; break;
		case EntityType::barracks: name="Nhà lính"; break;
		case EntityType::house: name="Nhà ở"; break;
		case EntityType::granary: name="Kho lương"; break;
		case EntityType::storage_pit: name="Kho chứa"; break;
		case EntityType::melee1: name="Lính"; break;
		case EntityType::berries: name="Quả"; break;
		case EntityType::gold: name="Vàng"; break;
		case EntityType::stone: name="Đá"; break;
		default: if (is_tree(ent->type)) name="Cây"; break;
		}
		info = std::string(name) + "   " + std::to_string(ent->stats.hp) + "/" + std::to_string(ent->stats.maxhp);
		if (host && ent->playerid == player_index() && is_building(ent->type)) {
			auto q = host->production(ent->ref);
			if (q.queued) info += "   ·   Hàng đợi " + std::to_string(q.queued) +
				(q.seconds ? "   " + std::to_string(q.seconds) + "s" : "   Cần nhà ở");
		}
	}
	if (dev.seconds) info += std::string(dev.equipping ? "   ·   Trang bị " : "   ·   Lên đời ") + std::to_string(dev.seconds) + "s";
	else info += "   ·   Trang bị " + std::to_string(dev.gear);
	if (mobile_panel != bb::build_menu) {
		key(0,0,bb::idle,"Dân rảnh");
		key(1,0,bb::box_workers,"Khoanh dân",bb::selection_armed());
		key(2,0,bb::army,"Chọn quân");
		key(3,0,bb::home,"Nhà chính");
		key(4,0,bb::clear,"Bỏ chọn");
	}
	if (mobile_panel) key(4,1,bb::back,"Quay lại");
	switch (mobile_panel) {
	case bb::build_menu: {
		info = "Chọn công trình rồi chạm đất trống để xây";
		struct Choice { int action; EntityType type; const char *name; };
		const Choice choices[] = {
			{bb::house, EntityType::house, "Nhà ở"}, {bb::barracks, EntityType::barracks, "Nhà lính"},
			{bb::granary, EntityType::granary, "Kho lương"}, {bb::storage, EntityType::storage_pit, "Kho chứa"}
		};
		const ImageSet &icons = e->assets->anim_at(aoe::io::DrsId::gif_building_icons);
		for (int i=0; i<4; ++i) {
			const auto &choice = choices[i];
			const auto &data = entity_info.at((unsigned)choice.type);
			const auto &icon = e->assets->at(icons.try_at(player_index(), data.icon));
			const float x = start + cell*i, y = dock_y + 30*u, w = cell - 7*u;
			bool active = place_type == (int)choice.type;
			button(choice.action, x, y, w, 110*u, "", active);
			float factor = std::min(58*u/icon.bnds.h, (w-8*u)/icon.bnds.w);
			image(icon, x+(w-icon.bnds.w*factor)/2, y+5*u, factor);
			centered(x,y+64*u,w,22*u,choice.name,18,ivory);
			centered(x,y+86*u,w,20*u,std::to_string(data.cost.wood)+" gỗ",16,
				p.res.can_afford(data.cost) ? gold : IM_COL32(255,138,105,255));
		}
		key(4,0,bb::clear,"Bỏ chọn");
		break;
	}
	case bb::gather_menu:
		key(0,1,bb::wood,"Chặt gỗ"); key(1,1,bb::food,"Hái quả");
		key(2,1,bb::gold,"Đào vàng"); key(3,1,bb::stone,"Đào đá");
		break;
	case bb::tech_menu: {
		Resources a = dev.cost(false), g = dev.cost(true);
		auto n = [](int v) {return std::to_string(v);};
		if (!dev.seconds) {
			info = dev.age == 4 ? "Đời tối đa" : "Lên đời   " + n(a.food)+" thực  "+n(a.wood)+" gỗ"+(a.gold ? "  "+n(a.gold)+" vàng" : "")+(a.stone ? "  "+n(a.stone)+" đá" : "");
			info += dev.available(true) ? "     ·     Trang bị   "+n(g.gold)+" vàng  "+n(g.stone)+" đá" : "     ·     Trang bị tối đa cho đời này";
		}
		button(bb::advance,start,dock_y+88*u,2*cell-7*u,52*u,"Lên đời",dev.available(false));
		button(bb::equip,start+2*cell,dock_y+88*u,2*cell-7*u,52*u,"Nâng trang bị",dev.available(true));
		break;
	}
	case bb::leave_menu:
		info = "Về màn hình chính sẽ kết thúc trận này";
		button(bb::quit,start,dock_y+88*u,4*cell-7*u,52*u,"Kết thúc trận và về menu",true);
		break;
	default:
		key(0,1,bb::train_worker,"Xin dân 50"); key(1,1,bb::train_soldier,"Xin lính 50");
		key(2,1,bb::build_menu,"Xây nhà"); key(3,1,bb::gather_menu,"Khai thác");
		key(4,1,bb::tech_menu,"Nâng cấp",dev.seconds);
	}
	centered(start,dock_y,width,29*u,info,16,gold);
	std::string hint;
	if (bb::selection_armed()) hint = "Kéo một vùng để chọn dân";
	if (place_type >= 0) hint = "Chạm đất trống để đặt nhà";
	if (!feedback.empty() && (Sint32)(feedback_until-SDL_GetTicks()) > 0) hint = feedback;
	if (!hint.empty()) {
		float w = std::min(W-20*u, font->CalcTextSizeA(19*u,1e6f,0,hint.c_str()).x+40*u);
		dl->AddRectFilled(ImVec2((W-w)/2,top_h+9*u), ImVec2((W+w)/2,top_h+48*u), IM_COL32(22,17,12,225),6*u);
		centered((W-w)/2,top_h+9*u,w,39*u,hint,19,ivory);
	}
	if (e->cv.gameover) str_scream(e->cv.victory ? "CHIẾN THẮNG" : "THẤT BẠI");
	else if (paused) str_scream("TẠM DỪNG");
}

} } // namespace aoe::ui
