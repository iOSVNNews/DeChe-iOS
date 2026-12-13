#include "gfx.hpp"

#include <cassert>
#include <stdexcept>
#include <tracy/Tracy.hpp>

namespace aoe {
namespace gfx {

Tileset::Tileset() : imgs(), surf(nullptr, SDL_FreeSurface), w(0), h(0) {}

void Tileset::write(GLuint tex) {
	ZoneScoped;
	assert(surf.get());

	w = surf->w;
	h = surf->h;

	{
		ZoneScopedN("prepare");
		glBindTexture(GL_TEXTURE_2D, tex); // set the texture wrapping parameters
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);	// set texture wrapping to GL_REPEAT (default wrapping method)
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
		// set texture filtering parameters
#ifdef BB_IOS
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
#else
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
#endif
	}

	// The atlas is already RGBA32. Upload its storage directly so the
	// phone does not need a second full-size copy during startup.
	if (surf->pitch!=surf->w*4) throw std::runtime_error("Unexpected atlas pitch");
	glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,w,h,0,GL_RGBA,GL_UNSIGNED_BYTE,surf->pixels);
	surf.reset();
}

}
}
