#include "../server.hpp"
#include "repair.hpp"
#include "carcass.hpp"
#include <algorithm>
#include <cmath>
#include <queue>

namespace aoe {

bool WorldView::walkable(int x, int y, bool boat, unsigned playerid) {
	auto &t = w.t;
	if (x<0 || y<0 || x>=int(t.w) || y>=int(t.h) || t.is_obstructed(x,y)) return false;
	if (!boat && playerid != 0 && !w.gate_owners.empty()) {
		unsigned gpid = w.gate_owners[size_t(y) * t.w + x];
		if (gpid && (!is_allied(playerid, gpid) || !is_allied(gpid, playerid))) return false;
	}
	if (boat) return is_water(Terrain::tile_type(t.tile_at(x,y)));
	if (!w.pc_tiles.empty()) {
		auto id=w.pc_tiles[y*t.w+x];
		if (id==4) return true; // ford
		if (id==14 || id==16) return false;
	}
	return !is_water(Terrain::tile_type(t.tile_at(x,y)));
}

// Rebuild only after the obstacle layout changes. Avoid repeated searches
// across an entire island for an unreachable resource or raid destination.
bool WorldView::reachable(float x, float y, const Entity &target) {
	int width=w.t.w, height=w.t.h;
	auto &regions=w.land_regions;
	if (regions.empty()) {
		regions.assign(width*height,0);
		std::vector<int> open;
		for (int i=0;i<width*height;++i) {
			if (regions[i] || !walkable(i%width,i/width)) continue;
			regions[i]=i+1;
			open.push_back(i);
			while (!open.empty()) {
				int p=open.back();
				open.pop_back();
				auto push=[&](int xx,int yy) {
					if (!walkable(xx,yy)) return;
					int next=yy*width+xx;
					if (regions[next]) return;
					regions[next]=i+1;
					open.push_back(next);
				};
				push(p%width-1,p/width);
				push(p%width+1,p/width);
				push(p%width,p/width-1);
				push(p%width,p/width+1);
			}
		}
	}
	int ix=int(std::round(x)), iy=int(std::round(y));
	if (ix<0 || ix>=width || iy<0 || iy>=height) return false;
	int home=regions[iy*width+ix];
	if (!home) return true; // Can still step off a newly occupied tile.
	int size=target.is_building() ? int(entity_info.at((unsigned)target.type).size) : 1;
	int left=int(std::round(target.x))-size/2, top=int(std::round(target.y))-size/2;
	auto same=[&](int xx,int yy) {
		return xx>=0 && yy>=0 && xx<width && yy<height && regions[yy*width+xx]==home;
	};
	if (target.type == EntityType::transport_boat) {
		for (int dy = -2; dy <= 2; ++dy)
			for (int dx = -2; dx <= 2; ++dx)
				if (same(left + dx, top + dy)) return true;
		return false;
	}
	if (!target.is_building() && !is_resource(target.type)) return same(left,top);
	if (is_carcass(target.type)) {
		if (within_meat_reach(x-target.x, y-target.y)) return true;
		for (int yy=top-1; yy<=top+1; ++yy)
			for (int xx=left-1; xx<=left+1; ++xx)
				if (within_meat_reach(xx-target.x, yy-target.y) && same(xx,yy)) return true;
		return false;
	}
	if (is_live_animal(target.type) && same(left, top)) return true;
	for (int i=0;i<size;++i)
		if (same(left+i,top-1) || same(left+i,top+size) || same(left-1,top+i) || same(left+size,top+i)) return true;
	if (!target.is_building() && is_resource(target.type)) {
		for (int dy : {-1, 1})
			for (int dx : {-1, 1})
				if (same(left + dx, top + dy)) return true;
	}
	return false;
}

// A nearer dock may be across a land bridge. Test the water route without
// changing the ship's active order or the resource it is returning to.
bool WorldView::can_dock(const Entity &ship, const Entity &dock) {
	if (ship.in_range(dock)) return true;
	Entity probe(ship.ref,ship.type,ship.playerid,ship.x,ship.y);
	probe.target_x=dock.x;
	probe.target_y=dock.y;
	return route(probe,&dock);
}

// A* on the simulation grid. Stop on the perimeter of a work site. Never
// enter a blocked diagonal via two touching corners. Store steps in reverse.
bool WorldView::route(Entity &u, const Entity *target) {
	const int width=w.t.w, height=w.t.h;
	const int x0=std::clamp(int(std::round(u.x)),0,width-1);
	const int y0=std::clamp(int(std::round(u.y)),0,height-1);
	int gx=int(std::round(u.target_x)), gy=int(std::round(u.target_y));
	if (gx<0 || gx>=width || gy<0 || gy>=height) return false;
	auto pass = [&](int x,int y){ return walkable(x,y,is_boat(u.type),u.playerid); };
	auto step = [&](int x,int y,int xx,int yy) {
		return pass(xx,yy) && (x==xx || y==yy || (pass(x,yy) && pass(xx,y)));
	};
	if (gx==u.goal_x && gy==u.goal_y && !u.route.empty()) {
		auto [x,y]=u.route.back();
		if (step(x0,y0,x,y)) return true;
	}
	u.goal_x=gx;
	u.goal_y=gy;
	u.route.clear();
	int size=target && target->is_building() ? int(entity_info.at((unsigned)target->type).size) : 1;
	int left=gx-size/2, top=gy-size/2;
	int reach=target && (target->is_building() || is_resource(target->type)) ? 1 : 0;
	if (!target && !pass(gx,gy)) reach=1;
	if (target && !u.delivering()) {
		// Plot a path to the patient, not to the edge of the priest's conversion
		// radius. in_range stops movement as soon as the actual positions touch.
		if (!is_conversion_unit(u.type) || !u.can_heal(*target, is_allied(u.playerid, target->playerid)))
			reach = std::max(reach, int(u.attack_range(target)));
		if (u.can_board(*target)) reach = std::max(reach, 2);
		if (u.can_trade(*target)) reach = std::max(reach, 1);
	}
	auto estimate = [&](int x,int y) {
		int dx=std::max({left-x, x-left-size+1,0}), dy=std::max({top-y,y-top-size+1,0});
		// Shoreline work stops on walkable land, not on the water tile
		// or at the transport's longer boarding radius.
		if (target && repair::ordered(u))
			return repair::adjacent(x, y, *target) ? 0 : std::max(1, 10 * std::max(dx, dy) - 15);
		// A fleeing animal may die between tiles. A rounded perimeter
		// is not necessarily close enough to collect meat.
		if (target && is_huntable(target->type)) {
			const bool close = is_carcass(target->type) && is_worker(u.type)
				? within_meat_reach(x-target->x, y-target->y)
				: std::hypot(x-target->x, y-target->y) <= std::max(1.01f,float(reach));
			return close ? 0 : std::max(1,10*std::max(dx,dy)+4*std::min(dx,dy)-10*reach);
		}
		if (target && u.can_trade(*target) && std::max(dx, dy) <= 1) return 0;
		return dx+dy<=reach ? 0 : std::max(1,10*std::max(dx,dy)+4*std::min(dx,dy)-10*reach);
	};
	struct Node {
		int pos, cost, score;
		bool operator<(const Node &b) const {
			return score==b.score ? cost<b.cost : score>b.score;
		}
	};
	std::priority_queue<Node> open;
	int start=y0*width+x0;
	std::vector<int> costs(width*height, -1), parent(width*height);
	costs[start]=0;
	open.push({start,0,estimate(x0,y0)});
	while (!open.empty()) {
		Node n=open.top();
		open.pop();
		if (costs[n.pos]!=n.cost) continue;
		int x=n.pos%width, y=n.pos/width;
		if (!estimate(x,y)) {
			for (int p=n.pos; p!=start; p=parent[p]) u.route.emplace_back(p%width,p/width);
			if (u.route.empty()) u.route.emplace_back(x,y);
			return true;
		}
		for (int j=-1;j<=1;++j) for (int i=-1;i<=1;++i) {
			if ((!i && !j) || !step(x,y,x+i,y+j)) continue;
			int p=(y+j)*width+x+i, cost=n.cost+(i && j ? 14 : 10);
			if (costs[p]>=0 && costs[p]<=cost) continue;
			costs[p]=cost;
			parent[p]=n.pos;
			open.push({p,cost,cost+estimate(x+i,y+j)});
		}
	}
	return false;
}

} // namespace aoe
