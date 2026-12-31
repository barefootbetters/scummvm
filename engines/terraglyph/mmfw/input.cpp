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


#include "common/algorithm.h"
#include "common/debug.h"
#include "common/endian.h"
#include "common/md5.h"
#include "common/memstream.h"
#include "common/textconsole.h"
#include "common/util.h"

#include "terraglyph/formats/mmfw_archive.h"
#include "terraglyph/mmfw/input.h"
#include "terraglyph/mmfw/mystery.h"
#include "terraglyph/mmfw/picture.h"
#include "terraglyph/terraglyph.h"

namespace Terraglyph {

namespace {


/** A picture field as the probe writes it: "<archive> <member>" */
Common::String probeName(const TerraglyphEngine &engine, MmfwScripts::Resource r) {
	const MmfwArchive *a = MmfwScripts::findResource(engine.getResourceArchives(), r, true);
	return a ? Common::String::format("%s %u", a->getFileName().c_str(), r.getMember()) : Common::String::format("0x%08x", r.value);
}

/**
 * Draw @p src at @p at, over what is there if it @p blend s. ScummVM's
 * blendBlitFrom() takes only BlendBlit's own byte order, which isn't the
 * RGBA32 the pictures decode to on a little-endian machine, so the alpha is
 * applied here: source over destination, the frame staying opaque.
 */
void drawPicture(Graphics::ManagedSurface &dst, const Graphics::ManagedSurface &src, const Common::Point &at, bool blend) {
	if (!blend) {
		dst.blitFrom(src, at);
		return;
	}
	const Common::Rect area = Common::Rect(at.x, at.y, at.x + src.w, at.y + src.h).findIntersectingRect(Common::Rect(dst.w, dst.h));
	for (int y = area.top; y < area.bottom; y++) {
		for (int x = area.left; x < area.right; x++) {
			uint8 a, r, g, b;
			src.format.colorToARGB(src.getPixel(x - at.x, y - at.y), a, r, g, b);
			if (a == 0)
				continue;
			if (a < 255) {
				uint8 da, dr, dg, db;
				dst.format.colorToARGB(dst.getPixel(x, y), da, dr, dg, db);
				r = (r * a + dr * (255 - a) + 127) / 255;
				g = (g * a + dg * (255 - a) + 127) / 255;
				b = (b * a + db * (255 - a) + 127) / 255;
			}
			dst.setPixel(x, y, dst.format.ARGBToColor(255, r, g, b));
		}
	}
}
} // End of anonymous namespace

Common::String decodeScenePicture(const TerraglyphEngine &engine, MmfwScripts::Resource r, Common::SharedPtr<Graphics::ManagedSurface> &out,
								  bool &blend) {
	const MmfwArchive *a = MmfwScripts::findResource(engine.getResourceArchives(), r, true);
	const MmfwPictures *pictures = a ? engine.getPictures(a) : nullptr;
	if (!pictures)
		return Common::String::format("0x%08x is in no open pictures archive", r.value);
	Common::SharedPtr<Graphics::ManagedSurface> s(new Graphics::ManagedSurface());
	if (!pictures->decode(r.getMember(), *s))
		return Common::String::format("%s %u doesn't decode", a->getFileName().c_str(), r.getMember());
	out = s;
	blend = (pictures->getInfo(r.getMember()).flags & MmfwPictures::kFlagAlphaMask) != 0;
	return Common::String();
}
uint MmfwCursors::load(const MmfwScripts &sc, const TerraglyphEngine &engine) {
	_cursors.clear();
	const Common::String &fn = sc.getArchive().getFileName();
	const int root = sc.getRoot();
	int setIndex = -1;
	if (root >= 0 && sc.getTypeName(sc.getObject(root).type) == "MummyApplication")
		setIndex = sc.resolveObject((int32)READ_LE_UINT32(sc.getRecord(root, 0) + MmfwScripts::kApplicationCursors));
	Common::Array<int> set;
	if (setIndex < 0 || !sc.getCursorSet(setIndex, set)) {
		warning("MMFW %s: the application has no cursor set, so ScummVM's cursor is shown", fn.c_str());
		debugC(3, kDebugResource, "cursor check %s: no cursor set", fn.c_str());
		return 1;
	}

	uint failed = 0;
	for (uint i = 0; i < set.size(); i++) {
		MmfwScripts::Cursor rec;
		Common::String fault;
		Cursor c;
		c.object = set[i];
		c.name = c.object >= 0 ? sc.getObject(c.object).name : Common::String();
		if (c.object < 0 || !sc.getCursor(c.object, rec)) {
			fault = Common::String::format("record %u of %s is not a cursor", i, sc.getObject(setIndex).name.c_str());
		} else {
			c.id = rec.id;
			c.hotX = rec.hotX;
			c.hotY = rec.hotY;
			c.frameTime = rec.frameTime;
			if (rec.pictures < 0 || !sc.getRawPictures(rec.pictures, c.pictures) || c.pictures.empty())
				fault = Common::String::format("cursor %u %s has no pictures", c.id, c.name.c_str());
			// A still cursor shows its first picture only (0x425600).
			const uint wanted = c.isAnimated() ? c.pictures.size() : MIN<uint>(1, c.pictures.size());
			for (uint k = 0; k < wanted && fault.empty(); k++) {
				Common::SharedPtr<Graphics::ManagedSurface> frame;
				bool blend;
				const Common::String wrong = decodeScenePicture(engine, c.pictures[k], frame, blend);
				if (!wrong.empty())
					fault = Common::String::format("cursor %u %s: frame %u, %s", c.id, c.name.c_str(), k, wrong.c_str());
				else
					c.frames.push_back(frame);
			}
		}
		if (!fault.empty()) {
			warning("MMFW %s: %s; it is left out", fn.c_str(), fault.c_str());
			debugC(3, kDebugResource, "cursor %s %d %s FAIL: %s", fn.c_str(), c.object, c.name.c_str(), fault.c_str());
			failed++;
			continue;
		}

		Common::String pictures;
		for (uint k = 0; k < c.pictures.size(); k++)
			pictures += (k ? "|" : "") + probeName(engine, c.pictures[k]);
		debugC(3, kDebugResource, "cursor %s %u %d %s hotspot (%d, %d) time %u field10 0x%08x %s frames %u %s", fn.c_str(), c.id, c.object,
		       c.name.c_str(), c.hotX, c.hotY, c.frameTime, rec.field10, c.isAnimated() ? "animated" : "still", c.pictures.size(), pictures.c_str());
		for (uint k = 0; k < c.frames.size(); k++) {
			const MmfwArchive *a = MmfwScripts::findResource(engine.getResourceArchives(), c.pictures[k], true);
			debugC(3, kDebugResource, "cursor frame %u %u %s %u %s %ux%u md5 %s", c.id, k, a->getFileName().c_str(), c.pictures[k].getMember(),
			       a->getMemberAt(c.pictures[k].getMember()).name.c_str(), c.frames[k]->w, c.frames[k]->h,
			       hashRgba(c.frames[k]->rawSurface()).c_str());
		}
		_cursors.push_back(c);
	}
	debugC(3, kDebugResource, "cursor check %s: %u cursors, %u failed", fn.c_str(), set.size(), failed);
	return failed;
}

const MmfwCursors::Cursor *MmfwCursors::find(uint32 id) const {
	for (const Cursor &c : _cursors) {
		if (c.id == id)
			return &c;
	}
	return nullptr;
}

bool MmfwButtonScene::loadButtons(const MmfwScripts &sc, const TerraglyphEngine &engine, MmfwScripts::Resource background, int buttons,
								  const char *what, bool allowEmpty) {
	const Common::String &fn = sc.getArchive().getFileName();
	_buttons.clear();
	_hovered = -1;
	_locked = false;
	_backgroundResource = background;
	Common::Array<MmfwScripts::ThreeStateButton> records;
	if (buttons >= 0)
		sc.getButtons(buttons, records);

	Common::String wrong = decodeScenePicture(engine, background, _background, _backgroundBlend);
	if (!wrong.empty()) {
		warning("MMFW %s: the %s's picture 0x%08x can't be drawn", fn.c_str(), what, background.value);
		return false;
	}
	// The buttons, by layer, then in the order the scene gives them, all
	// above the background (layer 0).
	for (const MmfwScripts::ThreeStateButton &r : records) {
		Button b;
		b.record = r;
		b.state = kAtRest;
		b.pressed = false;
		b.enabled = !(allowEmpty && r.pictures[kAtRest].isNone());
		b.blend[0] = b.blend[1] = b.blend[2] = false;
		for (uint s = 0; s < 3 && b.enabled; s++) {
			wrong = decodeScenePicture(engine, r.pictures[s], b.pictures[s], b.blend[s]);
			if (wrong.empty())
				continue;
			if (s == kAtRest) {
				warning("MMFW %s: the %s's picture 0x%08x can't be drawn", fn.c_str(), what, r.pictures[s].value);
				return false;
			}
			warning("MMFW %s: button %u's state %u, %s; it shows its picture at rest", fn.c_str(), r.id, s, wrong.c_str());
			b.pictures[s] = b.pictures[kAtRest];
			b.blend[s] = b.blend[kAtRest];
		}
		uint at = _buttons.size();
		while (at > 0 && _buttons[at - 1].record.layer > r.layer)
			at--;
		_buttons.insert_at(at, b);
	}
	return true;
}

void MmfwButtonScene::compose(Graphics::ManagedSurface &frame) const {
	frame.create(640, 480, Graphics::PixelFormat::createFormatRGBA32());
	frame.clear(frame.format.RGBToColor(0, 0, 0));
	drawPicture(frame, *_background, Common::Point(0, 0), _backgroundBlend);
	// The scene's other pictures by layer, each after the buttons of its
	// layer and below those of a higher one.
	Common::Array<Layered> layers;
	getLayers(layers);
	Common::sort(layers.begin(), layers.end(), [](const Layered &a, const Layered &b) {
		return a.layer < b.layer;
	});
	uint next = 0;
	const auto drawUpTo = [&](int layer) {
		for (; next < layers.size() && layers[next].layer < layer; next++) {
			drawPicture(frame, *layers[next].surface, layers[next].at, layers[next].blend);
		}
	};
	for (const Button &b : _buttons) {
		// A disabled button's picture is hidden (0x40A6E0, WP-160).
		if (!b.enabled)
			continue;
		drawUpTo(b.record.layer);
		const Common::Point at(b.record.x, b.record.y);
		drawPicture(frame, *b.pictures[b.state], at, b.blend[b.state]);
	}
	drawUpTo(0x7FFFFFFF);
}

int MmfwButtonScene::hitTest(const Common::Point &p) const {
	// The game's test, mmfwPixelHits(): inside the picture, on a pixel
	// that isn't wholly clear.
	int hit = -1;
	for (int i = (int)_buttons.size() - 1; i >= 0 && hit < 0; i--) {
		const Button &b = _buttons[i];
		if (!b.enabled)
			continue;
		const Graphics::ManagedSurface &s = *b.pictures[b.state];
		if (mmfwPixelHits(s, b.blend[b.state], p.x - b.record.x, p.y - b.record.y))
			hit = i;
	}
	// A picture with no mouse region drawn over that button, as compose()
	// draws them, that hits here answers with nothing (0x412A40, WP-163,
	// WP-165).
	Common::Array<Layered> layers;
	getLayers(layers);
	for (const Layered &l : layers) {
		if (!l.blocks || !l.surface || (hit >= 0 && l.layer < _buttons[hit].record.layer))
			continue;
		if (mmfwPixelHits(*l.surface, l.blend, p.x - l.at.x, p.y - l.at.y))
			return -1;
	}
	return hit;
}

bool MmfwButtonScene::findPoint(uint index, Common::Point &p) const {
	// Hit in all three states, nearest the middle row first.
	const Button &b = _buttons[index];
	if (!b.enabled)
		return false;
	const int w = b.pictures[0]->w, h = b.pictures[0]->h;
	for (int d = 0; d < h; d++) {
		const int y = h / 2 + ((d & 1) ? (d + 1) / 2 : -(d / 2));
		if (y < 0 || y >= h)
			continue;
		for (int x = 0; x < w; x++) {
			bool hits = true;
			for (uint s = 0; s < 3 && hits; s++)
				hits = mmfwPixelHits(*b.pictures[s], b.blend[s], x, y);
			const Common::Point at(b.record.x + x, b.record.y + y);
			if (!hits || hitTest(at) != (int)index)
				continue;
			// Covered by no button above in any state.
			bool covered = false;
			for (uint j = index + 1; j < _buttons.size() && !covered; j++) {
				const Button &o = _buttons[j];
				if (!o.enabled)
					continue;
				for (uint s = 0; s < 3 && !covered; s++)
					covered = mmfwPixelHits(*o.pictures[s], o.blend[s], at.x - o.record.x, at.y - o.record.y);
			}
			if (!covered) {
				p = at;
				return true;
			}
		}
	}
	return false;
}

bool MmfwButtonScene::findOffPoint(Common::Point &p) const {
	for (int y = 0; y < 480; y++) {
		for (int x = 0; x < 640; x++) {
			if (hitTest(Common::Point(x, y)) < 0) {
				p = Common::Point(x, y);
				return true;
			}
		}
	}
	return false;
}

void MmfwButtonScene::setButtonEnabled(uint32 id, bool enabled) {
	const int i = findButton(id);
	if (i < 0)
		return;
	_buttons[i].enabled = enabled && _buttons[i].pictures[kAtRest];
	if (!enabled) {
		_buttons[i].pressed = false;
		// One under the mouse goes back to rest, as the mouse leaving it
		// would: Inferred.
		if (_hovered == i) {
			_buttons[i].state = kAtRest;
			_hovered = -1;
		}
	}
}

bool MmfwButtonScene::setButtonPictures(const TerraglyphEngine &engine, uint32 id, const MmfwScripts::Resource pictures[3],
										const Common::String &owner) {
	const int i = findButton(id);
	if (i < 0) {
		warning("%s: %s has no button %u to show on", engine.getGameId().c_str(), owner.c_str(), id);
		return false;
	}
	Button &b = _buttons[i];
	static const char *const kNames[3] = { "at rest", "under the mouse", "pressed" };
	for (uint s = 0; s < 3; s++) {
		const Common::String wrong = decodeScenePicture(engine, pictures[s], b.pictures[s], b.blend[s]);
		if (wrong.empty())
			continue;
		if (s == kAtRest) {
			warning("%s: %s's picture at rest can't be drawn: %s; button %u stays hidden", engine.getGameId().c_str(), owner.c_str(), wrong.c_str(), id);
			b.pictures[kAtRest].reset();
			setButtonEnabled(id, false);
			return false;
		}
		warning("%s: %s's picture %s can't be drawn: %s; button %u shows the one at rest", engine.getGameId().c_str(), owner.c_str(), kNames[s],
		        wrong.c_str(), id);
		b.pictures[s] = b.pictures[kAtRest];
		b.blend[s] = b.blend[kAtRest];
	}
	setButtonEnabled(id, true);
	return true;
}

int MmfwButtonScene::findButton(uint32 id) const {
	for (uint i = 0; i < _buttons.size(); i++) {
		if (_buttons[i].record.id == id)
			return i;
	}
	return -1;
}

MmfwButtonScene::Changes MmfwButtonScene::noChanges() const {
	Changes c;
	c.redraw = false;
	c.entered = c.left = c.clicked = -1;
	return c;
}

void MmfwButtonScene::setState(uint index, uint state, Changes &c) {
	if (_buttons[index].state != state) {
		_buttons[index].state = state;
		c.redraw = true;
	}
}

void MmfwButtonScene::enterLeave(int hit, Changes &c) {
	if (hit == _hovered)
		return;
	// Leave shows the picture at rest (0x434790); enter clears the press
	// (0x4346B0).
	if (_hovered >= 0) {
		setState(_hovered, kAtRest, c);
		c.left = _buttons[_hovered].record.id;
	}
	if (hit >= 0) {
		_buttons[hit].pressed = false;
		c.entered = _buttons[hit].record.id;
	}
	_hovered = hit;
}

MmfwButtonScene::Changes MmfwButtonScene::mouseMove(const Common::Point &p, bool held) {
	Changes c = noChanges();
	if (_locked)
		return c;
	enterLeave(hitTest(p), c);
	if (_hovered >= 0)
		setState(_hovered, held && _buttons[_hovered].pressed ? kPressed : kUnderMouse, c);
	return c;
}

MmfwButtonScene::Changes MmfwButtonScene::mouseDown(const Common::Point &p) {
	Changes c = mouseMove(p, false);
	if (_locked)
		return c;
	if (_hovered >= 0) {
		_buttons[_hovered].pressed = true;
		setState(_hovered, kPressed, c);
	}
	return c;
}

MmfwButtonScene::Changes MmfwButtonScene::mouseUp(const Common::Point &p) {
	Changes c = noChanges();
	if (_locked)
		return c;
	enterLeave(hitTest(p), c);
	if (_hovered < 0)
		return c;
	// A release after a press on it: the picture under the mouse, then the
	// click if the point still hits (0x4346D0).
	Button &b = _buttons[_hovered];
	const bool wasPressed = b.pressed;
	b.pressed = false;
	setState(_hovered, kUnderMouse, c);
	if (wasPressed && hitTest(p) == _hovered)
		c.clicked = b.record.id;
	return c;
}

uint32 MmfwButtonScene::getCursorId() const {
	return _hovered >= 0 && !_locked ? _buttons[_hovered].record.cursor : kBackgroundCursor;
}

bool MmfwMainMenu::load(const MmfwScripts &sc, const TerraglyphEngine &engine, Common::String &summary) {
	const Common::String &fn = sc.getArchive().getFileName();
	_buttons.clear();
	_hovered = -1;
	_root = sc.getRoot();
	if (_root < 0 || sc.getTypeName(sc.getObject(_root).type) != "MummyApplication") {
		warning("MMFW %s: object 0 is not a MummyApplication", fn.c_str());
		return false;
	}
	const int sceneIndex = sc.resolveObject((int32)READ_LE_UINT32(sc.getRecord(_root, 0) + MmfwScripts::kApplicationMainMenu));
	if (sceneIndex < 0 || !sc.getMainMenuScene(sceneIndex, _scene)) {
		warning("MMFW %s: the application has no main menu scene", fn.c_str());
		return false;
	}
	if (!loadButtons(sc, engine, _scene.background, _scene.buttons, "main menu"))
		return false;
	summary = Common::String::format("%s from %s: background %s, %u buttons", sc.getObject(sceneIndex).name.c_str(),
	                                 sc.getObject(_root).name.c_str(), engine.describeResource(_scene.background.value, true).c_str(),
	                                 _buttons.size());
	return true;
}

bool MmfwMainMenu::getRolloverSound(uint32 id, MmfwScripts::Resource &sound) const {
	if (id != 2 && id != 3)
		return false;
	sound = _scene.sounds[id - 2];
	return !sound.isNone();
}

namespace {

// 0x450AF0's cases: the scene number it stores (0x43CA30), and the root
// field the application's switch (0x402861) opens for it.
const struct {
	uint32 id;
	uint scene;
	uint field;
} kMenuTargets[] = { { 1, 4, 0x9C }, { 2, 5, 0x94 }, { 3, 9, 0x90 } };

} // End of anonymous namespace

Common::String MmfwMainMenu::describeClick(const MmfwScripts &sc, uint32 id) const {
	if (id == 0)
		return "the scene the application keeps in its slot 2, known only at run time (0x430E50)";
	for (uint k = 0; k < ARRAYSIZE(kMenuTargets); k++) {
		if (kMenuTargets[k].id != id)
			continue;
		const int o = _root >= 0 ? sc.resolveObject((int32)READ_LE_UINT32(sc.getRecord(_root, 0) + kMenuTargets[k].field)) : -1;
		return Common::String::format("scene %u, %s (root 0x%02X)", kMenuTargets[k].scene, o >= 0 ? sc.getObject(o).name.c_str() : "none",
		                              kMenuTargets[k].field);
	}
	return Common::String::format("nothing: the menu's handler has no case for ID %u", id);
}

int MmfwMainMenu::getClickScene(uint32 id) const {
	for (uint k = 0; k < ARRAYSIZE(kMenuTargets); k++) {
		if (kMenuTargets[k].id == id)
			return kMenuTargets[k].scene;
	}
	return -1;
}

bool MmfwQuitScene::load(const MmfwScripts &sc, TerraglyphEngine &engine, Common::String &summary) {
	const Common::String &fn = sc.getArchive().getFileName();
	_choice = -1;
	const int root = sc.getRoot();
	if (root < 0 || sc.getTypeName(sc.getObject(root).type) != "MummyApplication") {
		warning("MMFW %s: object 0 is not a MummyApplication", fn.c_str());
		return false;
	}
	const int sceneIndex = sc.resolveObject((int32)READ_LE_UINT32(sc.getRecord(root, 0) + MmfwScripts::kApplicationQuitScene));
	if (sceneIndex < 0 || !sc.getQuitScene(sceneIndex, _scene)) {
		warning("MMFW %s: the application has no Quit scene", fn.c_str());
		return false;
	}
	if (!loadButtons(sc, engine, _scene.background, _scene.buttons, "Quit scene"))
		return false;
	if (findButton(kButtonYes) < 0 || findButton(kButtonNo) < 0)
		warning("MMFW %s: the Quit scene lacks its Yes or No button", fn.c_str());

	// The animation at layer 201, from label 2 (0x455A60).
	Common::String anim = "none";
	if (_scene.animation >= 0 && _player.load(sc, _scene.animation, engine, kLayer)) {
		_player.gotoLabel(kLabelAtRest);
		anim = Common::String::format("%u %s, %d sprites, %d channels", _scene.animation, _player.getAnimation().getName().c_str(),
		                              _player.getAnimation().getSprites(), _player.getAnimation().getChannels());
	} else {
		warning("MMFW %s: the Quit scene opens without its animation", fn.c_str());
	}
	summary = Common::String::format("%s from %s: background %s, %u buttons, animation %s, Yes to scene %u", sc.getObject(sceneIndex).name.c_str(),
	                                 sc.getObject(root).name.c_str(), engine.describeResource(_scene.background.value, true).c_str(),
	                                 _buttons.size(), anim.c_str(), _scene.exitScene);
	return true;
}

int16 MmfwQuitScene::apply(const Changes &c) {
	// Each callback does nothing once a button was clicked (+0x90).
	if (_choice >= 0)
		return 0;
	int16 label = 0;
	if (c.left >= 0)
		label = kLabelAtRest; // 0x455E80
	if (c.entered == kButtonYes)
		label = kLabelOverYes; // 0x455E40
	else if (c.entered == kButtonNo)
		label = kLabelOverNo; // 0x455E60
	if (c.clicked == kButtonYes || c.clicked == kButtonNo) {
		// 0x455920: the line's label and its end callback under key 0, then
		// the buttons are disabled.
		_choice = c.clicked;
		label = c.clicked == kButtonYes ? kLabelYes : kLabelNo;
		_player.registerKey(kLineEndKey);
		lock();
	}
	if (label)
		_player.gotoLabel(label);
	return label;
}

namespace {

/** A resource as the probe's sound CSV names it: "<archive> <member>", or "none" */
Common::String probeResource(const TerraglyphEngine &engine, MmfwScripts::Resource r, bool picture) {
	if (r.isNone())
		return "none";
	const MmfwArchive *a = MmfwScripts::findResource(engine.getResourceArchives(), r, picture);
	return a ? Common::String::format("%s %u", a->getFileName().c_str(), r.getMember()) : Common::String::format("0x%08x", r.value);
}

/** An object field as the probe names it: "object <i> <name>", or "none" */
Common::String probeObject(const MmfwScripts &sc, int index) {
	return index < 0 ? Common::String("none") : Common::String::format("object %d %s", index, sc.getObject(index).name.c_str());
}

/** What is wrong with a slider's groove, or an empty string */
Common::String checkGroove(const MmfwScripts::Slider &s) {
	// 0x433420 holds the knob between the ends, and 0x4334C0 divides by
	// their distance.
	if (s.y0 != s.y1 || s.x1 <= s.x0)
		return Common::String::format("the groove from (%d, %d) to (%d, %d) isn't level and left to right", s.x0, s.y0, s.x1, s.y1);
	return Common::String();
}

const char *const kSliderNames[] = { "music", "dialog", "effects" };

} // End of anonymous namespace

Common::String MmfwSlider::load(const MmfwScripts &sc, int index, const TerraglyphEngine &engine) {
	_knob.reset();
	_index = index;
	_held = false;
	_offset = 0;
	if (index < 0 || !sc.getSlider(index, _record))
		return "not a Slider";
	Common::String fault = checkGroove(_record);
	if (!fault.empty())
		return fault;
	Common::SharedPtr<Graphics::ManagedSurface> knob;
	fault = decodeScenePicture(engine, _record.knob, knob, _blend);
	if (!fault.empty())
		return "its knob, " + fault;
	_knob = knob;
	_x = _record.x0;
	return Common::String();
}

int MmfwSlider::getValue() const {
	// 0x4334C0: (x - x0) / (x1 - x0) * (max - min) + min, then __ftol, which
	// truncates toward zero; the range is 0-1024.
	return (int)((double)(_x - _record.x0) / (double)(_record.x1 - _record.x0) * kMaxValue);
}

void MmfwSlider::setValue(int value) {
	// 0x433520: (v - min) / (max - min) * (x1 - x0), truncated, + x0. A
	// value outside the range is held to it here.
	value = CLIP(value, 0, (int)kMaxValue);
	_x = (int)((double)value / kMaxValue * (double)(_record.x1 - _record.x0)) + _record.x0;
}

bool MmfwSlider::hitKnob(const Common::Point &p) const {
	if (!_knob)
		return false;
	// The knob is a picture sprite (0x425270, from the slider's
	// constructor 0x433150), so it takes the game's test, as a button does.
	return mmfwPixelHits(*_knob, _blend, p.x - _x, p.y - _record.y0);
}

bool MmfwSlider::findKnobPoint(Common::Point &p) const {
	if (!_knob)
		return false;
	const int h = _knob->h;
	for (int d = 0; d < h; d++) {
		const int y = h / 2 + ((d & 1) ? (d + 1) / 2 : -(d / 2));
		if (y < 0 || y >= h)
			continue;
		for (int x = _knob->w / 2; x < _knob->w; x++) {
			if (mmfwPixelHits(*_knob, _blend, x, y)) {
				p = Common::Point(_x + x, _record.y0 + y);
				return true;
			}
		}
	}
	return false;
}

void MmfwSlider::press(const Common::Point &p) {
	_offset = _x - p.x;
	_held = true;
}

bool MmfwSlider::drag(const Common::Point &p) {
	if (!_held)
		return false;
	_x = CLIP<int>(p.x + _offset, _record.x0, _record.x1);
	return true;
}

bool MmfwSlider::release() {
	const bool was = _held;
	_held = false;
	return was;
}

bool MmfwSoundScene::load(const MmfwScripts &sc, const TerraglyphEngine &engine, Common::String &summary) {
	const Common::String &fn = sc.getArchive().getFileName();
	_overKnob = -1;
	const int root = sc.getRoot();
	if (root < 0 || sc.getTypeName(sc.getObject(root).type) != "MummyApplication") {
		warning("MMFW %s: object 0 is not a MummyApplication", fn.c_str());
		return false;
	}
	const int sceneIndex = sc.resolveObject((int32)READ_LE_UINT32(sc.getRecord(root, 0) + MmfwScripts::kApplicationSoundScene));
	if (sceneIndex < 0 || !sc.getSoundScene(sceneIndex, _scene)) {
		warning("MMFW %s: the application has no Sound scene", fn.c_str());
		return false;
	}
	if (!loadButtons(sc, engine, _scene.background, _scene.buttons, "Sound scene"))
		return false;
	if (findButton(kButtonBack) < 0)
		warning("MMFW %s: the Sound scene lacks its back button", fn.c_str());

	// 0x419DB0 then SliderMolecule (0x433150) for each of 0x14, 0x18, 0x1C.
	uint loaded = 0;
	for (uint k = 0; k < kSliders; k++) {
		const int index = _scene.sliders[k];
		const Common::String fault = _sliders[k].load(sc, index, engine);
		if (fault.empty()) {
			loaded++;
			continue;
		}
		warning("MMFW %s: the Sound scene's %s slider, %s: %s; it is left out", fn.c_str(), kSliderNames[k],
		        index >= 0 ? sc.getObject(index).name.c_str() : "none", fault.c_str());
	}
	summary = Common::String::format("%s from %s: background %s, %u buttons, %u of %u sliders, no music (field 4 isn't read)",
	                                 sc.getObject(sceneIndex).name.c_str(), sc.getObject(root).name.c_str(),
	                                 engine.describeResource(_scene.background.value, true).c_str(), _buttons.size(), loaded, (uint)kSliders);
	return true;
}

MmfwScripts::Resource MmfwSoundScene::getSample(uint which) const {
	MmfwScripts::Resource none;
	none.value = 0xFFFFFFFF;
	return which == kDialog ? _scene.dialog : which == kEffects ? _scene.effects : none;
}

int MmfwSoundScene::hitSlider(const Common::Point &p) const {
	for (int k = kSliders - 1; k >= 0; k--) {
		if (_sliders[k].hitKnob(p))
			return k;
	}
	return -1;
}

MmfwSoundScene::Input MmfwSoundScene::fromButtons(const Changes &c) const {
	Input in;
	in.buttons = c;
	in.moved = in.released = in.letGo = -1;
	in.redraw = c.redraw;
	return in;
}

MmfwSoundScene::Input MmfwSoundScene::mouseMoveAt(const Common::Point &p, bool held) {
	for (uint k = 0; k < kSliders; k++) {
		if (!_sliders[k].isHeld() || isLocked())
			continue;
		// A held knob takes every move (0x433420), wherever the mouse is; the
		// buttons see none of them.
		const int was = _sliders[k].getKnobAt().x;
		Changes none;
		none.redraw = false;
		none.entered = none.left = none.clicked = -1;
		Input in = fromButtons(none);
		if (_sliders[k].drag(p) && hasMoveCallback(k))
			in.moved = k;
		in.redraw = in.redraw || _sliders[k].getKnobAt().x != was;
		return in;
	}
	Input in = fromButtons(mouseMove(p, held));
	_overKnob = isLocked() ? -1 : hitSlider(p);
	return in;
}

MmfwSoundScene::Input MmfwSoundScene::mouseDownAt(const Common::Point &p) {
	const int k = isLocked() ? -1 : hitSlider(p);
	if (k < 0) {
		Input in = fromButtons(mouseDown(p));
		_overKnob = isLocked() ? -1 : hitSlider(p);
		return in;
	}
	// The knob's region (0x4333E0); the buttons see the mouse leave.
	Input in = fromButtons(mouseMove(p, false));
	_sliders[k].press(p);
	_overKnob = k;
	return in;
}

MmfwSoundScene::Input MmfwSoundScene::mouseUpAt(const Common::Point &p) {
	for (uint k = 0; k < kSliders; k++) {
		if (!_sliders[k].isHeld())
			continue;
		// 0x433480: the release callback, wherever the mouse is let go.
		Input in = fromButtons(mouseMove(p, false));
		if (_sliders[k].release() && hasReleaseCallback(k))
			in.released = k;
		in.letGo = k;
		_overKnob = hitSlider(p);
		return in;
	}
	return fromButtons(mouseUp(p));
}

uint32 MmfwSoundScene::getSceneCursorId() const {
	for (uint k = 0; k < kSliders; k++) {
		if (_sliders[k].isHeld())
			return _sliders[k].getRecord().cursor;
	}
	if (_overKnob >= 0 && !isLocked())
		return _sliders[_overKnob].getRecord().cursor;
	return getCursorId();
}

void MmfwSoundScene::getLayers(Common::Array<Layered> &layers) const {
	// Each knob over the background at its record's layer, 201, as the
	// buttons are drawn: Inferred (0x425270 gets 0 for its layer).
	for (uint k = 0; k < kSliders; k++) {
		if (!_sliders[k].isLoaded())
			continue;
		Layered l;
		l.layer = _sliders[k].getRecord().layer;
		l.at = _sliders[k].getKnobAt();
		l.surface = &_sliders[k].getKnob();
		l.blend = _sliders[k].getKnobBlend();
		// The knob has its own region (0x433150), which the scene's own
		// test answers.
		l.blocks = false;
		layers.push_back(l);
	}
}

uint checkSoundObjects(const MmfwScripts &sc, const TerraglyphEngine &engine) {
	const char *fn = sc.getArchive().getFileName().c_str();
	uint objects = 0, failed = 0;
	for (uint i = 0; i < sc.getCount(); i++) {
		const MmfwScripts::Object &o = sc.getObject(i);
		const Common::String &type = sc.getTypeName(o.type);
		if (type != "Slider" && type != "SoundScene")
			continue;
		objects++;
		const char *kind = type == "Slider" ? "slider" : "sound scene";
		Common::String text, fault;
		if (type == "Slider") {
			MmfwSlider s;
			fault = s.load(sc, i, engine);
			const MmfwScripts::Slider &r = s.getRecord();
			if (fault.empty())
				text = Common::String::format("layer %u from (%d, %d) to (%d, %d) knob %s cursor %u", r.layer, r.x0, r.y0, r.x1, r.y1,
				                              probeResource(engine, r.knob, true).c_str(), r.cursor);
		} else {
			MmfwScripts::SoundScene s;
			if (!sc.getSoundScene(i, s)) {
				fault = "not a SoundScene";
			} else {
				text = Common::String::format("background %s music %s effects %s dialog %s buttons %s sliders %s, %s, %s",
				                              probeResource(engine, s.background, true).c_str(), probeResource(engine, s.field4, false).c_str(),
				                              probeResource(engine, s.effects, false).c_str(), probeResource(engine, s.dialog, false).c_str(),
				                              probeObject(sc, s.buttons).c_str(), probeObject(sc, s.sliders[0]).c_str(),
				                              probeObject(sc, s.sliders[1]).c_str(), probeObject(sc, s.sliders[2]).c_str());
			}
		}
		if (!fault.empty()) {
			debugC(3, kDebugResource, "%s %s %u %s FAIL: %s", kind, fn, i, o.name.c_str(), fault.c_str());
			failed++;
		} else {
			debugC(3, kDebugResource, "%s %s %u %s %s", kind, fn, i, o.name.c_str(), text.c_str());
		}
	}
	debugC(3, kDebugResource, "sound check %s: %u objects, %u failed", fn, objects, failed);
	return failed;
}

namespace {

Common::String md5Of(const Common::String &text) {
	Common::MemoryReadStream s((const byte *)text.c_str(), text.size());
	return Common::computeStreamMD5AsString(s);
}

/** What is wrong with a sound field, or an empty string */
Common::String checkSound(const TerraglyphEngine &engine, MmfwScripts::Resource r, const char *what) {
	if (r.isNone() || MmfwScripts::findResource(engine.getResourceArchives(), r, false))
		return Common::String();
	return Common::String::format("its %s, 0x%08x, is in no open sounds archive", what, r.value);
}

/** An object field that must be of @p type: "" if it is, or none */
Common::String checkObjectType(const MmfwScripts &sc, int index, const char *type, const char *what) {
	if (index < 0 || sc.getTypeName(sc.getObject(index).type) == type)
		return Common::String();
	return Common::String::format("its %s, object %d %s, is a %s, not a %s", what, index, sc.getObject(index).name.c_str(),
	                              sc.getTypeName(sc.getObject(index).type).c_str(), type);
}

/** Whether Letter object @p font has a record for @p id */
bool fontHas(const MmfwScripts &sc, int font, uint32 id) {
	Common::Array<MmfwScripts::Letter> letters;
	if (font < 0 || !sc.getLetters(font, letters))
		return true; // its own check fails it
	for (const MmfwScripts::Letter &l : letters) {
		if (l.id == id)
			return true;
	}
	return false;
}

} // End of anonymous namespace

uint checkSignInObjects(const MmfwScripts &sc, const TerraglyphEngine &engine) {
	const char *fn = sc.getArchive().getFileName().c_str();
	uint objects = 0, failed = 0;
	for (uint i = 0; i < sc.getCount(); i++) {
		const MmfwScripts::Object &o = sc.getObject(i);
		const Common::String &type = sc.getTypeName(o.type);
		Common::String text, fault;
		if (type == "Letter") {
			// Each letter's picture decoded, and the letters as "<id> <archive> <member>".
			Common::Array<MmfwScripts::Letter> letters;
			sc.getLetters(i, letters);
			Common::String list;
			uint32 low = 0xFFFFFFFF, high = 0;
			for (uint r = 0; r < letters.size() && fault.empty(); r++) {
				Common::SharedPtr<Graphics::ManagedSurface> s;
				bool blend;
				const Common::String wrong = decodeScenePicture(engine, letters[r].picture, s, blend);
				if (!wrong.empty())
					fault = Common::String::format("record %u, letter %u: %s", r, letters[r].id, wrong.c_str());
				list += Common::String::format("%s%u %s", r ? "\n" : "", letters[r].id, probeResource(engine, letters[r].picture, true).c_str());
				low = MIN(low, letters[r].id);
				high = MAX(high, letters[r].id);
			}
			if (letters.empty())
				fault = "no letters";
			text = Common::String::format("%u letters, IDs %u to %u, md5 %s", letters.size(), low, high, md5Of(list).c_str());
		} else if (type == "TextDisplay") {
			MmfwScripts::TextDisplay t;
			if (o.records != 1 || !sc.getTextDisplay(i, t)) {
				fault = Common::String::format("%u records, not 1", o.records);
			} else {
				fault = checkObjectType(sc, t.font, "Letter", "font");
				text = Common::String::format("layer %u at (%d, %d) font %s", t.layer, t.x, t.y, probeObject(sc, t.font).c_str());
			}
		} else if (type == "SelectableTextDisplay") {
			Common::Array<MmfwScripts::ListRow> rows;
			sc.getListRows(i, rows);
			text = Common::String::format("%u rows", rows.size());
			for (uint r = 0; r < rows.size() && fault.empty(); r++) {
				const MmfwScripts::ListRow &row = rows[r];
				fault = checkObjectType(sc, row.font, "Letter", "font");
				if (fault.empty())
					fault = checkObjectType(sc, row.highlightFont, "Letter", "highlight font");
				Common::SharedPtr<Graphics::ManagedSurface> s;
				bool blend;
				if (fault.empty()) {
					const Common::String wrong = decodeScenePicture(engine, row.bar, s, blend);
					if (!wrong.empty())
						fault = "its bar, " + wrong;
				}
				if (!fault.empty())
					fault = Common::String::format("row %u: %s", r, fault.c_str());
				text += Common::String::format("%s layer %u at (%d, %d) font %s highlight %s bar %s at (%d, %d)", r ? ";" : ":", row.layer, row.x, row.y,
				                               probeObject(sc, row.font).c_str(), probeObject(sc, row.highlightFont).c_str(),
				                               probeResource(engine, row.bar, true).c_str(), row.barX, row.barY);
			}
		} else if (type == "CharacterToLetterMap") {
			Common::Array<MmfwScripts::LetterMapEntry> map;
			sc.getLetterMap(i, map);
			Common::String list;
			for (uint r = 0; r < map.size(); r++)
				list += Common::String::format("%s%u %u", r ? "\n" : "", map[r].character, map[r].id);
			text = Common::String::format("%u characters, md5 %s", map.size(), md5Of(list).c_str());
		} else if (type == "SignInScene") {
			MmfwScripts::SignInScene s;
			if (o.records != 1 || !sc.getSignInScene(i, s)) {
				fault = Common::String::format("%u records, not 1", o.records);
			} else {
				Common::SharedPtr<Graphics::ManagedSurface> bg;
				bool blend;
				const Common::String wrong = decodeScenePicture(engine, s.background, bg, blend);
				if (!wrong.empty())
					fault = "its background, " + wrong;
				static const char *const kLineNames[] = { "opening line", "name prompt", "done prompt", "saved-game prompt", "Play's line", "Quit's line" };
				if (fault.empty())
					fault = checkSound(engine, s.music, "music");
				if (fault.empty())
					fault = checkSound(engine, s.click, "click");
				for (uint k = 0; k < MmfwScripts::kSignInLines && fault.empty(); k++)
					fault = checkSound(engine, s.lines[k], kLineNames[k]);
				if (fault.empty())
					fault = checkObjectType(sc, s.buttons, "ThreeStateButton", "buttons");
				if (fault.empty())
					fault = checkObjectType(sc, s.name, "TextDisplay", "name");
				if (fault.empty())
					fault = checkObjectType(sc, s.list, "SelectableTextDisplay", "list");
				if (fault.empty())
					fault = checkObjectType(sc, s.letters, "CharacterToLetterMap", "letters");
				// Every letter the map types has a button, but the space, which
				// button 5 types; and a picture in each font that shows it.
				Common::Array<MmfwScripts::LetterMapEntry> map;
				Common::Array<MmfwScripts::ThreeStateButton> buttons;
				MmfwScripts::TextDisplay name;
				Common::Array<MmfwScripts::ListRow> rows;
				if (fault.empty() && s.letters >= 0)
					sc.getLetterMap(s.letters, map);
				if (s.buttons >= 0)
					sc.getButtons(s.buttons, buttons);
				const bool hasName = s.name >= 0 && sc.getTextDisplay(s.name, name);
				if (s.list >= 0)
					sc.getListRows(s.list, rows);
				for (uint r = 0; r < map.size() && fault.empty(); r++) {
					const MmfwScripts::LetterMapEntry &e = map[r];
					bool button = e.id == MmfwSignInScene::kSpace;
					for (const MmfwScripts::ThreeStateButton &b : buttons)
						button = button || b.id == e.id;
					const Common::String letter = Common::String::format("character %u, letter %u,", e.character, e.id);
					if (!button)
						fault = letter + " has no button";
					else if (hasName && !fontHas(sc, name.font, e.id))
						fault = letter + " isn't in the name's font";
					for (uint k = 0; k < rows.size() && fault.empty(); k++) {
						if (!fontHas(sc, rows[k].font, e.id) || !fontHas(sc, rows[k].highlightFont, e.id))
							fault = Common::String::format("%s isn't in list row %u's fonts", letter.c_str(), k);
					}
				}
				Common::String lines;
				for (uint k = 0; k < MmfwScripts::kSignInLines; k++)
					lines += (k ? ", " : "") + probeResource(engine, s.lines[k], false);
				text = Common::String::format("background %s music %s buttons %s name %s list %s letters %s click %s lines %s idle %u",
				                              probeResource(engine, s.background, true).c_str(), probeResource(engine, s.music, false).c_str(),
				                              probeObject(sc, s.buttons).c_str(), probeObject(sc, s.name).c_str(), probeObject(sc, s.list).c_str(),
				                              probeObject(sc, s.letters).c_str(), probeResource(engine, s.click, false).c_str(), lines.c_str(), s.idleTime);
			}
		} else {
			continue;
		}
		objects++;
		if (!fault.empty()) {
			debugC(3, kDebugResource, "sign in %s %u %s %s FAIL: %s", fn, i, o.name.c_str(), type.c_str(), fault.c_str());
			failed++;
		} else {
			debugC(3, kDebugResource, "sign in %s %u %s %s %s", fn, i, o.name.c_str(), type.c_str(), text.c_str());
		}
	}
	debugC(3, kDebugResource, "sign in check %s: %u objects, %u failed", fn, objects, failed);
	return failed;
}

const MmfwFont *MmfwSignInScene::loadFont(const MmfwScripts &sc, const TerraglyphEngine &engine, int index, Common::String &fault) {
	for (const Common::SharedPtr<MmfwFont> &f : _fonts) {
		if (f->getIndex() == index)
			return f.get();
	}
	Common::SharedPtr<MmfwFont> f(new MmfwFont());
	fault = f->load(sc, index, engine);
	if (!fault.empty())
		return nullptr;
	_fonts.push_back(f);
	return f.get();
}

bool MmfwSignInScene::load(const MmfwScripts &sc, const TerraglyphEngine &engine, Common::String &summary) {
	const Common::String &fn = sc.getArchive().getFileName();
	_fonts.clear();
	_rows.clear();
	_map.clear();
	_players.clear();
	_typed.clear();
	_nameFont = nullptr;
	_offset = 0;
	_selected = -1;
	_rowUnder = -1;
	_lastRowPressed = -1;
	const int root = sc.getRoot();
	if (root < 0 || sc.getTypeName(sc.getObject(root).type) != "MummyApplication") {
		warning("MMFW %s: object 0 is not a MummyApplication", fn.c_str());
		return false;
	}
	const int sceneIndex = sc.resolveObject((int32)READ_LE_UINT32(sc.getRecord(root, 0) + MmfwScripts::kApplicationSignInScene));
	if (sceneIndex < 0 || !sc.getSignInScene(sceneIndex, _scene)) {
		warning("MMFW %s: the application has no Sign In scene", fn.c_str());
		return false;
	}
	if (!loadButtons(sc, engine, _scene.background, _scene.buttons, "Sign In scene"))
		return false;
	if (_scene.letters < 0 || !sc.getLetterMap(_scene.letters, _map))
		warning("MMFW %s: the Sign In scene has no letter map, so no key types", fn.c_str());

	// The typed name (0x432100).
	Common::String nameText = "none";
	if (_scene.name >= 0 && sc.getTextDisplay(_scene.name, _name)) {
		const Common::String user = Common::String::format("the Sign In scene's name, %s", sc.getObject(_scene.name).name.c_str());
		Common::String fault;
		_nameFont = loadFont(sc, engine, _name.font, fault);
		if (!_nameFont)
			warning("MMFW %s: %s, its font: %s; the typed name isn't drawn", fn.c_str(), user.c_str(), fault.c_str());
		else
			nameText = sc.getObject(_name.font).name;
	} else {
		warning("MMFW %s: the Sign In scene has no name display, so the typed name isn't drawn", fn.c_str());
	}

	// The list's rows (0x44F480), each two lines of text and a bar.
	Common::Array<MmfwScripts::ListRow> records;
	if (_scene.list < 0 || !sc.getListRows(_scene.list, records))
		warning("MMFW %s: the Sign In scene has no player list", fn.c_str());
	for (uint k = 0; k < records.size(); k++) {
		const Common::String user = Common::String::format("the Sign In scene's list row %u, in %s", k, sc.getObject(_scene.list).name.c_str());
		Row row;
		row.record = records[k];
		row.object = k;
		Common::String fault, wrong;
		row.font = loadFont(sc, engine, records[k].font, fault);
		if (!row.font)
			wrong = "its font, " + fault;
		row.highlight = row.font ? loadFont(sc, engine, records[k].highlightFont, fault) : nullptr;
		if (row.font && !row.highlight)
			wrong = "its highlight font, " + fault;
		if (wrong.empty()) {
			wrong = decodeScenePicture(engine, records[k].bar, row.bar, row.barBlend);
			if (!wrong.empty())
				wrong = "its bar, " + wrong;
		}
		if (!wrong.empty()) {
			warning("MMFW %s: %s: %s; it is left out", fn.c_str(), user.c_str(), wrong.c_str());
			continue;
		}
		_rows.push_back(row);
	}
	refresh();
	summary = Common::String::format("%s from %s: background %s, %u buttons, name in %s, %u of %u list rows, %u letters, idle %u ms",
	                                 sc.getObject(sceneIndex).name.c_str(), sc.getObject(root).name.c_str(),
	                                 engine.describeResource(_scene.background.value, true).c_str(), _buttons.size(), nameText.c_str(),
	                                 _rows.size(), records.size(), _map.size(), _scene.idleTime);
	return true;
}

void MmfwSignInScene::setPlayers(const Common::Array<Common::Array<uint32> > &players) {
	_players = players;
	_offset = 0;
	_selected = -1;
	refresh();
}

void MmfwSignInScene::removePlayer(uint index) {
	if (index < _players.size())
		_players.remove_at(index);
	deselect();
}

bool MmfwSignInScene::edit(uint32 id) {
	if (id > kButtonSpace && id <= kLastLetter && _typed.size() < kMaxName) {
		if (id == kSpace && (_typed.empty() || _typed.back() == kSpace))
			return false;
		_typed.push_back(id);
		return true;
	}
	if (id == kButtonBackspace) {
		if (_typed.empty())
			return false;
		_typed.pop_back();
		return true;
	}
	// The space button checks no length.
	if (id == kButtonSpace && !_typed.empty() && _typed.back() != kSpace) {
		_typed.push_back(kSpace);
		return true;
	}
	return false;
}

bool MmfwSignInScene::mapCharacter(char c, uint32 &id) const {
	const byte lower = (c >= 'A' && c <= 'Z') ? c - 'A' + 'a' : (byte)c;
	for (const MmfwScripts::LetterMapEntry &e : _map) {
		if (e.character == lower) {
			id = e.id;
			return true;
		}
	}
	return false;
}

Common::String MmfwSignInScene::toCharacters(const Common::Array<uint32> &ids) const {
	Common::String s;
	for (uint32 id : ids) {
		char c = '?';
		for (const MmfwScripts::LetterMapEntry &e : _map) {
			if (e.id == id) {
				c = e.character;
				break;
			}
		}
		s += c;
	}
	return s;
}

int MmfwSignInScene::getSelectedPlayer() const {
	return _selected >= 0 && _selected < (int)_rows.size() ? _offset + _selected : -1;
}

void MmfwSignInScene::refresh() {
	// 0x44F860: each row shows its player, then the arrows are enabled, and
	// one is disabled at an end.
	const int rows = _rows.size(), count = _players.size();
	const int end = MIN(_offset + rows, count);
	bool up = true, down = true;
	if (_selected < 0 || _selected >= rows) {
		if (_offset == 0)
			up = false;
		if (end == count)
			down = false;
	} else {
		if (_offset == 0 && _selected == 0)
			up = false;
		if (end == count && _selected == rows - 1)
			down = false;
		else if (rows > count && _selected == end - 1)
			down = false;
	}
	_arrowEnabled[0] = up;
	_arrowEnabled[1] = down;
	setButtonEnabled(kButtonUp, up);
	setButtonEnabled(kButtonDown, down);
}

bool MmfwSignInScene::isArrowEnabled(uint32 id) const {
	return id == kButtonUp ? _arrowEnabled[0] : id == kButtonDown ? _arrowEnabled[1] : true;
}

void MmfwSignInScene::deselect() {
	_selected = -1;
	refresh();
}

void MmfwSignInScene::scrollUp() {
	// Case 2: the selection up a row, or the list down by one.
	if (_selected >= 0 && _selected < (int)_rows.size() && _selected - 1 >= 0)
		_selected--;
	else
		_offset--;
	refresh();
}

void MmfwSignInScene::scrollDown() {
	// Case 3: the selection down a row, or the list up by one.
	if (_selected >= 0 && _selected < (int)_rows.size() && _selected + 1 < (int)_rows.size())
		_selected++;
	else
		_offset++;
	refresh();
}

bool MmfwSignInScene::selectRow(int row) {
	if (row < 0 || row >= (int)_rows.size() || _offset + row >= (int)_players.size())
		return false;
	_selected = row;
	refresh();
	return true;
}

int MmfwSignInScene::hitRow(const Common::Point &p) const {
	// Each row's region covers its bar's picture, at its layer + 10, above the
	// buttons (0x432650).
	for (int k = (int)_rows.size() - 1; k >= 0; k--) {
		const Row &r = _rows[k];
		const Common::Rect area(r.record.barX, r.record.barY, r.record.barX + r.bar->w, r.record.barY + r.bar->h);
		if (area.contains(p))
			return k;
	}
	return -1;
}

bool MmfwSignInScene::findRowPoint(int row, Common::Point &p) const {
	if (row < 0 || row >= (int)_rows.size())
		return false;
	const Row &r = _rows[row];
	p = Common::Point(r.record.barX + r.bar->w / 2, r.record.barY + r.bar->h / 2);
	return hitRow(p) == row;
}

MmfwSignInScene::Input MmfwSignInScene::fromButtons(const Changes &c) const {
	Input in;
	in.buttons = c;
	in.rowPressed = -1;
	in.twice = false;
	in.redraw = c.redraw;
	return in;
}

MmfwSignInScene::Input MmfwSignInScene::mouseMoveAt(const Common::Point &p, bool held) {
	if (isLocked())
		return fromButtons(mouseMove(p, held));
	const int row = hitRow(p);
	// Over a row, the buttons below see the mouse leave.
	Input in = fromButtons(mouseMove(row >= 0 ? Common::Point(-1, -1) : p, held));
	if (row != _rowUnder) {
		_rowUnder = row;
		in.redraw = true;
	}
	return in;
}

MmfwSignInScene::Input MmfwSignInScene::mouseDownAt(const Common::Point &p, uint32 time) {
	if (isLocked())
		return fromButtons(mouseDown(p));
	const int row = hitRow(p);
	if (row < 0)
		return fromButtons(mouseDown(p));
	Input in = fromButtons(mouseMove(Common::Point(-1, -1), false));
	in.rowPressed = row;
	in.twice = row == _lastRowPressed && time - _lastRowPressAt <= kDoubleClickTime;
	_lastRowPressed = in.twice ? -1 : row;
	_lastRowPressAt = time;
	return in;
}

MmfwSignInScene::Input MmfwSignInScene::mouseUpAt(const Common::Point &p) {
	if (!isLocked() && hitRow(p) >= 0)
		return fromButtons(mouseUp(Common::Point(-1, -1)));
	return fromButtons(mouseUp(p));
}

void MmfwSignInScene::textLayers(const Common::Array<uint32> &ids, const MmfwFont *font, const Common::Point &at, int layer,
								 Common::Array<Layered> &layers) const {
	if (!font)
		return;
	Common::Array<MmfwTextSprite> sprites;
	layoutText(*font, ids, at, sprites);
	for (const MmfwTextSprite &s : sprites) {
		Layered l;
		l.layer = layer;
		l.at = s.at;
		l.surface = s.surface;
		l.blend = s.blend;
		// A letter has no region (0x432440); a row's region is a box 10
		// layers above its letters, which hitRow() asks first.
		l.blocks = true;
		layers.push_back(l);
	}
}

void MmfwSignInScene::getLayers(Common::Array<Layered> &layers) const {
	if (_nameFont)
		textLayers(_typed, _nameFont, Common::Point(_name.x, _name.y), _name.layer, layers);
	for (uint k = 0; k < _rows.size(); k++) {
		const Row &r = _rows[k];
		// The selected row's bar below its text (0x432650: the row's layer - 5).
		if ((int)k == _selected) {
			Layered l;
			l.layer = (int)r.record.layer - 5;
			l.at = Common::Point(r.record.barX, r.record.barY);
			l.surface = r.bar.get();
			l.blend = r.barBlend;
			// No region: the row's is the box above it.
			l.blocks = true;
			layers.push_back(l);
		}
		const int player = _offset + (int)k;
		if (player >= 0 && player < (int)_players.size())
			textLayers(_players[player], (int)k == _rowUnder ? r.highlight : r.font, Common::Point(r.record.x, r.record.y), r.record.layer, layers);
	}
}

Common::String MmfwSignInScene::hashLayers(const Common::Array<Layered> &layers) const {
	Common::String text;
	for (const Layered &l : layers)
		text += Common::String::format("%d %d %d %s\n", l.layer, l.at.x, l.at.y, hashRgba(l.surface->rawSurface()).c_str());
	Common::MemoryReadStream s((const byte *)text.c_str(), text.size());
	return Common::computeStreamMD5AsString(s);
}

Common::String MmfwSignInScene::hashName() const {
	Common::Array<Layered> layers;
	if (_nameFont)
		textLayers(_typed, _nameFont, Common::Point(_name.x, _name.y), _name.layer, layers);
	return hashLayers(layers);
}

Common::String MmfwSignInScene::hashList() const {
	Common::Array<Layered> layers, all;
	getLayers(all);
	// Every layer but the name's.
	Common::Array<Layered> name;
	if (_nameFont)
		textLayers(_typed, _nameFont, Common::Point(_name.x, _name.y), _name.layer, name);
	for (uint i = name.size(); i < all.size(); i++)
		layers.push_back(all[i]);
	return hashLayers(layers);
}

void MmfwQuitScene::getLayers(Common::Array<Layered> &layers) const {
	for (uint i = 0; i < _player.getSpriteCount(); i++) {
		const MmfwAnimPlayer::Sprite &s = _player.getSprite(i);
		if (!s.visible || !s.surface)
			continue;
		Layered l;
		l.layer = s.layer;
		l.at = s.at;
		l.surface = s.surface.get();
		l.blend = s.blend;
		// Scooby's animation (0x455F10) has no region.
		l.blocks = true;
		layers.push_back(l);
	}
}

bool MmfwLevelScene::load(const MmfwScripts &sc, const TerraglyphEngine &engine, Common::String &summary) {
	const Common::String &fn = sc.getArchive().getFileName();
	const int root = sc.getRoot();
	if (root < 0 || sc.getTypeName(sc.getObject(root).type) != "MummyApplication") {
		warning("MMFW %s: object 0 is not a MummyApplication", fn.c_str());
		return false;
	}
	const int sceneIndex = sc.resolveObject((int32)READ_LE_UINT32(sc.getRecord(root, 0) + MmfwScripts::kApplicationLevelScene));
	if (sceneIndex < 0 || !sc.getLevelScene(sceneIndex, _scene)) {
		warning("MMFW %s: the application has no Level scene", fn.c_str());
		return false;
	}
	if (!loadButtons(sc, engine, _scene.background, _scene.buttons, "Level scene"))
		return false;
	// 0x44E330 binds buttons 0, 1 and 2 to 0x44E600, 0x44E610 and 0x44E620,
	// each of which plays its voice (0x4352F0).
	uint voices = 0;
	for (uint k = 0; k < kLevels; k++) {
		if (findButton(k) < 0)
			warning("MMFW %s: the Level scene lacks its %s button", fn.c_str(), MmfwMystery::kLevelNames[k]);
		const MmfwScripts::Resource &v = _scene.voices[k];
		_voiceOk[k] = !v.isNone() && MmfwScripts::findResource(engine.getResourceArchives(), v, false) != nullptr;
		if (_voiceOk[k])
			voices++;
		else if (!v.isNone())
			warning("MMFW %s: %s's %s voice, 0x%08x, is in no open sounds archive; the button is silent", fn.c_str(),
			        sc.getObject(sceneIndex).name.c_str(), MmfwMystery::kLevelNames[k], v.value);
	}
	summary = Common::String::format("%s from %s: background %s, %u buttons, %u of %u voices, no music (field 4 isn't read; Sign In's plays on)",
	                                 sc.getObject(sceneIndex).name.c_str(), sc.getObject(root).name.c_str(),
	                                 engine.describeResource(_scene.background.value, true).c_str(), _buttons.size(), voices, (uint)kLevels);
	return true;
}

bool MmfwLevelScene::getVoice(uint32 id, MmfwScripts::Resource &voice) const {
	if (id >= (uint32)kLevels || !_voiceOk[id])
		return false;
	voice = _scene.voices[id];
	return true;
}

namespace {

/** What is wrong with a ClueInformation, or an empty string, as the probe checks it */
Common::String checkClue(const MmfwScripts &sc, const TerraglyphEngine &engine, uint index) {
	const MmfwScripts::Object &o = sc.getObject(index);
	MmfwScripts::ClueInformation c;
	if (sc.getTypeSize(o.type) != 32)
		return Common::String::format("a ClueInformation of %u bytes, not 32", sc.getTypeSize(o.type));
	if (o.records != 1 || !sc.getClueInformation(index, c))
		return Common::String::format("%u records, not 1", o.records);
	if (c.suspect < 0 || c.suspect > MmfwMystery::kFinalSuspect)
		return Common::String::format("suspect %d, not 0-5", c.suspect);
	if (c.rule < 0 || c.rule > 2)
		return Common::String::format("level rule %d, not 0-2", c.rule);
	static const char *const kPictures[] = { "picture at rest", "picture under the mouse", "picture pressed" };
	for (uint k = 0; k < 3; k++) {
		// The picture check decodes every member, so finding it is enough.
		if (!c.pictures[k].isNone() && !MmfwScripts::findResource(engine.getResourceArchives(), c.pictures[k], true))
			return Common::String::format("its %s, 0x%08x, is in no open pictures archive", kPictures[k], c.pictures[k].value);
	}
	const Common::String text = checkObjectType(sc, c.text, "Picture", "text");
	return text.empty() ? checkSound(engine, c.voice, "voice") : text;
}

} // End of anonymous namespace

uint checkLevelObjects(const MmfwScripts &sc, const TerraglyphEngine &engine) {
	const char *fn = sc.getArchive().getFileName().c_str();
	static const struct { const char *type; uint16 size; } kSizes[] = {
		{ "LevelScene", 24 }, { "ClueList", 10 }, { "ClueInformation", 32 }, { "SuspectList", 10 }, { "SuspectInformation", 12 }
	};
	const auto sizeFault = [&sc](const MmfwScripts::Object &o) {
		for (uint k = 0; k < ARRAYSIZE(kSizes); k++) {
			if (sc.getTypeName(o.type) == kSizes[k].type && sc.getTypeSize(o.type) != kSizes[k].size)
				return Common::String::format("a %s of %u bytes, not %u", kSizes[k].type, sc.getTypeSize(o.type), kSizes[k].size);
		}
		return Common::String();
	};
	// The suspects first: each clue's suspect must have one.
	Common::Array<int32> suspects;
	for (uint i = 0; i < sc.getCount(); i++) {
		const MmfwScripts::Object &o = sc.getObject(i);
		MmfwScripts::SuspectInformation s;
		if (sc.getTypeName(o.type) == "SuspectInformation" && sizeFault(o).empty() && o.records == 1 && sc.getSuspectInformation(i, s) &&
		    s.id >= 0 && s.id < MmfwMystery::kSuspects && checkSound(engine, s.voice, "voice").empty())
			suspects.push_back(s.id);
	}

	uint objects = 0, failed = 0;
	for (uint i = 0; i < sc.getCount(); i++) {
		const MmfwScripts::Object &o = sc.getObject(i);
		const Common::String &type = sc.getTypeName(o.type);
		Common::String text, fault;
		if (type == "SuspectInformation") {
			MmfwScripts::SuspectInformation s;
			fault = sizeFault(o);
			if (fault.empty() && (o.records != 1 || !sc.getSuspectInformation(i, s)))
				fault = Common::String::format("%u records, not 1", o.records);
			else if (fault.empty() && (s.id < 0 || s.id >= MmfwMystery::kSuspects))
				fault = Common::String::format("suspect ID %d, not 0-4", s.id);
			else if (fault.empty())
				fault = checkSound(engine, s.voice, "voice");
			if (fault.empty())
				text = Common::String::format("suspect %d button %d voice %s", s.id, s.button, probeResource(engine, s.voice, false).c_str());
		} else if (type == "ClueInformation") {
			fault = checkClue(sc, engine, i);
			MmfwScripts::ClueInformation c;
			if (fault.empty() && sc.getClueInformation(i, c))
				text = Common::String::format("clue %d suspect %d rule %d pictures %s, %s, %s text %s voice %s", c.id, c.suspect, c.rule,
				                              probeResource(engine, c.pictures[0], true).c_str(), probeResource(engine, c.pictures[2], true).c_str(),
				                              probeResource(engine, c.pictures[1], true).c_str(), probeObject(sc, c.text).c_str(),
				                              probeResource(engine, c.voice, false).c_str());
		} else if (type == "LevelScene") {
			MmfwScripts::LevelScene s;
			fault = sizeFault(o);
			if (fault.empty() && (o.records != 1 || !sc.getLevelScene(i, s))) {
				fault = Common::String::format("%u records, not 1", o.records);
			} else if (fault.empty()) {
				Common::SharedPtr<Graphics::ManagedSurface> bg;
				bool blend;
				const Common::String wrong = decodeScenePicture(engine, s.background, bg, blend);
				if (!wrong.empty())
					fault = "its background, " + wrong;
				if (fault.empty())
					fault = checkSound(engine, s.music, "music");
				for (uint k = 0; k < MmfwLevelScene::kLevels && fault.empty(); k++)
					fault = checkSound(engine, s.voices[k], Common::String::format("%s voice", MmfwMystery::kLevelNames[k]).c_str());
				if (fault.empty())
					fault = checkObjectType(sc, s.buttons, "ThreeStateButton", "buttons");
				// The voices are bound to the buttons with IDs 0, 1 and 2 (0x44E330).
				Common::Array<MmfwScripts::ThreeStateButton> buttons;
				if (s.buttons >= 0)
					sc.getButtons(s.buttons, buttons);
				for (uint k = 0; k < MmfwLevelScene::kLevels && fault.empty(); k++) {
					bool found = false;
					for (const MmfwScripts::ThreeStateButton &b : buttons)
						found = found || b.id == k;
					if (!found)
						fault = Common::String::format("its buttons have no ID %u, %s", k, MmfwMystery::kLevelNames[k]);
				}
				text = Common::String::format("background %s music %s voices %s, %s, %s buttons %s", probeResource(engine, s.background, true).c_str(),
				                              probeResource(engine, s.music, false).c_str(), probeResource(engine, s.voices[0], false).c_str(),
				                              probeResource(engine, s.voices[1], false).c_str(), probeResource(engine, s.voices[2], false).c_str(),
				                              probeObject(sc, s.buttons).c_str());
			}
		} else if (type == "SuspectList") {
			Common::Array<int> list;
			fault = sizeFault(o);
			if (fault.empty())
				sc.getObjectList(i, "SuspectList", list);
			Common::String lines;
			for (uint r = 0; r < list.size() && fault.empty(); r++) {
				fault = checkObjectType(sc, list[r], "SuspectInformation", "suspect");
				if (!fault.empty())
					fault = Common::String::format("record %u: %s", r, fault.c_str());
				lines += (r ? "\n" : "") + probeObject(sc, list[r]);
			}
			text = Common::String::format("%u suspects, md5 %s", list.size(), md5Of(lines).c_str());
		} else if (type == "ClueList") {
			Common::Array<int> list;
			fault = sizeFault(o);
			if (fault.empty())
				sc.getObjectList(i, "ClueList", list);
			Common::String lines, final;
			uint finals = 0;
			Common::Array<MmfwClue> clues;
			for (uint r = 0; r < list.size() && fault.empty(); r++) {
				fault = checkObjectType(sc, list[r], "ClueInformation", "clue");
				if (!fault.empty()) {
					fault = Common::String::format("record %u: %s", r, fault.c_str());
					break;
				}
				lines += (r ? "\n" : "") + probeObject(sc, list[r]);
				if (list[r] < 0 || !checkClue(sc, engine, list[r]).empty()) {
					fault = Common::String::format("clue %u is object %d, which fails its own check", r, list[r]);
					break;
				}
				MmfwScripts::ClueInformation c;
				sc.getClueInformation(list[r], c);
				if (c.suspect == MmfwMystery::kFinalSuspect) {
					finals++;
					final = probeObject(sc, list[r]);
				} else if (Common::find(suspects.begin(), suspects.end(), c.suspect) == suspects.end()) {
					fault = Common::String::format("clue %u's suspect %d has no SuspectInformation", r, c.suspect);
					break;
				}
				MmfwClue clue;
				clue.object = list[r];
				clue.id = c.id;
				clue.suspect = c.suspect;
				clue.rule = c.rule;
				clues.push_back(clue);
			}
			if (fault.empty() && finals != 1)
				fault = Common::String::format("%u final clues (suspect 5), not 1", finals);
			// At each level, every suspect as culprit has enough clues for the
			// five places, and the others enough for the herrings: Spooky deals
			// 4 and 1, the others 3 and 2.
			for (int level = 0; level < MmfwMystery::kLevels && fault.empty(); level++) {
				const uint need = level == 0 ? 4 : 3;
				for (int32 s : suspects) {
					uint mine = 0, others = 0;
					for (const MmfwClue &c : clues) {
						if (c.suspect == MmfwMystery::kFinalSuspect || !MmfwMystery::isAllowed(c.rule, level))
							continue;
						if (c.suspect == s)
							mine++;
						else
							others++;
					}
					if (mine < need) {
						fault = Common::String::format("suspect %d has %u clues at %s, fewer than %u", s, mine, MmfwMystery::kLevelNames[level], need);
						break;
					}
					if (others < 5 - need) {
						fault = Common::String::format("suspect %d has %u other suspects' clues at %s, fewer than %u", s, others,
						                               MmfwMystery::kLevelNames[level], 5 - need);
						break;
					}
				}
			}
			text = Common::String::format("%u clues, final %s, md5 %s", list.size(), final.c_str(), md5Of(lines).c_str());
		} else {
			continue;
		}
		objects++;
		if (!fault.empty()) {
			debugC(3, kDebugResource, "level %s %u %s %s FAIL: %s", fn, i, o.name.c_str(), type.c_str(), fault.c_str());
			failed++;
		} else {
			debugC(3, kDebugResource, "level %s %u %s %s %s", fn, i, o.name.c_str(), type.c_str(), text.c_str());
		}
	}
	debugC(3, kDebugResource, "level check %s: %u objects, %u failed", fn, objects, failed);
	return failed;
}

bool MmfwSuspectsScene::load(const MmfwScripts &sc, const TerraglyphEngine &engine, MmfwGameState &state, int previous, Common::String &summary) {
	const Common::String &fn = sc.getArchive().getFileName();
	const int root = sc.getRoot();
	if (root < 0 || sc.getTypeName(sc.getObject(root).type) != "MummyApplication") {
		warning("MMFW %s: object 0 is not a MummyApplication", fn.c_str());
		return false;
	}
	const auto field = [&](uint offset) {
		return sc.resolveObject((int32)READ_LE_UINT32(sc.getRecord(root, 0) + offset));
	};
	const int sceneIndex = field(MmfwScripts::kApplicationSuspectsScene);
	if (sceneIndex < 0 || !sc.getSuspectsScene(sceneIndex, _scene)) {
		warning("MMFW %s: the application has no Suspects and Clues scene", fn.c_str());
		return false;
	}
	if (!loadButtons(sc, engine, _scene.background, _scene.buttons, "Suspects and Clues scene", true))
		return false;
	_previous = previous;
	const auto voiceOf = [&](MmfwScripts::Resource voice, const Common::String &owner) {
		if (!voice.isNone() && !MmfwScripts::findResource(engine.getResourceArchives(), voice, false)) {
			warning("%s: %s's voice, 0x%08x, is in no open sounds archive; it is silent", engine.getGameId().c_str(), owner.c_str(), voice.value);
			voice.value = 0xFFFFFFFF;
		}
		return voice;
	};

	// Each suspect not met has its button hidden (0x4117D0 with 0).
	Common::Array<int> list;
	Common::String met, found;
	const int suspects = field(MmfwScripts::kApplicationSuspects);
	if (suspects < 0 || !sc.getObjectList(suspects, "SuspectList", list))
		warning("MMFW %s: the application has no suspects", fn.c_str());
	_suspects.clear();
	for (uint k = 0; k < list.size(); k++) {
		MmfwScripts::SuspectInformation s;
		if (list[k] < 0 || !sc.getSuspectInformation(list[k], s) || s.id < 0 || s.id >= MmfwMystery::kSuspects) {
			warning("MMFW %s: suspect %u of the application's list isn't one; left out", fn.c_str(), k);
			continue;
		}
		Suspect suspect;
		suspect.id = s.id;
		suspect.button = s.button;
		suspect.name = sc.getObject(list[k]).name;
		suspect.voice = voiceOf(s.voice, suspect.name);
		if (findButton(s.button) < 0)
			warning("MMFW %s: %s's button, %d, isn't in the scene", fn.c_str(), suspect.name.c_str(), s.button);
		const uint flag = MmfwMystery::kFlagFirstSuspect + s.id;
		setButtonEnabled(s.button, state.flags[flag] != 0);
		if (state.flags[flag])
			met += Common::String::format("%s%s (flag %u)", met.empty() ? "" : ", ", MmfwMystery::kSuspectNames[s.id], flag);
		_suspects.push_back(suspect);
	}

	// Each clue found gives its button its pictures (0x432010), by the ID in
	// its slot; one not found has its button hidden.
	list.clear();
	const int clues = field(MmfwScripts::kApplicationClues);
	if (clues < 0 || !sc.getObjectList(clues, "ClueList", list))
		warning("MMFW %s: the application has no clues", fn.c_str());
	int newest = -1;
	for (uint k = 0; k < MmfwMystery::kCluesFound; k++) {
		const uint32 button = kButtonFirstClue + k;
		const uint flag = MmfwMystery::kFlagFirstClue + k;
		const uint slot = MmfwMystery::kSlotFirstClue + k;
		_clues[k] = Clue();
		setButtonEnabled(button, false);
		if (!state.flags[flag])
			continue;
		newest = button;
		MmfwScripts::ClueInformation c;
		int object = -1;
		for (uint r = 0; r < list.size() && object < 0; r++) {
			if (list[r] >= 0 && sc.getClueInformation(list[r], c) && (uint32)c.id == state.slots[slot])
				object = list[r];
		}
		if (object < 0) {
			warning("%s: flag %u says clue %u is found, but slot %u holds %d, no clue's ID; its button stays hidden", engine.getGameId().c_str(), flag, k + 1,
			        slot, (int32)state.slots[slot]);
			continue;
		}
		Clue &clue = _clues[k];
		clue.name = sc.getObject(object).name;
		clue.voice = voiceOf(c.voice, clue.name);
		setButtonPictures(engine, button, c.pictures, clue.name);
		Common::Array<MmfwScripts::Picture> text;
		if (c.text >= 0)
			sc.getPictures(c.text, text);
		if (!text.empty()) {
			clue.text = text[0];
			const Common::String wrong = decodeScenePicture(engine, clue.text.picture, clue.surface, clue.blend);
			if (!wrong.empty()) {
				warning("%s: %s's text can't be drawn: %s", engine.getGameId().c_str(), clue.name.c_str(), wrong.c_str());
				clue.surface.reset();
			}
		} else {
			warning("%s: %s has no text to show", engine.getGameId().c_str(), clue.name.c_str());
		}
		found += Common::String::format("%s%s (flag %u)", found.empty() ? "" : ", ", clue.name.c_str(), flag);
	}

	// The newest clue is clicked at the end of the first line, if flag 66 is
	// set; with the final clue in, the done button is hidden and nothing is
	// clicked.
	_final = state.flags[MmfwMystery::kFlagFinalClue] != 0;
	const bool fresh = state.flags[MmfwMystery::kFlagNewClue] != 0;
	state.flags[MmfwMystery::kFlagNewClue] = 0;
	_newClue = fresh && !_final ? newest : -1;
	if (_final)
		setButtonEnabled(kButtonDone, false);
	_idle.clear();
	_nextIdle = 0;
	const int lines = _final ? _scene.finalIdle : _scene.idle;
	if (lines >= 0)
		sc.getSounds(lines, _idle);

	summary = Common::String::format("%s from %s: background %s, %u buttons; suspects met: %s; clues found: %s; %s; flag 66 was %u",
	                                 sc.getObject(sceneIndex).name.c_str(), sc.getObject(root).name.c_str(),
	                                 engine.describeResource(_scene.background.value, true).c_str(), _buttons.size(), met.empty() ? "none" : met.c_str(),
	                                 found.empty() ? "none" : found.c_str(), _final ? "the final clue is in, so no done button" : "the done button",
	                                 fresh ? 1 : 0);
	return true;
}

MmfwSuspectsScene::Action MmfwSuspectsScene::say(MmfwScripts::Resource sound, const Common::String &what) const {
	Action a;
	a.kind = sound.isNone() ? Action::kNone : Action::kSay;
	a.sound = sound;
	a.what = what;
	return a;
}

MmfwSuspectsScene::Action MmfwSuspectsScene::start(uint32 now) {
	_waiting = true;
	_idleFrom = now;
	return say(_final ? _scene.finalArrival : _scene.arrival, _final ? "the line with the final clue in" : "the arrival line");
}

MmfwSuspectsScene::Action MmfwSuspectsScene::update(uint32 now, bool playing) {
	if (_waiting) {
		if (playing)
			return Action();
		// 0x43C110 puts in the normal state, then 0x45E690 clicks the new clue.
		_waiting = false;
		if (_newClue >= 0) {
			const uint32 id = _newClue;
			_newClue = -1;
			Action a = click(id, now);
			a.what = "the new clue, clicked at the line's end: " + a.what;
			return a;
		}
		return Action();
	}
	if (!_scene.idleTime || _idle.empty() || now - _idleFrom < _scene.idleTime)
		return Action();
	// 0x45D4C0: the next line, in turn, and the timer again.
	const uint k = _nextIdle;
	_nextIdle = (_nextIdle + 1) % _idle.size();
	_idleFrom = now;
	return say(_idle[k], Common::String::format("idle line %u of %u", k + 1, _idle.size()));
}

MmfwSuspectsScene::Action MmfwSuspectsScene::click(uint32 id, uint32 now) {
	Action a;
	if (_waiting) {
		a.what = "nothing, the arrival line is playing";
		return a;
	}
	_idleFrom = now;
	if (id == kButtonDone) {
		a.kind = Action::kLeave;
		a.scene = _previous == kBoatTripScene ? kDigSiteScene : _previous;
		a.what = Common::String::format("done: back to scene %d", a.scene);
		return a;
	}
	if (id >= kButtonFirstClue && id < kButtonFirstClue + MmfwMystery::kCluesFound) {
		const Clue &c = _clues[id - kButtonFirstClue];
		return say(c.voice, c.name.empty() ? Common::String("a clue not found") : c.name + "'s voice");
	}
	for (const Suspect &s : _suspects) {
		if ((uint32)s.button != id)
			continue;
		if (!_final)
			return say(s.voice, s.name + "'s voice");
		a.kind = Action::kAccuse;
		a.scene = kFinaleScene;
		a.suspect = s.id;
		a.what = Common::String::format("%s accused: scene %d", s.name.c_str(), a.scene);
		return a;
	}
	a.what = Common::String::format("nothing, button %u is no one's", id);
	return a;
}

int MmfwSuspectsScene::getTextButton() const {
	if (_hovered < 0)
		return -1;
	const uint32 id = _buttons[_hovered].record.id;
	return id >= kButtonFirstClue && id < kButtonFirstClue + MmfwMystery::kCluesFound && _clues[id - kButtonFirstClue].surface ? (int)id : -1;
}

Common::String MmfwSuspectsScene::getOwner(uint32 id) const {
	if (id >= kButtonFirstClue && id < kButtonFirstClue + MmfwMystery::kCluesFound)
		return _clues[id - kButtonFirstClue].name;
	for (const Suspect &s : _suspects) {
		if ((uint32)s.button == id)
			return s.name;
	}
	return Common::String();
}

void MmfwSuspectsScene::getLayers(Common::Array<Layered> &layers) const {
	// 0x45E920 and 0x45EBD0: the text of the clue under the mouse.
	const int id = getTextButton();
	if (id < 0)
		return;
	const Clue &c = _clues[id - kButtonFirstClue];
	Layered l;
	l.layer = c.text.layer;
	l.at = Common::Point(c.text.x, c.text.y);
	l.surface = c.surface.get();
	l.blend = c.blend;
	// A NeverOnPictureVisual (0x45EB08): it never hits (0x4470D0).
	l.blocks = false;
	layers.push_back(l);
}

namespace {

/** A DiaryScene's three object fields, at 4, 8 and 0xC; 0x449E70 doesn't read 0 */
struct DiaryFields {
	int buttons = -1;
	int animation = -1; // an AnimationInstance
	int pages = -1;     // a PageSetList
};

/** The AnimationInstance's one record: an Animation, its place and layer */
struct AnimationInstance {
	int animation = -1;
	int16 x = 0, y = 0;
	uint16 layer = 0;
};

/**
 * What is wrong with DiaryScene @p index, or "", with its fields, its
 * instance, the labels of its pages and the Animation's, as 0x449E70 and
 * 0x449C50 read them (WP-163).
 */
Common::String readDiary(const MmfwScripts &sc, const TerraglyphEngine &engine, uint index, DiaryFields &f, AnimationInstance &inst,
                         Common::Array<int16> &pages, MmfwAnimation &anim) {
	const MmfwScripts::Object &o = sc.getObject(index);
	if (sc.getTypeName(o.type) != "DiaryScene")
		return Common::String::format("a %s, not a DiaryScene", sc.getTypeName(o.type).c_str());
	if (sc.getTypeSize(o.type) != 16)
		return Common::String::format("a DiaryScene of %u bytes, not 16", sc.getTypeSize(o.type));
	if (o.records != 1)
		return Common::String::format("%u records, not 1", o.records);
	const byte *r = sc.getRecord(index, 0);
	f.buttons = sc.resolveObject((int32)READ_LE_UINT32(r + 4));
	f.animation = sc.resolveObject((int32)READ_LE_UINT32(r + 8));
	f.pages = sc.resolveObject((int32)READ_LE_UINT32(r + 12));
	Common::String fault = checkObjectType(sc, f.buttons, "ThreeStateButton", "buttons");
	if (fault.empty())
		fault = checkObjectType(sc, f.animation, "AnimationInstance", "animation");
	if (fault.empty())
		fault = checkObjectType(sc, f.pages, "PageSetList", "pages");
	if (fault.empty() && (f.buttons < 0 || f.animation < 0 || f.pages < 0))
		fault = Common::String::format("its %s none", f.buttons < 0 ? "buttons are" : f.animation < 0 ? "animation is" : "pages are");
	if (!fault.empty())
		return fault;
	// Buttons 0, the room's picture, and 1, the next page (0x449BC0).
	Common::Array<MmfwScripts::ThreeStateButton> buttons;
	sc.getButtons(f.buttons, buttons);
	Common::Array<uint32> ids;
	for (const MmfwScripts::ThreeStateButton &b : buttons)
		ids.push_back(b.id);
	Common::sort(ids.begin(), ids.end());
	if (ids.size() != 2 || ids[0] != MmfwDiaryScene::kButtonRoom || ids[1] != MmfwDiaryScene::kButtonNextPage) {
		Common::String list;
		for (uint32 id : ids)
			list += Common::String::format("%s%u", list.empty() ? "" : " ", id);
		return Common::String::format("its buttons are IDs %s, not 0 and 1", list.empty() ? "none" : list.c_str());
	}
	const MmfwScripts::Object &io = sc.getObject(f.animation);
	if (sc.getTypeSize(io.type) != 10 || io.records != 1)
		return Common::String::format("its animation, object %d %s, has %u records of %u bytes, not 1 of 10", f.animation, io.name.c_str(), io.records,
		                              sc.getTypeSize(io.type));
	const byte *ir = sc.getRecord(f.animation, 0);
	inst.animation = sc.resolveObject((int32)READ_LE_UINT32(ir));
	inst.x = (int16)READ_LE_UINT16(ir + 4);
	inst.y = (int16)READ_LE_UINT16(ir + 6);
	inst.layer = READ_LE_UINT16(ir + 8);
	if (inst.animation < 0 || !anim.load(sc, inst.animation, engine.getResourceArchives()) || !anim.getFault().empty())
		return Common::String::format("its animation instance, object %d %s, names no Animation that passes", f.animation, io.name.c_str());
	// Each page is a label of the animation, the record's u16 at 2 (0x449C50).
	const MmfwScripts::Object &po = sc.getObject(f.pages);
	if (sc.getTypeSize(po.type) != 10)
		return Common::String::format("its pages, object %d %s, are records of %u bytes, not 10", f.pages, po.name.c_str(), sc.getTypeSize(po.type));
	if (!po.records)
		return Common::String::format("its pages, object %d %s, are empty", f.pages, po.name.c_str());
	pages.clear();
	for (uint k = 0; k < po.records; k++)
		pages.push_back((int16)READ_LE_UINT16(sc.getRecord(f.pages, k) + 2));
	return Common::String();
}

/** Whether @p anim has a frame with @p label */
bool hasLabel(const MmfwAnimation &anim, int16 label) {
	return Common::find(anim.getLabels().begin(), anim.getLabels().end(), label) != anim.getLabels().end();
}

} // End of anonymous namespace

bool MmfwDiaryScene::load(const MmfwScripts &sc, TerraglyphEngine &engine, const Graphics::ManagedSurface &room, int previous, Common::String &summary) {
	const Common::String &fn = sc.getArchive().getFileName();
	const int root = sc.getRoot();
	if (root < 0 || sc.getTypeName(sc.getObject(root).type) != "MummyApplication") {
		warning("MMFW %s: object 0 is not a MummyApplication", fn.c_str());
		return false;
	}
	const int index = sc.resolveObject((int32)READ_LE_UINT32(sc.getRecord(root, 0) + kApplicationDiaryScene));
	if (index < 0) {
		warning("MMFW %s: the application has no Diary", fn.c_str());
		return false;
	}
	_name = sc.getObject(index).name;
	DiaryFields f;
	AnimationInstance inst;
	MmfwAnimation anim;
	Common::Array<int16> labels;
	const Common::String fault = readDiary(sc, engine, index, f, inst, labels, anim);
	if (!fault.empty()) {
		warning("MMFW %s: the Diary, object %d %s, can't be built: %s", fn.c_str(), index, _name.c_str(), fault.c_str());
		return false;
	}
	_pages.clear();
	for (uint k = 0; k < labels.size(); k++) {
		if (hasLabel(anim, labels[k]))
			_pages.push_back(labels[k]);
		else
			warning("MMFW %s: the Diary's page %u, in object %d %s, names label %d, which %s hasn't; the page is left out", fn.c_str(), k + 1, f.pages,
			        sc.getObject(f.pages).name.c_str(), labels[k], anim.getName().c_str());
	}
	if (_pages.empty()) {
		warning("MMFW %s: the Diary, object %d %s, has no page to show", fn.c_str(), index, _name.c_str());
		return false;
	}

	// The buttons, with no background: button 0 has no pictures in its
	// record, and the constructor gives it the stage's surface (+0x4FC) for
	// all three (0x40E2B0, 0x432010). Here that is the room as last drawn.
	MmfwScripts::Resource none;
	none.value = 0xFFFFFFFF;
	Common::Array<MmfwScripts::ThreeStateButton> records;
	sc.getButtons(f.buttons, records);
	_buttons.clear();
	_hovered = -1;
	_locked = false;
	_backgroundResource = none;
	Common::SharedPtr<Graphics::ManagedSurface> still(new Graphics::ManagedSurface());
	still->create(640, 480, Graphics::PixelFormat::createFormatRGBA32());
	still->clear(still->format.RGBToColor(0, 0, 0));
	still->blitFrom(room, Common::Point(0, 0));
	_background = still;
	_backgroundBlend = false;
	for (const MmfwScripts::ThreeStateButton &r : records) {
		Button b;
		b.record = r;
		b.state = kAtRest;
		b.pressed = false;
		b.enabled = true;
		for (uint s = 0; s < 3; s++) {
			b.blend[s] = false;
			if (r.id == kButtonRoom) {
				b.pictures[s] = still;
				continue;
			}
			const Common::String wrong = decodeScenePicture(engine, r.pictures[s], b.pictures[s], b.blend[s]);
			if (wrong.empty())
				continue;
			if (s == kAtRest) {
				warning("MMFW %s: the Diary's button %u, in object %d %s, can't be drawn: %s", fn.c_str(), r.id, f.buttons,
				        sc.getObject(f.buttons).name.c_str(), wrong.c_str());
				return false;
			}
			warning("MMFW %s: button %u's state %u, %s; it shows its picture at rest", fn.c_str(), r.id, s, wrong.c_str());
			b.pictures[s] = b.pictures[kAtRest];
			b.blend[s] = b.blend[kAtRest];
		}
		uint at = _buttons.size();
		while (at > 0 && _buttons[at - 1].record.layer > r.layer)
			at--;
		_buttons.insert_at(at, b);
	}

	// The page player (0x449C50): the instance's animation at its layer, key
	// 0 registered. The instance's place is (0, 0) in Jinx; the player draws
	// each sprite where its steps put it.
	if (inst.x != 0 || inst.y != 0)
		warning("MMFW %s: the Diary's animation is placed at (%d, %d); it is drawn at (0, 0)", fn.c_str(), inst.x, inst.y);
	if (!_player.load(sc, inst.animation, engine, (int16)inst.layer))
		return false;
	_player.registerKey(kHoldKey);
	_player.keepSounds(true);
	_place = 0;
	_page = 0;
	_held = false;
	_previous = previous;

	Common::String list;
	for (int16 l : _pages)
		list += Common::String::format("%s%d", list.empty() ? "" : " ", l);
	summary = Common::String::format("%s: the room's picture as button 0, %s at layer %u, pages at labels %s, back to scene %d", _name.c_str(),
	                                 anim.getName().c_str(), inst.layer, list.c_str(), previous);
	return true;
}

MmfwDiaryScene::Action MmfwDiaryScene::play(const char *how) {
	// The label at the list's place, from its start (0x4064F0), which stops
	// the page before it, and its voice, at the click. The place moves on,
	// and past the end goes back to the first (0x44A690).
	Action a;
	a.kind = Action::kPage;
	a.page = _place + 1;
	a.label = _pages[_place];
	_page = a.page;
	_player.playLabel(a.label);
	_held = false;
	_place = (_place + 1) % _pages.size();
	a.what = Common::String::format("%s: page %u, label %d; the next is page %u", how, a.page, a.label, _place + 1);
	return a;
}

MmfwDiaryScene::Action MmfwDiaryScene::start() {
	return play("the first page");
}

MmfwDiaryScene::Action MmfwDiaryScene::click(uint32 id) {
	if (id != kButtonRoom)
		return play(Common::String::format("button %u", id).c_str());
	// The room's picture: the application's +0x6C with the scene kept at
	// +0x80, the one the Diary was opened from.
	Action a;
	a.kind = Action::kLeave;
	a.scene = _previous;
	a.what = Common::String::format("button 0, the room's picture: back to scene %d", _previous);
	return a;
}

MmfwDiaryScene::Action MmfwDiaryScene::escape() {
	Action a;
	a.kind = Action::kLeave;
	a.scene = _previous;
	a.what = Common::String::format("Escape: back to scene %d", _previous);
	return a;
}

bool MmfwDiaryScene::update(uint32 now) {
	const bool ran = _player.update(now);
	// Key 0's callback holds the animation for ever (0x406530 with 0x7FFFFFFF).
	for (int32 key = _player.takeFiredKey(); key >= 0; key = _player.takeFiredKey()) {
		if (key == kHoldKey)
			_held = true;
	}
	return ran;
}

void MmfwDiaryScene::getLayers(Common::Array<Layered> &layers) const {
	for (uint i = 0; i < _player.getSpriteCount(); i++) {
		const MmfwAnimPlayer::Sprite &sp = _player.getSprite(i);
		if (!sp.visible || !sp.surface)
			continue;
		Layered l;
		l.layer = sp.layer;
		l.at = sp.at;
		l.surface = sp.surface.get();
		l.blend = sp.blend;
		// TDdiary's pages have no region: they block button 0 (WP-163).
		l.blocks = true;
		layers.push_back(l);
	}
}

uint checkDiaryObjects(const MmfwScripts &sc, const TerraglyphEngine &engine) {
	const char *fn = sc.getArchive().getFileName().c_str();
	uint objects = 0, failed = 0;
	for (uint i = 0; i < sc.getCount(); i++) {
		const MmfwScripts::Object &o = sc.getObject(i);
		if (sc.getTypeName(o.type) != "DiaryScene")
			continue;
		objects++;
		DiaryFields f;
		AnimationInstance inst;
		MmfwAnimation anim;
		Common::Array<int16> pages;
		Common::String fault = readDiary(sc, engine, i, f, inst, pages, anim);
		for (uint k = 0; k < pages.size() && fault.empty(); k++) {
			if (!hasLabel(anim, pages[k]))
				fault = Common::String::format("page %u names label %d, which %s hasn't", k + 1, pages[k], anim.getName().c_str());
		}
		if (!fault.empty()) {
			debugC(3, kDebugResource, "diary %s %u %s DiaryScene FAIL: %s", fn, i, o.name.c_str(), fault.c_str());
			failed++;
			continue;
		}
		Common::String labels;
		for (int16 l : pages)
			labels += Common::String::format("%s%d", labels.empty() ? "" : " ", l);
		debugC(3, kDebugResource, "diary %s %u %s DiaryScene buttons %s animation %s, %s at (%d, %d) layer %u pages %s, labels %s", fn, i, o.name.c_str(),
		       probeObject(sc, f.buttons).c_str(), probeObject(sc, f.animation).c_str(), probeObject(sc, inst.animation).c_str(), inst.x, inst.y,
		       inst.layer, probeObject(sc, f.pages).c_str(), labels.c_str());
	}
	debugC(3, kDebugResource, "diary check %s: %u objects, %u failed", fn, objects, failed);
	return failed;
}

uint checkSuspectsObjects(const MmfwScripts &sc, const TerraglyphEngine &engine) {
	const char *fn = sc.getArchive().getFileName().c_str();
	uint objects = 0, failed = 0;
	for (uint i = 0; i < sc.getCount(); i++) {
		const MmfwScripts::Object &o = sc.getObject(i);
		if (sc.getTypeName(o.type) != "SuspectsAndCluesScene")
			continue;
		objects++;
		Common::String fault;
		MmfwScripts::SuspectsScene s = {};
		if (sc.getTypeSize(o.type) != 32)
			fault = Common::String::format("a SuspectsAndCluesScene of %u bytes, not 32", sc.getTypeSize(o.type));
		else if (o.records != 1 || !sc.getSuspectsScene(i, s))
			fault = Common::String::format("%u records, not 1", o.records);
		if (fault.empty()) {
			Common::SharedPtr<Graphics::ManagedSurface> bg;
			bool blend;
			const Common::String wrong = decodeScenePicture(engine, s.background, bg, blend);
			if (!wrong.empty())
				fault = "its background, " + wrong;
		}
		if (fault.empty())
			fault = checkSound(engine, s.music, "music");
		if (fault.empty())
			fault = checkSound(engine, s.arrival, "arrival line");
		if (fault.empty())
			fault = checkSound(engine, s.finalArrival, "line with the final clue in");
		if (fault.empty())
			fault = checkObjectType(sc, s.buttons, "ThreeStateButton", "buttons");
		if (fault.empty()) {
			// Button 0 is done, 6 to 11 the clues'; and each suspect's own.
			Common::Array<MmfwScripts::ThreeStateButton> buttons;
			if (s.buttons >= 0)
				sc.getButtons(s.buttons, buttons);
			const auto has = [&buttons](int32 id) {
				for (const MmfwScripts::ThreeStateButton &b : buttons) {
					if (b.id == (uint32)id)
						return true;
				}
				return false;
			};
			if (!has(MmfwSuspectsScene::kButtonDone))
				fault = "its buttons have no ID 0, done";
			for (int k = 0; k < MmfwMystery::kCluesFound && fault.empty(); k++) {
				if (!has(MmfwSuspectsScene::kButtonFirstClue + k))
					fault = Common::String::format("its buttons have no ID %d, clue %d's", MmfwSuspectsScene::kButtonFirstClue + k, k + 1);
			}
			for (uint k = 0; k < sc.getCount() && fault.empty(); k++) {
				MmfwScripts::SuspectInformation who;
				if (sc.getSuspectInformation(k, who) && checkSound(engine, who.voice, "voice").empty() && !has(who.button))
					fault = Common::String::format("its buttons have no ID %d, suspect %d's", who.button, who.id);
			}
		}
		const int lines[2] = { s.idle, s.finalIdle };
		for (uint k = 0; k < 2 && fault.empty(); k++) {
			fault = checkObjectType(sc, lines[k], "Sound", "idle lines");
			if (fault.empty() && (lines[k] < 0 || !sc.getObject(lines[k]).records))
				fault = Common::String::format("its idle lines at %u are empty", 20 + 4 * k);
		}
		if (fault.empty() && (int32)s.idleTime <= 0)
			fault = Common::String::format("its idle time is %d ms", (int32)s.idleTime);
		if (!fault.empty()) {
			debugC(3, kDebugResource, "suspects %s %u %s SuspectsAndCluesScene FAIL: %s", fn, i, o.name.c_str(), fault.c_str());
			failed++;
			continue;
		}
		debugC(3, kDebugResource, "suspects %s %u %s SuspectsAndCluesScene background %s music %s lines %s, %s buttons %s idle %s, %s time %u", fn, i,
		       o.name.c_str(), probeResource(engine, s.background, true).c_str(), probeResource(engine, s.music, false).c_str(),
		       probeResource(engine, s.arrival, false).c_str(), probeResource(engine, s.finalArrival, false).c_str(), probeObject(sc, s.buttons).c_str(),
		       probeObject(sc, s.idle).c_str(), probeObject(sc, s.finalIdle).c_str(), s.idleTime);
	}
	debugC(3, kDebugResource, "suspects check %s: %u objects, %u failed", fn, objects, failed);
	return failed;
}

} // End of namespace Terraglyph
