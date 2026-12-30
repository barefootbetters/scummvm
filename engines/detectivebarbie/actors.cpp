/* ScummVM - Graphic Adventure Engine
 *
 * ScummVM is the legal property of its developers, whose names
 * are too numerous to list here. Please refer to the COPYRIGHT
 * file distributed with this source distribution.
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 *
 */

#include "common/system.h"
#include "common/textconsole.h"
#include "detectivebarbie/detectivebarbie.h"

namespace DetectiveBarbie {

void Actor::show(int table) {
	pos = table;
	mask = nullptr;
	if (sprites->isPalette(pos)) {
		palette = sprites->palette(pos);
		pos = sprites->next(pos);
	}
}

bool Actor::step() {
	const int was = pos;
	mask = nullptr;
	pos = sprites->next(pos);
	return pos != was;
}

const byte *Actor::frame(bool &mirror) {
	// An animation can change colors part way
	for (int tries = 0; tries < 8 && sprites->isPalette(sprites->command(pos) == 4 ? pos + 1 : pos); tries++) {
		palette = sprites->palette(sprites->command(pos) == 4 ? pos + 1 : pos);
		if (!step())
			return nullptr;
	}
	if (sprites->isMask(pos)) {
		const byte *of = sprites->block(pos);
		step();
		mask = of;
	}
	mirror = sprites->command(pos) == 4;
	return sprites->block(mirror ? pos + 1 : pos);
}

int DetectiveBarbieEngine::spawn(Routine routine, const SpriteFile &sprites, int x, int y, int z, int frame, int p0, int p1, int p2, int p3) {
	int i = 0;
	while (i < kMaxActors && _actors[i].active())
		i++;
	if (i == kMaxActors)
		error("Too many actors");
	Actor &a = _actors[i];
	a = Actor();
	a.routine[0] = routine;
	a.sprites = &sprites;
	a.x = x;
	a.y = y;
	a.z = z;
	a.p[0] = p0;
	a.p[1] = p1;
	a.p[2] = p2;
	a.p[3] = p3;
	for (int k = i - 1; k >= 0; k--) {
		if (_actors[k].routine[0] == routine) {
			a.number = _actors[k].number + 1;
			break;
		}
	}
	if (frame >= 0)
		a.show(frame);
	_actorCount = MAX(_actorCount, i + 1);
	return i;
}

void DetectiveBarbieEngine::kill(Actor &actor) {
	actor.routine[0] = nullptr;
	actor.draw = kHidden;
	actor.shadow = nullptr;
}

Actor *DetectiveBarbieEngine::findActor(int id) {
	for (int i = 0; i < _actorCount; i++) {
		if (_actors[i].active() && _actors[i].id == id)
			return &_actors[i];
	}
	return nullptr;
}

void DetectiveBarbieEngine::callRoutine(Actor &me, Routine routine) {
	if (me.depth + 1 == Actor::kMaxDepth)
		error("An actor's routines are nested too deep");
	me.depth++;
	me.routine[me.depth] = routine;
	me.line[me.depth] = 0;
	me.wake = 0;
}

void DetectiveBarbieEngine::endRoutine(Actor &me) {
	if (me.depth) {
		me.depth--;
		me.wake = 0;
	} else {
		kill(me);
	}
}

void DetectiveBarbieEngine::updateActors() {
	const int count = _actorCount;
	for (int i = 0; i < count; i++) {
		Actor &me = _actors[i];
		// A routine that starts or ends another goes straight on with it
		while (me.active() && me.wake < _now)
			(this->*me.routine[me.depth])(me);
	}
	for (const Mail &m : _mail)
		_actors[m.actor].message = m.message;
	_mail.clear();
}

void DetectiveBarbieEngine::sendToActorsAt(const Actor &from, int message) {
	for (int i = 0; i < _actorCount; i++) {
		const Actor &a = _actors[i];
		if (&a == &from || !a.active())
			continue;
		int x = a.x, y = a.y, z = a.z, scale = a.scale;
		if (a.draw != kOnScreen)
			_room.project(x, y, z, scale);
		const int halfW = (scale * a.width) >> 9, halfH = (scale * a.height) >> 9;
		if (ABS(from.x - x) <= halfW + from.width / 2 && ABS(from.y - y) <= halfH + from.height / 2)
			_mail.push_back({ i, message });
	}
}

// Farthest first. The first actor in the list isn't moved, as in the original.
void DetectiveBarbieEngine::drawOrder(Common::Array<int> &order) const {
	for (int i = 0; i < _actorCount; i++) {
		const Actor &a = _actors[i];
		if (!a.active() || a.draw == kHidden)
			continue;
		uint at = 0;
		while (at < order.size() && a.z <= _actors[order[at]].z)
			at++;
		order.insert_at(at, i);
	}
	Common::Array<int> last;
	for (uint k = 1; k < order.size();) {
		const int i = order[k];
		if (_actors[i].order == kFirst) {
			order.remove_at(k);
			order.insert_at(0, i);
			k++;
		} else if (_actors[i].order == kLast) {
			order.remove_at(k);
			last.push_back(i);
		} else {
			k++;
		}
	}
	order.push_back(last);
}

struct Light {
	int place, x, y, z, strength;
};

static const Light kLights[] = {
	{ kPlaceLobby, 1008, 300, 388, 100 },
	{ kPlaceLanding, 2400, 277, 440, 100 },
	{ kPlaceLibrary, 699, 200, 450, 100 },
	{ kPlaceBallroom, 928, 200, 700, 100 },
	{ kPlaceBoathouse, 804, 175, 300, 100 },
	{ kPlaceFacade, 1114, 550, 417, 100 },
	{ kPlaceBeach, 1368, 281, 754, 100 }
};

void DetectiveBarbieEngine::drawActorShadow(const Actor &a) {
	int x = 0, y = 0, z = 0, lights = 0;
	for (const Light &light : kLights) {
		if (light.place == _place) {
			x += (a.x - light.x) * light.strength;
			y += (a.y - light.y) * light.strength;
			z += (a.z - light.z) * light.strength;
			lights++;
		}
	}
	const int most = MAX(MAX(ABS(x), ABS(y)), ABS(z));
	if (!lights || !most)
		return;
	const int length = (int)((int64)READ_LE_UINT16(a.shadow + 6) * (most - y) / most) + 30;
	const int angle = (int)(atan2((double)(x * 100 / most), (double)(z * -100 / most)) * 180 / M_PI);
	int sx = a.x, sy = a.y, sz = a.z, scale = a.scale;
	_room.project(sx, sy, sz, scale);
	_room.drawShadow(_screen, a.shadow, sx + a.shadowX * scale / 256, sy + a.shadowY * scale / 256, scale, length, angle);
}

/** How much the glass leaves of what it sees through. */
enum { kGhost = 76 };

void DetectiveBarbieEngine::drawActors(bool inGlass) {
	Common::Array<int> order;
	drawOrder(order);
	for (int i : order) {
		if (_actors[i].shadow)
			drawActorShadow(_actors[i]);
	}
	for (int i : order) {
		Actor &a = _actors[i];
		if (!a.text.empty()) {
			_text.draw(_screen, kFontClue, a.text, a.x, a.y, 189, 89, 42);
			continue;
		}
		Blit blit;
		const byte *frame = a.frame(blit.mirror);
		if (!frame)
			continue;
		if (!a.width) {
			a.width = READ_LE_UINT16(frame + 4);
			a.height = READ_LE_UINT16(frame + 6);
		}
		if (a.draw == kGlassOnly && !inGlass)
			continue;
		blit.x = a.x;
		blit.y = a.y;
		blit.depth = a.z;
		blit.scale = a.scale;
		if (a.draw == kInRoom)
			_room.project(blit.x, blit.y, blit.depth, blit.scale);
		if (i == _barbie)
			blit.scale = MIN(blit.scale, 256);
		blit.useDepth = a.draw == kInRoom && !a.noDepth;
		blit.palette = a.palette;
		blit.alpha = inGlass && a.ghost ? kGhost : a.alpha;
		if (blit.palette)
			_room.drawSprite(_screen, frame, blit);
	}
}

void DetectiveBarbieEngine::drawGlass() {
	const int radius = _glassRadius;
	enum { kFrameColors = 250, kFrame = 251 };
	Common::Array<int> order;
	if (_room.isFlat()) {
		// Everything is drawn again, with what only the glass shows
		Graphics::Surface shown;
		shown.copyFrom(_screen);
		_room.drawBackground(_screen);
		drawActors(true);
		SWAP(shown, _screen);
		Room::magnify(_screen, shown, _mouse.x, _mouse.y, radius);
		shown.free();
	} else {
		_room.drawGlass(_screen, _mouse.x, _mouse.y, radius);
		drawOrder(order);
	}
	for (int i : order) {
		Actor &a = _actors[i];
		Blit blit;
		const byte *frame = a.frame(blit.mirror);
		if (!frame || !a.palette)
			continue;
		blit.x = a.x;
		blit.y = a.y;
		blit.depth = a.z;
		blit.scale = a.scale;
		if (a.draw != kOnScreen) {
			_room.project(blit.x, blit.y, blit.depth, blit.scale);
			blit.x = blit.x * 2 - _mouse.x;
			blit.y = blit.y * 2 - _mouse.y;
			blit.scale *= 2;
			blit.useDepth = !a.noDepth;
		}
		blit.inGlass = true;
		blit.palette = a.palette;
		blit.alpha = a.alpha;
		_room.drawSprite(_screen, frame, blit);
	}

	Blit rim;
	rim.x = _mouse.x + radius * 68 / 125;
	rim.y = _mouse.y + radius * 156 / 125;
	rim.scale = radius * 256 / 125;
	rim.palette = _general.palette(kFrameColors);
	_room.drawSprite(_screen, _general.block(kFrame), rim);
}

} // End of namespace DetectiveBarbie
