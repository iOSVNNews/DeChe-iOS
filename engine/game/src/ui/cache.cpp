#include "../ui.hpp"

#include "../debug.hpp"
#include "../engine.hpp"

namespace aoe {

namespace ui {

ImDrawList *bkg = nullptr;
ImGuiIO *gui = nullptr;
ImGuiViewport *vp = nullptr;

UICache::UICache()
	: civs(), e(nullptr), entities(), entities_deceased(), particles(), selected(), display_area()
	, left(0), top(0), scale(1)
	, btnsel()
	, t_imgs()
	, fd(), fd2(ImGuiFileBrowserFlags_EnterNewFilename)
	, scn(), scn_edit(), scn_game(), mem(), gmb_top(), gmb_bottom()
	, select_started(false), multi_select(false), btn_left(false)
	, build_menu(-1), start_x(0), start_y(0), state(HudState::start) {}

static constexpr bool point_in_rect(float x, float y, const SDL_Rect &rect)
{
	return x >= rect.x && y >= rect.y && x < rect.x + rect.w && y < rect.y + rect.h;
}

unsigned UICache::player_index() const {
	return e->cv.playerindex;
}

void UICache::mouse_left_process() {
	ZoneScoped;

	ImGuiIO &io = ImGui::GetIO();

	bool old = btn_left;
	btn_left = io.MouseDown[0];

	float dx = 0, dy = 0;

	if (select_started) {
		dx = start_x - io.MousePos.x;
		dy = start_y - io.MousePos.y;
	}

	if (fabs(dx) > 3 || fabs(dy) > 3)
		multi_select = true;

	// stop if not changed
	if (old == btn_left || io.MouseDownDuration[0] > 0.0f)
		return;

	// ignore selecting units when mouse is on bottom hud area
	if (point_in_rect(io.MousePos.x, io.MousePos.y, gmb_bottom))
		return;

	if (io.MouseDown[0]) {
		select_started = true;
		multi_select = false;
		start_x = io.MousePos.x;
		start_y = io.MousePos.y;
		return;
	}

	bool select_area = multi_select;
	multi_select = select_started = false;

	ImGuiViewport *vp = ImGui::GetMainViewport();

	if (!select_area && (point_in_rect(io.MousePos.x, io.MousePos.y, gmb_top) || point_in_rect(io.MousePos.x, io.MousePos.y, gmb_bottom)))
		return;

	build_menu = -1;

	if (select_area) {
		SDL_Rect area;

		area.x = (int)std::min(start_x, io.MousePos.x);
		area.y = (int)std::min(start_y, io.MousePos.y);
		area.w = (int)std::max(start_x, io.MousePos.x) - area.x;
		area.h = (int)std::max(start_y, io.MousePos.y) - area.y;

		collect(this->selected, area);
	} else {
		if (place_type >= 0) {
			place_building(io.MousePos.x, io.MousePos.y);
			return;
		}
#ifdef BB_IOS
		{
			std::vector<IdPoolRef> hit;
			collect(hit, io.MousePos.x, io.MousePos.y);
			Entity *he = hit.empty() ? nullptr : e->gv.try_get(hit.front());
			bool own_unit_hit = he && he->playerid == player_index() && !is_building(he->type) && !is_resource(he->type);
			bool own_units_selected = false;
			for (IdPoolRef r : this->selected) {
				Entity *se = e->gv.try_get(r);
				if (se && se->playerid == player_index() && !is_building(se->type) && !is_resource(se->type)) { own_units_selected = true; break; }
			}
			if (own_units_selected && !own_unit_hit) {
				command_at(io.MousePos.x, io.MousePos.y);
				return;
			}
		}
#endif
		collect(this->selected, io.MousePos.x, io.MousePos.y);
	}

	if (this->selected.empty())
		return;

	if (select_area) {
		// filter all non controllable entities
		bool has_units = false, has_buildings = false;

		for (auto it = this->selected.begin(); it != this->selected.end();) {
			IdPoolRef ref = *it;
			Entity *ent = e->gv.try_get(ref);

			if (!ent || player_index() != ent->playerid) {
				it = this->selected.erase(it);
				continue;
			}

			if (is_building(ent->type))
				has_buildings = true;
			else if (!is_resource(ent->type))
				has_units = true;

			++it;
		}

		// prefer selecting units over buildings
		if (has_units) {
			for (auto it = this->selected.begin(); it != this->selected.end();) {
				IdPoolRef ref = *it;
				Entity *ent = e->gv.try_get(ref);

				if (is_building(ent->type))
					it = this->selected.erase(it);
				else
					++it;
			}
		} else if (has_buildings) {
			for (auto it = this->selected.begin(); it != this->selected.end();) {
				IdPoolRef ref = *it;
				Entity *ent = e->gv.try_get(ref);

				if (!is_building(ent->type))
					it = this->selected.erase(it);
				else
					++it;
			}
		}

		if (this->selected.empty())
			return;
	} else {
		this->selected.resize(1);
	}

	IdPoolRef ref = *this->selected.begin();
	Entity *ent = e->gv.try_get(ref);
	assert(ent);

	SfxId sfx = SfxId::ui_click;

	if (ent) {
		switch (ent->type) {
		case EntityType::town_center:
			sfx = SfxId::towncenter;
			break;
		case EntityType::barracks:
			sfx = SfxId::barracks;
			break;
		case EntityType::villager:
		case EntityType::melee1:
		case EntityType::priest:
			sfx = SfxId::villager_random;
			break;
		}
	}

	// only play if valid and we can control the entity
	if (sfx != SfxId::ui_click && player_index() == ent->playerid)
		e->sfx.play_sfx(sfx);
}

#ifdef BB_IOS
bool UICache::bb_action(int action) {
	if (action == 4) { selected.clear(); build_menu = -1; place_type = -1; return true; }
	if (action >= 8 && action <= 13) {
		const Entity *worker = nullptr, *building = nullptr;
		EntityType train = action == 8 ? EntityType::villager : EntityType::melee1;
		EntityType producer = action == 8 ? EntityType::town_center : EntityType::barracks;
		for (IdPoolRef ref : selected) {
			Entity *unit = e->gv.try_get(ref);
			if (unit && unit->playerid == player_index() && unit->is_alive() && is_worker(unit->type)) { worker = unit; break; }
		}
		for (const Entity &unit : e->gv.entities) {
			if (unit.playerid != player_index() || !unit.is_alive()) continue;
			if (!worker && is_worker(unit.type)) worker = &unit;
			if (!building && unit.type == producer && !unit.is_constructing()) building = &unit;
		}
		if (action <= 9) {
			if (!building || !e->gv.players.at(player_index()).res.can_afford(entity_info.at((unsigned)train).cost)) {
				e->add_chat_text(!building ? "Cần xây nhà sản xuất phù hợp trước." : "Cần ít nhất 50 thực để luyện thêm.");
				e->sfx.play_sfx(SfxId::invalid_select);
				return false;
			}
			e->client->entity_train(building->ref, train);
			e->sfx.play_sfx(SfxId::hud_click);
			return true;
		}
		if (!worker) { e->add_chat_text("Cần có dân để làm việc này."); e->sfx.play_sfx(SfxId::invalid_select); return false; }
		selected = {worker->ref};
		build_menu = -1;
		if (action <= 11) {
			EntityType type = action == 10 ? EntityType::house : EntityType::barracks;
			if (!e->gv.players.at(player_index()).res.can_afford(entity_info.at((unsigned)type).cost)) {
				e->add_chat_text("Chưa đủ gỗ để xây nhà này.");
				e->sfx.play_sfx(SfxId::invalid_select);
				return false;
			}
			place_type = (int)type;
			e->add_chat_text("Chạm ô trống trên bản đồ để đặt nhà.");
			return true;
		}
		const Entity *resource = nullptr;
		float best = 1e20f;
		for (const Entity &unit : e->gv.entities) {
			if (!unit.is_alive() || !(action == 12 ? is_tree(unit.type) : unit.type == EntityType::berries)) continue;
			float dx = unit.x - worker->x, dy = unit.y - worker->y;
			if (dx * dx + dy * dy < best) { best = dx * dx + dy * dy; resource = &unit; }
		}
		if (!resource) return false;
		place_type = -1;
		e->client->entity_infer(worker->ref, resource->ref);
		e->sfx.play_sfx(SfxId::hud_click);
		return true;
	}
	std::vector<IdPoolRef> pick;
	const Entity *focus = nullptr;
	for (const Entity &ent : e->gv.entities) {
		if (ent.playerid != player_index() || !ent.is_alive() || is_resource(ent.type))
			continue;
		bool take = false;
		switch (action) {
		case 1: take = is_worker(ent.type) && ent.state == EntityState::alive; break;
		case 2: case 7: take = ent.is_type(EntityType::town_center); break;
		case 3: take = !is_building(ent.type) && !is_worker(ent.type); break;
		}
		if (!take)
			continue;
		if (!focus)
			focus = &ent;
		pick.emplace_back(ent.ref);
		if (action == 2 || action == 7)
			break;
	}
	if (!focus) {
		if (action != 7)
			e->sfx.play_sfx(SfxId::invalid_select);
		return false;
	}
	if (action != 7) {
		selected = pick;
		build_menu = -1;
		e->sfx.play_sfx(action == 2 ? SfxId::towncenter : SfxId::villager_random);
	}
	// centre the camera on it
	ImGuiViewport *vp = ImGui::GetMainViewport();
	int h = e->gv.t.h_at((int)focus->x, (int)focus->y);
	ImVec2 p(e->tilepos(focus->x, focus->y, left, top, h));
	e->cam_x += p.x - (vp->WorkPos.x + vp->WorkSize.x / 2);
	e->cam_y += p.y - (vp->WorkPos.y + vp->WorkSize.y / 2);
	return true;
}
#endif

bool UICache::tile_at(float mx, float my, int &tx, int &ty) {
	// pick the tile whose diamond is closest to the point (the overlay
	// images of mixed tiles have holes, so their masks are not reliable)
	float best = 1.15f;
	bool found = false;

	for (VisualTile &vt : display_area) {
		float hw = vt.bnds.w * 0.5f, hh = vt.bnds.h * 0.5f;
		if (hw < 1 || hh < 1)
			continue;
		float cx = vt.bnds.x + hw, cy = vt.bnds.y + hh;
		float d = fabsf(mx - cx) / hw + fabsf(my - cy) / hh;
		if (d < best) {
			best = d;
			tx = vt.tx;
			ty = vt.ty;
			found = true;
		}
	}

	return found;
}

void UICache::place_building(float mx, float my) {
	EntityType type = (EntityType)place_type;
	int tx, ty;

	if (!tile_at(mx, my, tx, ty)) {
		e->sfx.play_sfx(SfxId::invalid_select);
		return;
	}

	// same rules as the server, so a bad spot gets a "no" sound right away
	{
		const EntityInfo &bi = entity_info.at((unsigned)type);
		int s = (int)bi.size;
		int x0 = tx - s / 2, y0 = ty - s / 2, x1 = tx + s / 2 + 1, y1 = ty + s / 2 + 1;
		bool ok = x0 >= 1 && y0 >= 1 && x1 < (int)e->gv.t.w && y1 < (int)e->gv.t.h;

		for (int yy = y0; ok && yy < y1; ++yy)
			for (int xx = x0; ok && xx < x1; ++xx)
				if (is_water(Terrain::tile_type(e->gv.t.tile_at(xx, yy))))
					ok = false;

		for (const Entity &o : e->gv.entities) {
			if (!ok)
				break;
			if (!o.is_alive())
				continue;
			if (is_resource(o.type) && o.x >= x0 && o.x < x1 && o.y >= y0 && o.y < y1)
				ok = false;
			if (is_building(o.type)) {
				int os = (int)entity_info.at((unsigned)o.type).size;
				int ox0 = (int)o.x - os / 2, oy0 = (int)o.y - os / 2, ox1 = (int)o.x + os / 2 + 1, oy1 = (int)o.y + os / 2 + 1;
				if (x0 < ox1 && ox0 < x1 && y0 < oy1 && oy0 < y1)
					ok = false;
			}
		}

		if (!ok) {
			e->sfx.play_sfx(SfxId::invalid_select);
			return;
		}
	}

	bool sent = false;
	for (IdPoolRef r : selected) {
		Entity *w = e->gv.try_get(r);
		if (!w || w->playerid != player_index() || !is_worker(w->type))
			continue;

		e->client->entity_build(w->ref, type, (unsigned)tx, (unsigned)ty);
		sent = true;
	}

	if (!sent) {
		e->sfx.play_sfx(SfxId::invalid_select);
		return;
	}

	e->sfx.play_sfx(SfxId::hud_click);
	place_type = -1;
	build_menu = -1;
}

void UICache::mouse_right_process() {
	ZoneScoped;

	ImGuiIO &io = ImGui::GetIO();

	if (!(io.MouseDown[1] && io.MouseDownDuration[1] <= 0.0f))
		return;

	command_at(io.MousePos.x, io.MousePos.y);
}

void UICache::command_at(float mx, float my) {
	if (selected.empty())
		return;

	// find visual tile
	Assets &a = *e->assets.get();
	const gfx::ImageRef &t0 = a.at(t_imgs[0].imgs[0]);
	const gfx::ImageRef &t1 = a.at(t_imgs[1].imgs[0]);
	const gfx::ImageRef &t2 = a.at(t_imgs[2].imgs[0]);
	const gfx::ImageRef &t3 = a.at(t_imgs[3].imgs[0]);

	const gfx::ImageRef tt[] = { t0, t1, t2, t3 };
	GameView &gv = e->gv;

	ImGuiViewport *vp = ImGui::GetMainViewport();

	//printf("right click at %.2f,%.2f\n", mx, my);

	if (!selected.empty()) {
		std::vector<IdPoolRef> targets;
		collect(targets, mx, my);

		if (!targets.empty()) {
			IdPoolRef t = targets.front();

			for (IdPoolRef r : selected) {
				Entity &ent = e->gv.get(r);
				e->client->entity_infer(ent.ref, t);
			}

			return;
		}
	}

	// no entities found to interact with, search tiles
	for (VisualTile &vt : display_area) {
		if (mx >= vt.bnds.x && mx < vt.bnds.x + vt.bnds.w && my >= vt.bnds.y && my < vt.bnds.y + vt.bnds.h) {
			// get actual image
			uint8_t id = gv.t.tile_at(vt.tx, vt.ty);
			uint8_t h = gv.t.h_at(vt.tx, vt.ty);
			if (!id) {
				// TODO does not work yet :/
				// unexplored tiles should still be clickable
				// use dummy id, which may be sligthly inaccurate
				id = 0;
				continue;
			}

			const gfx::ImageRef &r = imgtile(id);

			int y = (int)(my - vt.bnds.y);

			// ignore if out of range
			if (y < 0 || y >= r.mask.size())
				continue;

			auto row = r.mask.at(y);
			int x = (int)(mx - vt.bnds.x);

			// ignore if point not on line
			if (x < row.first || x >= row.second)
				continue;

			// TODO determine precise value, now we always use tile's center
			//printf("clicked on %d,%d\n", vt.tx, vt.ty);

			for (IdPoolRef ref : selected) {
				Entity *ent = e->gv.try_get(ref);
				if (!ent)
					continue;

				e->client->entity_move(ent->ref, vt.tx, vt.ty);
			}
			return;
		}
	}

	//printf("nothing selected\n");
}

}

}
