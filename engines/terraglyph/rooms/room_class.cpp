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

#include "common/debug.h"

#include "terraglyph/character.h"
#include "terraglyph/detection.h"
#include "terraglyph/graphics/room.h"
#include "terraglyph/rooms/room_class.h"
#include "terraglyph/terraglyph.h"
#include "terraglyph/audio/sound.h"

namespace Terraglyph {

int ButtonRoom::addButton(int sprite, const Common::String &sound) {
	Room &room = *_engine.getRoom();
	Button b;
	b.sprite = sprite;
	b.sound = sound;
	b.state = 0;
	// 0x436C50 starts the sequence stopped on step 0; 0x436FC0 picks the
	// hit test.
	room.setPlayer(sprite, 0, 0);
	room.setHitType(sprite, room.hasStepPolygon(sprite) ? 2 : 1);
	// Every menu button of both titles has a polygon on step 0 only. Taken
	// literally, 0x430D10 would lose the button the tick it shows its hover
	// step, and it would flicker; the button keeps step 0's shape instead.
	room.setFirstStepHit(sprite);
	_buttons.push_back(b);
	return _buttons.size() - 1;
}

int ButtonRoom::findButton(int sprite) const {
	for (uint i = 0; i < _buttons.size(); i++) {
		if (sprite >= 0 && _buttons[i].sprite == sprite)
			return i;
	}
	return -1;
}

int ButtonRoom::findSprite(const Common::String &object) const {
	Room &room = *_engine.getRoom();
	for (uint s = 0; s < room.getSpriteCount(); s++) {
		if (room.getObjectName(s) == object)
			return s;
	}
	return -1;
}

bool ButtonRoom::click(int sprite) {
	const int b = findButton(sprite);
	if (b < 0 || isBusy())
		return false;
	// The click callback (+0x78) runs on the button's update; it shows
	// the pressed step.
	debugC(1, kDebugScript, "button %s clicked", _engine.getRoom()->getLabel(sprite).c_str());
	_buttons[b].state = 2;
	_engine.getRoom()->setPlayer(sprite, 0, 2);
	onClick(b);
	return true;
}

void RoomClass::addCharacterTarget(TerraglyphEngine &engine, Common::Array<NavTarget> &targets, const char *name,
                                   const char *cursor) {
	Character *c = engine.getScript()->getCharacter(name);
	NavTarget t;
	t.point = Common::Point(-1, -1);
	t.sprite = c ? c->getSprite() : -1;
	t.label = t.sprite >= 0 ? engine.getRoom()->getLabel(t.sprite) : Common::String(name);
	t.cursor = cursor;
	targets.push_back(t);
}

int RoomClass::getTargetCharacterSprite(TerraglyphEngine &engine, const char *name) {
	Character *c = engine.getScript()->getCharacter(name);
	const int s = c ? c->getSprite() : -1;
	const Room &room = *engine.getRoom();
	if (s < 0 || room.isHidden(s) || room.isDetached(s) || room.getHitType(s) == 0)
		return -1;
	return s;
}

int RoomClass::characterAt(TerraglyphEngine &engine, const Common::Point &p, const char *const *names, uint count) {
	const int s = engine.getRoom()->hitTest(p.x, p.y);
	for (uint i = 0; s >= 0 && i < count; i++) {
		Character *c = engine.getScript()->getCharacter(names[i]);
		if (c && c->getSprite() == s)
			return i;
	}
	return -1;
}

void ButtonRoom::addNavTargets(Common::Array<NavTarget> &targets) {
	const Room &room = *_engine.getRoom();
	for (uint i = 0; i < _buttons.size(); i++) {
		NavTarget t;
		t.point = Common::Point(-1, -1);
		t.label = room.getLabel(_buttons[i].sprite);
		t.sprite = _buttons[i].sprite;
		targets.push_back(t);
	}
}

bool ButtonRoom::isNavTargetValid(int index) const {
	if (index < 0 || index >= (int)_buttons.size())
		return false;
	const Room &room = *_engine.getRoom();
	const int s = _buttons[index].sprite;
	return s >= 0 && !room.isHidden(s) && !room.isDetached(s) && room.getHitType(s) != 0;
}

int ButtonRoom::navTargetAt(const Common::Point &p) const {
	const int b = findButton(_engine.getRoom()->hitTest(p.x, p.y));
	return isNavTargetValid(b) ? b : -1;
}

void ButtonRoom::tick() {
	// 0x436D70, each button's update.
	Room &room = *_engine.getRoom();
	Sound &sound = *_engine.getSound();
	// The button sound playing: a button doesn't play its sound again while
	// it is still the one playing.
	Common::String &playing = _engine.buttonSound();
	if (!playing.empty() && !sound.isClipPlaying(playing))
		playing.clear();
	const int hover = isBusy() ? -1 : _engine.getHover();
	for (uint i = 0; i < _buttons.size(); i++) {
		Button &b = _buttons[i];
		int state = 0;
		if (b.sprite == hover) {
			if (_engine.isMouseDown()) {
				state = 2;
			} else {
				state = 1;
				if (b.state == 0) {
					// Coming under the mouse: its sound, unless it's the one
					// playing (a silent button stops that one), and the
					// rollover callback.
					if (b.sound != playing) {
						if (!playing.empty())
							sound.stopClip(playing);
						if (!b.sound.empty())
							sound.play(b.sound);
						playing = b.sound;
					}
					onRollover(i, true);
				}
			}
		}
		if (b.state == 1 && state != 1)
			onRollover(i, false);
		b.state = state;
		room.setPlayer(b.sprite, 0, state);
	}
}

RoomClass::~RoomClass() {
	RoomScript *script = _engine.getScript();
	if (script && script->getHooks() == this)
		script->setHooks(nullptr);
}

} // End of namespace Terraglyph
