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
#include "common/textconsole.h"
#include "common/util.h"

#include "terraglyph/terraglyph.h"
#include "terraglyph/mmfw_archive.h"
#include "terraglyph/mmfw_input.h"
#include "terraglyph/mmfw_picture.h"

namespace Terraglyph {

namespace {


/** A picture field as the probe writes it: "<archive> <member>" */
Common::String probeName(const TerraglyphEngine &engine, MmfwScripts::Resource r) {
	const MmfwArchive *a = MmfwScripts::findResource(engine.getResourceArchives(), r, true);
	return a ? Common::String::format("%s %u", a->getFileName().c_str(), r.getMember()) : Common::String::format("0x%08x", r.value);
}

/** The alpha of a decoded picture's pixel */
uint8 alphaAt(const Graphics::ManagedSurface &s, int x, int y) {
	uint8 a, r, g, b;
	s.format.colorToARGB(s.getPixel(x, y), a, r, g, b);
	return a;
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
                                  const char *what) {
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
		for (uint s = 0; s < 3; s++) {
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
		drawUpTo(b.record.layer);
		const Common::Point at(b.record.x, b.record.y);
		drawPicture(frame, *b.pictures[b.state], at, b.blend[b.state]);
	}
	drawUpTo(0x7FFFFFFF);
}

int MmfwButtonScene::hitTest(const Common::Point &p) const {
	// Inside the picture, on a pixel the game counts as opaque: its
	// transparency (0x412E70) at most the threshold at 0x4CD15C, which is 0.
	for (int i = (int)_buttons.size() - 1; i >= 0; i--) {
		const Button &b = _buttons[i];
		const Graphics::ManagedSurface &s = *b.pictures[b.state];
		const int x = p.x - b.record.x, y = p.y - b.record.y;
		if (x >= 0 && y >= 0 && x < s.w && y < s.h && alphaAt(s, x, y) == 255)
			return i;
	}
	return -1;
}

bool MmfwButtonScene::findPoint(uint index, Common::Point &p) const {
	// Opaque in all three states, nearest the middle row first.
	const Button &b = _buttons[index];
	const int w = b.pictures[0]->w, h = b.pictures[0]->h;
	for (int d = 0; d < h; d++) {
		const int y = h / 2 + ((d & 1) ? (d + 1) / 2 : -(d / 2));
		if (y < 0 || y >= h)
			continue;
		for (int x = 0; x < w; x++) {
			bool opaque = true;
			for (uint s = 0; s < 3 && opaque; s++) {
				const Graphics::ManagedSurface &pic = *b.pictures[s];
				opaque = x < pic.w && y < pic.h && alphaAt(pic, x, y) == 255;
			}
			const Common::Point at(b.record.x + x, b.record.y + y);
			if (!opaque || hitTest(at) != (int)index)
				continue;
			// Covered by no button above in any state.
			bool covered = false;
			for (uint j = index + 1; j < _buttons.size() && !covered; j++) {
				const Button &o = _buttons[j];
				for (uint s = 0; s < 3 && !covered; s++) {
					const Graphics::ManagedSurface &pic = *o.pictures[s];
					const int ox = at.x - o.record.x, oy = at.y - o.record.y;
					covered = ox >= 0 && oy >= 0 && ox < pic.w && oy < pic.h && alphaAt(pic, ox, oy) == 255;
				}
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
	const int x = p.x - _x, y = p.y - _record.y0;
	return x >= 0 && y >= 0 && x < _knob->w && y < _knob->h && alphaAt(*_knob, x, y) == 255;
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
			if (alphaAt(*_knob, x, y) == 255) {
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
		layers.push_back(l);
	}
}
} // End of namespace Terraglyph
