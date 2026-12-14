#include "gfx.hpp"
#ifdef BB_IOS
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <memory>
#endif

#include <climits>

#define STB_RECT_PACK_IMPLEMENTATION
#include "stb_rect_pack.h"

#include <tracy/Tracy.hpp>

namespace aoe {
namespace gfx {

ImageRef::ImageRef(IdPoolRef ref, const SDL_Rect &bnds, SDL_Surface *surf, int hotspot_x, int hotspot_y) : ImageRef(ref, bnds, surf, hotspot_x, hotspot_y, 0.0f, 1.0f, 0.0f, 1.0f) {}

ImageRef::ImageRef(IdPoolRef ref, const SDL_Rect &bnds, SDL_Surface *surf, const std::vector<std::pair<int, int>> &mask, int hotspot_x, int hotspot_y) : ImageRef(ref, bnds, surf, mask, hotspot_x, hotspot_y, 0.0f, 1.0f, 0.0f, 1.0f) {}

ImageRef::ImageRef(IdPoolRef ref, const SDL_Rect &bnds, SDL_Surface *surf, int hotspot_x, int hotspot_y, GLfloat s0, GLfloat t0, GLfloat s1, GLfloat t1)
	: ref(ref), bnds(bnds)
	, hotspot_x(hotspot_x), hotspot_y(hotspot_y), mask(), s0(s0), t0(t0), s1(s1), t1(t1), surf(surf) {}

ImageRef::ImageRef(IdPoolRef ref, const SDL_Rect &bnds, SDL_Surface *surf, const std::vector<std::pair<int, int>> &mask, int hotspot_x, int hotspot_y, GLfloat s0, GLfloat t0, GLfloat s1, GLfloat t1)
	: ref(ref), bnds(bnds)
	, hotspot_x(hotspot_x), hotspot_y(hotspot_y), mask(mask), s0(s0), t0(t0), s1(s1), t1(t1), surf(surf) {}

ImagePacker::ImagePacker(unsigned sheet) : sheet(sheet), images() {}

IdPoolRef ImagePacker::add_img(int hotspot_x, int hotspot_y, SDL_Surface *surf) {
	std::vector<std::pair<int, int>> m;
	return add_img(hotspot_x, hotspot_y, surf, m);
}

IdPoolRef ImagePacker::add_img(int hotspot_x, int hotspot_y, SDL_Surface *surf, const std::vector<std::pair<int,int>> &mask) {
	ZoneScoped;

	assert(surf->w >= 0 && surf->h >= 0);
	unsigned w = surf->w, h = surf->h;

	if (w > UINT16_MAX || h > UINT16_MAX)
		throw std::runtime_error("image too big");

	auto ins = images.emplace(SDL_Rect{ 0, 0, 0, 0 }, surf, mask, hotspot_x, hotspot_y);
	if (!ins.second)
		throw std::runtime_error("cannot add image");

	IdPoolRef id=ins.first->first;
	id.first|=sheet;
	return id;
}

Tileset ImagePacker::collect(int w, int h) {
	ZoneScoped;

	if (w < 1 || h < 1)
		throw std::runtime_error("dimensions must be positive");

	// limit pack size to stbrp limits
	int max_size = std::min(STBRP__MAXVAL, INT_MAX);

	if (w > max_size || h > max_size)
		throw std::runtime_error("target texture too big");

	stbrp_context ctx{ 0 };

	std::vector<IdPoolRef> id_to_ref; // keep track of refs
	std::vector<stbrp_rect> rects;

	rects.reserve(w);

	// add all rects to be packed
	for (auto kv : images) {
		ImageRef &ref = kv.second;
		stbrp_rect rect{ id_to_ref.size(), ref.surf->w, ref.surf->h, 0, 0, 0 };
		rects.push_back(rect);
		id_to_ref.emplace_back(kv.first);
	}
#ifdef BB_IOS
	std::map<SDL_Surface*, std::unique_ptr<SDL_Surface, decltype(&SDL_FreeSurface)>> bb_scaled;
	auto bb_make_scaled = [](SDL_Surface *src, int nw, int nh) {
		std::unique_ptr<SDL_Surface, decltype(&SDL_FreeSurface)> conv(SDL_ConvertSurfaceFormat(src, SDL_PIXELFORMAT_RGBA32, 0), SDL_FreeSurface);
		std::unique_ptr<SDL_Surface, decltype(&SDL_FreeSurface)> dst(SDL_CreateRGBSurfaceWithFormat(0, nw, nh, 32, SDL_PIXELFORMAT_RGBA32), SDL_FreeSurface);
		if (!conv || !dst) return std::unique_ptr<SDL_Surface, decltype(&SDL_FreeSurface)>(nullptr, SDL_FreeSurface);
		SDL_SetSurfaceBlendMode(conv.get(), SDL_BLENDMODE_NONE);
		SDL_BlitScaled(conv.get(), nullptr, dst.get(), nullptr);
		return dst;
	};
	double bb_big_scale = 1.0;
	auto is_big = [](int sw, int sh) { return sw >= 600 || sh >= 400; };
	{
		long long total = 0, big = 0;
		for (auto &r : rects) { long long a = (long long)r.w * r.h; total += a; if (is_big(r.w, r.h)) big += a; }
		long long budget = (long long)(0.7 * (double)w * (double)h);
		if (total > budget && big > 0) {
			double f = std::sqrt(std::max(0.02, (double)(budget - (total - big)) / (double)big));
			f = std::min(1.0, std::max(0.2, f));
			bb_big_scale = f;
			fprintf(stderr, "[ios] atlas %dx%d: %lld px > %lld, large images scaled by %.2f\n", w, h, total, budget, f);
			for (auto &r : rects) {
				if (!is_big(r.w, r.h)) continue;
				SDL_Surface *src = images.at(id_to_ref[r.id]).surf;
				r.w = std::max(1, (int)(src->w * f));
				r.h = std::max(1, (int)(src->h * f));
			}
		}
	}
#endif

	{
		ZoneScopedN("pack");
		auto try_pack = [&]() {
			std::vector<stbrp_node> nodes(w);
			stbrp_init_target(&ctx, w, h, nodes.data(), nodes.size());
			stbrp_setup_heuristic(&ctx, STBRP_HEURISTIC_Skyline_BF_sortHeight);
			stbrp_setup_allow_out_of_mem(&ctx, 0);
			return stbrp_pack_rects(&ctx, rects.data(), rects.size()) != 0;
		};

		bool packed = try_pack();
#ifdef BB_IOS
		for (double s : { 0.88, 0.78, 0.68, 0.58 }) {
			if (packed) break;
			for (auto &r : rects) {
				SDL_Surface *src = images.at(id_to_ref[r.id]).surf;
				double eff = is_big(src->w, src->h) ? std::min(bb_big_scale, s) : s;
				r.w = std::max(1, (int)(src->w * eff));
				r.h = std::max(1, (int)(src->h * eff));
				r.was_packed = 0;
			}
			packed = try_pack();
			if (packed)
				fprintf(stderr, "[ios] atlas %dx%d fallback: scaled sprites by %.2f to fit\n", w, h, s);
		}
		if (packed) {
			for (auto &r : rects) {
				SDL_Surface *src = images.at(id_to_ref[r.id]).surf;
				if (r.w == src->w && r.h == src->h) continue;
				if (auto dst = bb_make_scaled(src, r.w, r.h))
					bb_scaled.emplace(src, std::move(dst));
			}
		}
#endif
		if (!packed)
			throw std::runtime_error("cannot fit images in texture");
	}

	Tileset ts;

	{
		ZoneScopedN("resize");
		w = h = 0;

		// adjust w and h to ensure all images are inclosed in a minimal rectangle
		for (stbrp_rect &r : rects) {
			w = std::max<unsigned>(w, r.x + r.w);
			h = std::max<unsigned>(h, r.y + r.h);
		}
	}

	{
		ZoneScopedN("restore refs");
		// traverse result to restore refs
		for (size_t i = 0; i < rects.size(); ++i) {
			stbrp_rect &r = rects[i];

			// compute texture coordinates
			GLfloat s0 = (GLfloat)r.x / w, t0 = (GLfloat)r.y / h;
			GLfloat s1 = (GLfloat)(r.x + r.w) / w, t1 = (GLfloat)(r.y + r.h) / h;

			const ImageRef &ref = images.at(id_to_ref[i]);
			IdPoolRef key=id_to_ref[i];
			key.first|=sheet;

			#ifdef BB_IOS
			ts.imgs.emplace(key, SDL_Rect{ r.x, r.y, ref.surf->w, ref.surf->h }, nullptr,
#else
			ts.imgs.emplace(key, SDL_Rect{ r.x, r.y, r.w, r.h }, nullptr,
#endif
				 ref.mask, ref.hotspot_x, ref.hotspot_y, s0, t0, s1, t1);
		}
	}

	{
		ZoneScopedN("copy");
		ts.surf.reset(SDL_CreateRGBSurfaceWithFormat(0, w, h, 32, SDL_PIXELFORMAT_RGBA32));

		std::unique_ptr<SDL_Surface, decltype(&SDL_FreeSurface)> tmp(nullptr, SDL_FreeSurface);

		// traverse again to copy data to big surface
		for (const ImageRef &r : ts.imgs) {
			IdPoolRef key=r.ref;
			key.first&=~sheet;
			SDL_Surface *surf = images.at(key).surf;
#ifdef BB_IOS
			auto bb_it = bb_scaled.find(surf);
			if (bb_it != bb_scaled.end())
				surf = bb_it->second.get();
#endif
			tmp.reset(SDL_ConvertSurfaceFormat(surf, SDL_PIXELFORMAT_RGBA32, 0));
			if (!tmp)
				throw std::runtime_error("cannot convert image");

			uint32_t *pixels1 = (uint32_t*)ts.surf->pixels;
			const uint32_t *pixels0 = (const uint32_t*)tmp->pixels;

			int p1 = ts.surf->pitch >> 2, p0 = tmp->pitch >> 2;

			// copy data
			for (int y0 = 0, y1 = r.bnds.y, h = tmp->h; y0 < h; ++y0, ++y1)
				memcpy(&pixels1[y1 * p1 + r.bnds.x], &pixels0[y0 * p0], 4 * tmp->w);
		}
	}

	return ts;
}

}
}
