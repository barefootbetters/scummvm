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


#include "common/endian.h"
#include "common/events.h"
#include "common/system.h"
#include "common/textconsole.h"
#include "common/memstream.h"
#include "common/config-manager.h"
#include "common/file.h"
#include "common/fs.h"

#include "graphics/paletteman.h"
#include "graphics/blit.h"
#include "graphics/cursorman.h"

#include "image/png.h"

#include "sky/disk.h"
#include "sky/logic.h"
#include "sky/screen.h"
#include "sky/compact.h"
#include "sky/sky.h"
#include "sky/skydefs.h"
#include "sky/struc.h"

namespace Sky {

uint8 Screen::_top16Colors[16*3] = {
	0, 0, 0,
	38, 38, 38,
	63, 63, 63,
	0, 0, 0,
	0, 0, 0,
	0, 0, 0,
	0, 0, 0,
	54, 54, 54,
	45, 47, 49,
	32, 31, 41,
	29, 23, 37,
	23, 18, 30,
	49, 11, 11,
	39, 5, 5,
	29, 1, 1,
	63, 63, 63
};

void Screen::setIcon(int idx, int x, int y) {
	if (idx < 0 || idx >= NUM_UI_ICONS)
		return;

	_uiIcon[idx].set(x, y);
}

void Screen::drawIbassIcon() {
	for (int i = 0; i < NUM_PROXIMITY_ICONS; i ++) {
		if (_proximityIcon[i]._visible || _proximityIcon[i]._alpha > 0.0f) {
			Graphics::Surface *currentFrame = _proximityIcon[i]._anim->_frames[_proximityIcon[i]._curFrame];
			if ((_proximityIcon[i]._x + currentFrame->w) <= _screen32.w)
				Graphics::alphaBlit((byte *)_screen32.getBasePtr(_proximityIcon[i]._x, _proximityIcon[i]._y), (const byte *)currentFrame->getPixels(), _screen32.pitch, currentFrame->pitch, currentFrame->w, currentFrame->h, _screen32.format, currentFrame->format, 0, (uint8)(_proximityIcon[i]._alpha * 255));
		}
	}
	for (int i = 0; i < NUM_UI_ICONS; i++) {
		if (_uiIcon[i]._visible) {

			// get the current animation frame
			Graphics::Surface *currentFrame = _uiIcon[i]._anim->_frames[_uiIcon[i]._curFrame];
			Graphics::alphaBlit((byte *)_screen32.getBasePtr(_uiIcon[i]._x, _uiIcon[i]._y), (const byte *)currentFrame->getPixels(), _screen32.pitch, currentFrame->pitch, currentFrame->w, currentFrame->h, _screen32.format, currentFrame->format, 0, 255);
		}

	}
}

void Screen::drawIbassInventory() {
	for (int i = 0; i < NUM_INV_ICONS; i++) {
		if (_invIcon[i]._visible) {

			// get the current animation frame
			Graphics::Surface *currentFrame = _invIcon[i]._anim->_frames[_invIcon[i]._curFrame];

			_screen32.copyRectToSurfaceWithKey(*currentFrame, _invIcon[i]._x, _invIcon[i]._y, Common::Rect(currentFrame->w, currentFrame->h), _screen32.format.ARGBToColor(0x00, 0xFF, 0xFF, 0xFF));
		}
	}
}

void Screen::initIbassIcon(int idx, const char *filename) {
	_uiIcon[idx]._anim = _skyDisk->loadAnim(filename, _screen32.format);
}

void Screen::clearIbassIcon(int idx, bool fade = true) {
	_uiIcon[idx]._visible = false;

	if (!fade)
		_uiIcon[idx]._alpha = 0.0f;
}

void Screen::setProximityIcon(int idx, int x, int y, float alpha, int frame) {
	if (idx < 0 || idx >= NUM_PROXIMITY_ICONS)
		return;

	_proximityIcon[idx].set(x, y, alpha);
	_proximityIcon[idx]._animating = true;
	_proximityIcon[idx]._curFrame = frame;
}

void Screen::setProximityNotAnimate(int idx) {
	if (idx < 0 || idx >= NUM_PROXIMITY_ICONS)
		return;

	_proximityIcon[idx]._animating = false;
	_proximityIcon[idx]._curFrame = 2;
}

void Screen::clearAllIbassIcons(bool fade = true) {
	for (int i = 0; i < NUM_UI_ICONS; i++)
		clearIbassIcon(i, fade);
}

void Screen::clearProximityIcon(int idx, bool fade) {
	if (idx < 0 || idx >= NUM_PROXIMITY_ICONS)
		return;

	_proximityIcon[idx]._visible = false;

	if (!fade)
		_proximityIcon[idx]._alpha = 0.0f;
}

void Screen::clearAllProximityIcons(bool fade) {
	for (int i = 0; i < NUM_PROXIMITY_ICONS; i++) {
		clearProximityIcon(i, fade);
	}
}

void Screen::setDragIcon(int frame, bool highlighted) {
	_dragIcon._anim = _invAnim[getInventoryAnimIdx(frame)];
	_dragIcon.set(0, 0);
	_dragIcon._curFrame = highlighted ? 1 : 0;
}

void Screen::clearDragIcon() {
	_dragIcon._visible = false;
}

void Screen::setDragIconHighlight(bool highlighted) {
	_dragIcon._curFrame = highlighted ? 1 : 0;
}

bool Screen::isUIOpen() {
	for (int i = 0; i < NUM_UI_ICONS; i++) {
		if (_uiIcon[i]._visible)
			return true;
	}
	return false;
}

static Screen *s_hdScreen = nullptr;

Screen::Screen(OSystem *pSystem, Disk *pDisk, SkyCompact *skyCompact) {
	_system = pSystem;
	_skyDisk = pDisk;
	_skyCompact = skyCompact;

	uint8 tmpPal[VGA_COLORS * 3];

	_gameGrid = (uint8 *)malloc(GRID_X * GRID_Y * 2);
	forceRefresh();

	_currentScreen = NULL;
	_scrollScreen = NULL;

	if (SkyEngine::isHd())
		_screen32.create(GAME_SCREEN_WIDTH * SkyEngine::kHdScale, SkyEngine::_hdHeight, _system->getScreenFormat());
	else
		_screen32.create(GAME_SCREEN_WIDTH, FULL_SCREEN_HEIGHT, _system->getScreenFormat());

	_hdItem = 0;
	_hdRgb = nullptr;
	_hdCut = nullptr;
	_hdStill = nullptr;
	_hdClean = nullptr;
	_hdSeqFile = 0;
	_hdSeqFrame = 0;
	_hdSeqRgb = nullptr;
	_hdSeqItem = false;
	_hdSeqL0 = _hdSeqBase = _hdSeqClean = nullptr;
	_hdDump = ConfMan.hasKey("sky_hd_dump");
	_hdSprOn = !(ConfMan.hasKey("sky_hd_sprites_off") && ConfMan.getBool("sky_hd_sprites_off"));
	if (_hdSprOn) {
		hdLoadPlaces();
		hdLoadColourFrames();
	}
	memset(_hdFg, 0, sizeof(_hdFg));
	for (int i = 0; i < 3; i++) {
		_hdFonts[i] = nullptr;
		_hdFontTried[i] = false;
	}
	s_hdScreen = this;
	_hdRows = GAME_SCREEN_HEIGHT;
	_hdIdentity = true;
	_hdLutValid = false;
	_hdPanel = nullptr;
	memset(_hdPalA, 0, sizeof(_hdPalA));
	memset(_hdLutPal, 0, sizeof(_hdLutPal));

	//blank the first 240 colors of the palette
	memset(tmpPal, 0, GAME_COLORS * 3);

	//set the remaining colors
	for (int i = 0; i < (VGA_COLORS-GAME_COLORS); i++) {
		tmpPal[3 * GAME_COLORS + i * 3 + 0] = (_top16Colors[i * 3 + 0] << 2) + (_top16Colors[i * 3 + 0] >> 4);
		tmpPal[3 * GAME_COLORS + i * 3 + 1] = (_top16Colors[i * 3 + 1] << 2) + (_top16Colors[i * 3 + 1] >> 4);
		tmpPal[3 * GAME_COLORS + i * 3 + 2] = (_top16Colors[i * 3 + 2] << 2) + (_top16Colors[i * 3 + 2] >> 4);
	}

	//set the palette
	if (!SkyEngine::isIbass() && _system->getScreenFormat().bytesPerPixel == 1)
		_system->getPaletteManager()->setPalette(tmpPal, 0, VGA_COLORS);
	memcpy(_palette, tmpPal, sizeof(_palette));
	hdSyncCursorPalette();
	_currentPalette = 0;
	_paletteDirty = true;

	_seqInfo.nextFrame = _seqInfo.framesLeft = 0;
	_seqInfo.seqData = _seqInfo.seqDataPos = NULL;
	_seqInfo.running = false;

	for (int i = 0; i < NUM_UI_ICONS; i++) {
		_uiIcon[i]._visible = false;
		_uiIcon[i]._anim = nullptr;
		_uiIcon[i]._x = 0;
		_uiIcon[i]._y = 0;
		_uiIcon[i]._alpha = 0.0f;
	}

	for (int i = 0; i < NUM_PROXIMITY_ICONS; i++) {
		_proximityIcon[i]._visible = false;
		_proximityIcon[i]._anim = nullptr;
		_proximityIcon[i]._x = 0;
		_proximityIcon[i]._y = 0;
		_proximityIcon[i]._alpha = 0.0f;
	}

	for (int i = 0; i < NUM_INV_ICONS; i++) {
		_invIcon[i]._visible = false;
		_invIcon[i]._anim = nullptr;
		_invIcon[i]._x = 0;
		_invIcon[i]._y = 0;
		_invIcon[i]._alpha = 0.0f;
	}

	for (int i = 0; i < NUM_INV_ANIMS; i++) {
		char invTexFile[64];
		Common::sprintf_s(invTexFile, "%d.tex", invIconId[i]);

		_invAnim[i] = _skyDisk->loadAnim(invTexFile, _screen32.format);
	}

	if (SkyEngine::isIbass()) {
		initIbassIcon(UI_ICON_LOOK, "eye.tex");
		initIbassIcon(UI_ICON_USE, "cogs.tex");
		initIbassIcon(UI_ICON_HAND, "hand.tex");
		initIbassIcon(UI_ICON_MOUTH, "mouth.tex");
		initIbassIcon(UI_ICON_HELP, "hints.tex");
		initIbassIcon(UI_ICON_INV, "inventory.tex");
		initIbassIcon(UI_ICON_OPTIONS, "options.tex");
		initIbassIcon(UI_ICON_UP, "exit_up.tex");
		initIbassIcon(UI_ICON_DOWN, "exit_down.tex");
		initIbassIcon(UI_ICON_LEFT, "exit_left.tex");
		initIbassIcon(UI_ICON_RIGHT, "exit_right.tex");
	}

	Animation *proximityAnimation = _skyDisk->loadAnim("search.tex", _screen32.format);
	for (int i = 0; i < NUM_PROXIMITY_ICONS; i++)
		_proximityIcon[i]._anim = proximityAnimation;
}

Screen::~Screen() {
	free(_gameGrid);
	free(_currentScreen);
	free(_scrollScreen);
	_screen32.free();
	_iconSurface.free();
	_hdSlideOld.free();
	_hdSlideNew.free();
	free(_hdRgb);
	free(_hdCut);
	free(_hdStill);
	free(_hdClean);
	free(_hdSeqRgb);
	hdSeqEndItem();
	hdDropSprites();
	hdPanelForget();
	_hdIntroText.clear();
	hdPruneTexts(0);
	for (int i = 0; i < 3; i++) {
		if (_hdFonts[i]) {
			_hdFonts[i]->free();
			delete _hdFonts[i];
		}
	}
	s_hdScreen = nullptr;
}

void Screen::update32BitScreen(uint8 *overrideBuffer, uint16 x, uint16 y, uint16 width, uint16 height) {
	if (!overrideBuffer)
		return;

	uint32 *dstPixels = (uint32 *)_screen32.getPixels();
	uint32 dstPitch = _screen32.pitch / 4;

	for (int yy = y; yy < y + height; yy++) {
		uint8 *srcRow = overrideBuffer + (yy * GAME_SCREEN_WIDTH) + x;
		uint32 *dstRow = dstPixels + (yy * dstPitch) + x;

		for (int xx = 0; xx < width; xx++) {
			uint8 colorIdx = srcRow[xx];

			uint8 r = _palette[colorIdx * 3 + 0];
			uint8 g = _palette[colorIdx * 3 + 1];
			uint8 b = _palette[colorIdx * 3 + 2];

			dstRow[xx] = _screen32.format.RGBToColor(r, g, b);
		}
	}
}

// CL-004: HD backgrounds.
// The 8-bit frame stays the game's truth. A frame pixel that still equals layer 0's pixel
// is background (foreground layers are cut-outs of layer 0, so they count too) and is drawn
// from the HD image; anything else (sprites, text, panels) is drawn as a block of its
// palette colour. When the palette in use (B) differs from the one the HD image was drawn
// with (A), as in fades and lighting changes, each HD pixel c over index i becomes
// B[i] + (c - A[i]) * k[i], k being the brightness ratio of B[i] to A[i]. That's the
// transfer tools/Relight.cs uses offline to make the lighting variants.

void Screen::hdSyncCursorPalette() {
	if (SkyEngine::isHd())
		CursorMan.replaceCursorPalette(_palette, 0, VGA_COLORS);
}

void Screen::hdDropImage() {
	free(_hdRgb);
	_hdRgb = nullptr;
	free(_hdCut);
	_hdCut = nullptr;
	free(_hdStill);
	_hdStill = nullptr;
	free(_hdClean);
	_hdClean = nullptr;
	hdSeqDrop();
	hdDropSprites(true);
	_hdLutValid = false;
	_hdRows = GAME_SCREEN_HEIGHT;
}

// Frees the HD sprite art. keepShown keeps the art of the sprites recorded this frame: a room
// changes after its first frame's sprites are recorded, and a sprite that stands still is
// not drawn again, so dropping them would leave it in blocks.
void Screen::hdDropSprites(bool keepShown) {
	if (!keepShown)
		_hdSprites.clear();
	Common::Array<Graphics::Surface *> kept;
	for (uint i = 0; i < _hdSprArt.size(); i++) {
		bool shown = false;
		for (uint n = 0; n < _hdSprites.size() && !shown; n++)
			shown = _hdSprites[n].atlas == _hdSprArt[i];
		if (shown) {
			kept.push_back(_hdSprArt[i]);
		} else {
			_hdSprArt[i]->free();
			delete _hdSprArt[i];
		}
	}
	_hdSprArt = kept;
	Common::HashMap<Common::String, Graphics::Surface *> cache;
	for (Common::HashMap<Common::String, Graphics::Surface *>::iterator i = _hdSprCache.begin(); i != _hdSprCache.end(); ++i)
		for (uint n = 0; n < kept.size(); n++)
			if (i->_value == kept[n])
				cache[i->_key] = i->_value;
	_hdSprCache = cache;
}

Screen *Screen::hdInstance() {
	return (s_hdScreen && SkyEngine::isHd() && s_hdScreen->_hdSprOn) ? s_hdScreen : nullptr;
}

// hd/<folder>/<file>.png as RGBA8888, or null
Graphics::Surface *Screen::hdLoadArt(const char *folder, const Common::String &name) {
	const Common::FSNode node = Common::FSNode(ConfMan.getPath("path")).getChild("hd").getChild(folder).getChild(name + ".png");
	Common::SeekableReadStream *in = node.exists() ? node.createReadStream() : nullptr;
	Image::PNGDecoder decoder;
	Graphics::Surface *art = nullptr;
	if (in && decoder.loadStream(*in))
		art = decoder.getSurface()->convertTo(Graphics::PixelFormat(4, 8, 8, 8, 8, 24, 16, 8, 0));
	delete in;
	return art;
}

// what a text pixel is, whatever colour the text has now: nothing, its edge, or a letter
static inline uint8 hdTextShape(uint8 pixel) {
	return (pixel == 0 || pixel == 240) ? pixel : 1;
}

void Screen::hdMakeText(const uint8 *data, uint32 charSet, const Common::Array<HdGlyph> &glyphs) {
	static const uint32 kFontFiles[3] = { 60150, 60521, 60520 };
	const int s = SkyEngine::kHdScale, cellW = 16 * s, cellH = MAIN_CHAR_HEIGHT * s;
	// the buffer holds other text now
	for (uint i = 0; i < _hdTexts.size(); i++)
		if (_hdTexts[i].data == data)
			_hdTexts[i].data = nullptr;
	if (charSet > 2)
		return;
	if (!_hdFontTried[charSet]) {
		_hdFontTried[charSet] = true;
		_hdFonts[charSet] = hdLoadArt("font", Common::String::format("%u", kFontFiles[charSet]));
		debug(1, "Sky HD: font %u: %s", kFontFiles[charSet], _hdFonts[charSet] ? "hd/font" : "no HD art");
	}
	const Graphics::Surface *font = _hdFonts[charSet];
	if (!font || font->w != cellW)
		return;

	const DataFileHeader *head = (const DataFileHeader *)data;
	HdText text;
	text.data = data;
	text.w = head->s_width;
	text.h = head->s_height;
	const uint8 *pixels = data + sizeof(DataFileHeader);
	text.shape.resize(text.w * text.h);
	for (int i = 0; i < text.w * text.h; i++)
		text.shape[i] = hdTextShape(pixels[i]);
	text.art = new Graphics::Surface();
	text.art->create(text.w * s, text.h * s, font->format);

	// each letter over the ones before it. A pixel is so much letter and so much edge, kept as
	// edge index, letter index (1), the letter's share, and the opacity
	for (uint i = 0; i < glyphs.size(); i++) {
		const HdGlyph &g = glyphs[i];
		if ((g.letter + 1) * cellH > font->h)
			continue;
		for (int y = 0; y < cellH && g.y * s + y < text.art->h; y++) {
			const uint32 *in = (const uint32 *)font->getBasePtr(0, g.letter * cellH + y);
			uint32 *out = (uint32 *)text.art->getBasePtr(0, g.y * s + y);
			for (int x = 0; x < cellW && g.x * s + x < text.art->w; x++) {
				const uint32 v = in[x];
				const int a = v & 0xFF;
				if (!a || g.x * s + x < 0)
					continue;
				const int blend = (v >> 8) & 0xFF;
				const int share = ((v >> 24) == 1 ? 255 - blend : 0) + (((v >> 16) & 0xFF) == 1 ? blend : 0);
				uint32 &o = out[g.x * s + x];
				const int under = ((o & 0xFF) * (255 - a)) / 255;
				const int alpha = MIN(255, a + under);
				const int letter = (share * a + (int)((o >> 8) & 0xFF) * under) / MAX(1, a + under);
				o = (240u << 24) | (1u << 16) | ((uint32)MIN(letter, 255) << 8) | (uint32)alpha;
			}
		}
	}
	// text in colour 0 (the save list's highlighted line) has see-through letters, only edges
	bool letters = false;
	for (int i = 0; i < text.w * text.h && !letters; i++)
		letters = text.shape[i] == 1;
	for (int y = 0; y < text.art->h && !letters; y++) {
		uint32 *row = (uint32 *)text.art->getBasePtr(0, y);
		for (int x = 0; x < text.art->w; x++) {
			const uint32 edge = ((row[x] & 0xFF) * (255 - ((row[x] >> 8) & 0xFF))) / 255;
			row[x] = (row[x] & 0xFFFF0000) | edge;
		}
	}
	_hdTexts.push_back(text);
	hdPruneTexts(64);
}

// Frees the oldest HD texts past `keep`, replaced ones first, but none that is on screen
void Screen::hdPruneTexts(uint keep) {
	for (int pass = 0; pass < 2; pass++) {
		for (uint i = 0; i < _hdTexts.size() && _hdTexts.size() > keep;) {
			bool used = pass == 0 && _hdTexts[i].data;
			const Common::Array<HdSprite> *lists[3] = { &_hdSprites, &_hdPanelSprites, &_hdIntroText };
			for (int l = 0; l < 3 && !used; l++)
				for (uint n = 0; n < lists[l]->size() && !used; n++)
					used = (*lists[l])[n].atlas == _hdTexts[i].art;
			if (used) {
				i++;
				continue;
			}
			_hdTexts[i].art->free();
			delete _hdTexts[i].art;
			_hdTexts.remove_at(i);
		}
	}
}

// The HD art of a text sprite, if its data is still the text the art was made for
bool Screen::hdFindText(const uint8 *data, HdSprite &spr) {
	const DataFileHeader *head = (const DataFileHeader *)data;
	const uint8 *pixels = data + sizeof(DataFileHeader);
	for (uint i = 0; i < _hdTexts.size(); i++) {
		const HdText &text = _hdTexts[i];
		if (text.data != data || text.w != head->s_width || text.h != head->s_height)
			continue;
		spr.pen = 240;
		for (int n = 0; n < text.w * text.h; n++) {
			const uint8 shape = hdTextShape(pixels[n]);
			if (shape != text.shape[n])
				return false;
			if (shape == 1)
				spr.pen = pixels[n];
		}
		spr.atlas = text.art;
		spr.w = text.w;
		spr.h = text.h;
		spr.frame = 0;
		spr.pixels.resize(text.w * text.h);
		memcpy(spr.pixels.data(), pixels, text.w * text.h);
		return true;
	}
	return false;
}

void Screen::hdPanelFile(const void *data, uint32 fileNr) {
	if (!data)
		return;
	HdPanelFile file;
	file.data = data;
	file.art = hdLoadArt("spr", Common::String::format("%u", fileNr));
	_hdPanelFiles.push_back(file);
}

void Screen::hdPanelForget() {
	_hdPanelSprites.clear();
	for (uint i = 0; i < _hdPanelFiles.size(); i++) {
		if (_hdPanelFiles[i].art) {
			_hdPanelFiles[i].art->free();
			delete _hdPanelFiles[i].art;
		}
	}
	_hdPanelFiles.clear();
}

void Screen::hdPanelDraw(const void *data, uint32 frame, int x, int y) {
	const DataFileHeader *head = (const DataFileHeader *)data;
	const int s = SkyEngine::kHdScale;
	HdSprite spr;
	if (!hdFindText((const uint8 *)data, spr)) {
		for (uint i = 0; i < _hdPanelFiles.size() && !spr.atlas; i++)
			if (_hdPanelFiles[i].data == data)
				spr.atlas = _hdPanelFiles[i].art;
		spr.w = head->s_width;
		spr.h = head->s_height;
		spr.frame = frame;
		if (!spr.atlas || spr.atlas->w != spr.w * s || spr.atlas->h < (int)(frame + 1) * spr.h * s)
			return;
		spr.pixels.resize(spr.w * spr.h);
		memcpy(spr.pixels.data(), (const uint8 *)data + sizeof(DataFileHeader) + frame * head->s_sp_size, spr.w * spr.h);
	}
	spr.x = x;
	spr.y = y;
	hdPanelAdd(spr);
}

void Screen::hdPanelBar(int x, int y, int w, int h, uint8 color) {
	HdSprite spr;
	spr.x = x;
	spr.y = y;
	spr.w = w;
	spr.h = h;
	spr.pixels.resize(w * h);
	memset(spr.pixels.data(), color, w * h);
	hdPanelAdd(spr);
}

void Screen::hdPanelAdd(const HdSprite &spr) {
	// a piece drawn again in its place (a button going down) replaces the old one
	for (uint i = 0; i < _hdPanelSprites.size(); i++) {
		const HdSprite &p = _hdPanelSprites[i];
		if (p.x == spr.x && p.y == spr.y && p.w == spr.w && p.h == spr.h) {
			_hdPanelSprites.remove_at(i);
			break;
		}
	}
	// text leaves a piece behind at each place it moves from; the oldest after the panel itself go
	if (_hdPanelSprites.size() >= 100)
		_hdPanelSprites.remove_at(30);
	_hdPanelSprites.push_back(spr);
}

void Screen::hdIntroText(const uint8 *data, int x, int y) {
	_hdIntroText.clear();
	HdSprite spr;
	if (!hdFindText(data, spr))
		return;
	spr.x = x;
	spr.y = y;
	_hdIntroText.push_back(spr);
}

// the full number of a file in the room's file list, from its item number
uint32 Screen::hdFullFileNr(uint32 item) {
	const uint32 *loaded = _skyDisk->giveLoadedFilesList();
	for (int i = 0; i < MAX_FILES_IN_LIST && loaded[i]; i++)
		if ((loaded[i] & 2047) == item)
			return loaded[i];
	return item;
}

// HD art for sprites, kept while the room uses it: hd/<folder>/<name>.png, or null
const Graphics::Surface *Screen::hdSpriteArt(const char *folder, const Common::String &name) {
	const Common::String key = Common::String(folder) + "/" + name;
	if (!_hdSprCache.contains(key)) {
		Graphics::Surface *atlas = hdLoadArt(folder, name);
		if (atlas)
			_hdSprArt.push_back(atlas);
		_hdSprCache[key] = atlas;
		debug(2, "Sky HD: sprite art hd/%s%s", key.c_str(), atlas ? "" : ": none");
	}
	return _hdSprCache[key];
}

// hd/patch/places.txt lists the scenery patches, each line "<room file> <sprite file> <x> <y>"
void Screen::hdLoadPlaces() {
	const Common::FSNode node = Common::FSNode(ConfMan.getPath("path")).getChild("hd").getChild("patch").getChild("places.txt");
	Common::SeekableReadStream *in = node.exists() ? node.createReadStream() : nullptr;
	uint count = 0;
	while (in && !in->eos() && !in->err()) {
		uint room, file;
		int x, y;
		if (sscanf(in->readLine().c_str(), "%u %u %d %d", &room, &file, &x, &y) == 4) {
			_hdPlaces[(room << 16) | file].push_back(Common::Point(x, y));
			count++;
		}
	}
	delete in;
	debug(1, "Sky HD: %u scenery patches", count);
}

void Screen::hdLoadColourFrames() {
	const Common::FSNode dir = Common::FSNode(ConfMan.getPath("path")).getChild("hd").getChild("sprc");
	const Common::FSNode list = dir.getChild("frames.txt");
	Common::SeekableReadStream *in = list.exists() ? list.createReadStream() : nullptr;
	uint count = 0;
	while (in && !in->eos() && !in->err()) {
		uint file, frame;
		if (sscanf(in->readLine().c_str(), "%u %u", &file, &frame) != 2)
			continue;
		_hdColourFrames[Common::String::format("%u-%u", file, frame)] = true;
		count++;
		if (_hdColourPals.contains(file))
			continue;
		Common::Array<uint8> &pal = _hdColourPals[file];
		const Common::FSNode palNode = dir.getChild(Common::String::format("%u.pal", file));
		Common::SeekableReadStream *p = palNode.exists() ? palNode.createReadStream() : nullptr;
		if (p && p->size() >= VGA_COLORS * 3) {
			pal.resize(VGA_COLORS * 3);
			p->read(pal.data(), VGA_COLORS * 3);
		}
		delete p;
	}
	delete in;
	debug(1, "Sky HD: %u full-colour sprite frames", count);
}

void Screen::hdRecordSprite(const uint8 *spriteInfo, const Compact *sprCompact) {
	if (!_hdSprOn)
		return;
	const DataFileHeader *head = (const DataFileHeader *)spriteInfo;
	const int w = head->s_width, h = head->s_height, frame = sprCompact->frame & 0x3F;

	HdSprite text;
	if (hdFindText(spriteInfo, text)) {
		text.x = sprCompact->xcood + head->s_offset_x - TOP_LEFT_X;
		text.y = sprCompact->ycood + head->s_offset_y - TOP_LEFT_Y;
		_hdSprites.push_back(text);
		return;
	}

	// the sprite names its data by item; the item's full file number is in the room's file list
	const uint32 item = sprCompact->frame >> 6;
	const uint32 fileNr = hdFullFileNr(item);
	// sprites made in memory have no HD art, or art of another size
	auto fits = [&](const Graphics::Surface *a) {
		return a && a->w == w * SkyEngine::kHdScale && a->h >= (frame + 1) * h * SkyEngine::kHdScale;
	};
	// scenery that redraws a piece of this room, in a listed place or a pixel or two off it
	const int x = sprCompact->xcood + head->s_offset_x - TOP_LEFT_X, y = sprCompact->ycood + head->s_offset_y - TOP_LEFT_Y;
	const uint32 room = hdFullFileNr(Logic::_scriptVariables[LAYER_0_ID]);
	const Graphics::Surface *atlas = nullptr;
	Common::Point art;
	if (_hdPlaces.contains((room << 16) | fileNr)) {
		int best = 3;
		for (const Common::Point &p : _hdPlaces[(room << 16) | fileNr]) {
			const int off = MAX(ABS(x - p.x), ABS(y - p.y));
			if (off < best) {
				best = off;
				art = p;
			}
		}
		if (best < 3)
			atlas = hdSpriteArt("patch", Common::String::format("%u-%u-%d-%d", room, fileNr, art.x, art.y));
	}
	const bool painted = fits(atlas);
	// a frame repainted in full colour, else the scaled original
	bool colour = false;
	if (!painted) {
		const Common::String key = Common::String::format("%u-%d", fileNr, frame);
		const Graphics::Surface *c = _hdColourFrames.contains(key) ? hdSpriteArt("sprc", key) : nullptr;
		colour = c && c->w == w * SkyEngine::kHdScale && c->h == h * SkyEngine::kHdScale;
		atlas = colour ? c : hdSpriteArt("spr", Common::String::format("%u", fileNr));
	}
	if (!colour && !fits(atlas))
		return;

	HdSprite spr;
	spr.atlas = atlas;
	spr.painted = painted;
	spr.artX = art.x;
	spr.artY = art.y;
	spr.x = x;
	spr.y = y;
	spr.w = w;
	spr.h = h;
	spr.frame = colour ? 0 : frame;   // a colour atlas holds just this frame
	spr.colour = colour;
	if (colour && _hdColourPals.contains(fileNr) && !_hdColourPals[fileNr].empty())
		spr.refPal = _hdColourPals[fileNr].data();
	spr.pixels.resize(w * h);
	memcpy(spr.pixels.data(), spriteInfo + sizeof(DataFileHeader) + frame * head->s_sp_size, w * h);
	_hdSprites.push_back(spr);
}

void Screen::hdSeqDrop() {
	free(_hdSeqRgb);
	_hdSeqRgb = nullptr;
	_hdSeqRect = Common::Rect();
}

void Screen::hdSyncBackground() {
	const uint32 item = Logic::_scriptVariables[LAYER_0_ID];
	// with no room loaded (the intro), an intro still stays the background
	if (!item && _hdItem == kHdStill)
		return;
	if (item == _hdItem || _hdSeqItem)
		return;
	_hdItem = item;
	hdDropImage();
	if (!item)
		return;

	// the layer was loaded as part of the room's file list; find its full number
	const uint32 fileNr = hdFullFileNr(item);
	if (hdLoadImage(fileNr) && _hdRows != GAME_SCREEN_HEIGHT) {
		warning("Sky HD: hd/%u.png is %d game rows, a room needs %d", fileNr, _hdRows, GAME_SCREEN_HEIGHT);
		hdDropImage();
	}
	if (_hdRgb && _hdSprOn)
		hdLoadCut(fileNr);
}

void Screen::hdLoadCut(uint32 fileNr) {
	Graphics::Surface *cut = hdLoadArt("fg", Common::String::format("%u", fileNr));
	if (!cut)
		return;
	const int s = SkyEngine::kHdScale;
	const int w = GAME_SCREEN_WIDTH * s;
	if (cut->w == w && cut->h == GAME_SCREEN_HEIGHT * s) {
		// its rows go where the room image's do
		uint8 *rows = hdResample(*cut, 0, GAME_SCREEN_HEIGHT);
		const int size = w * SkyEngine::hdRow(GAME_SCREEN_HEIGHT);
		_hdCut = (uint8 *)malloc(size);
		for (int i = 0; i < size; i++)
			_hdCut[i] = rows[i * 3];
		free(rows);
		for (int yy = 0; yy < GAME_SCREEN_HEIGHT; yy++)
			for (int xx = 0; xx < GAME_SCREEN_WIDTH; xx++) {
				uint8 lo = 255, hi = 0;
				for (int sy = SkyEngine::hdRow(yy); sy < SkyEngine::hdRow(yy + 1); sy++)
					for (int i = 0; i < s; i++) {
						const uint8 v = _hdCut[sy * w + xx * s + i];
						lo = MIN(lo, v);
						hi = MAX(hi, v);
					}
				_hdCutKind[yy * GAME_SCREEN_WIDTH + xx] = !hi ? 0 : lo < 255 ? 1 : 2;
			}
		debug(1, "Sky HD: hd/fg/%u.png", fileNr);
	} else {
		warning("Sky HD: hd/fg/%u.png is %dx%d, expected %dx%d", fileNr, cut->w, cut->h, w, GAME_SCREEN_HEIGHT * s);
	}
	cut->free();
	delete cut;
}

void Screen::hdLoadStill(uint16 fileNr) {
	_hdItem = kHdStill;
	hdDropImage();
	if (!_currentScreen)
		return;
	hdLoadImage(fileNr);
	_hdStill = (uint8 *)malloc(GAME_SCREEN_WIDTH * FULL_SCREEN_HEIGHT);
	memcpy(_hdStill, _currentScreen, GAME_SCREEN_WIDTH * FULL_SCREEN_HEIGHT);
	_hdClean = (uint8 *)malloc(GAME_SCREEN_WIDTH * FULL_SCREEN_HEIGHT);
	memcpy(_hdClean, _currentScreen, GAME_SCREEN_WIDTH * FULL_SCREEN_HEIGHT);
}

void Screen::hdSeqStart(uint32 fileNr) {
	_hdSeqFile = fileNr;
	_hdSeqFrame = 0;
	_hdSeqRects.clear();
	_hdDumpIdx.clear();
	// the last frame of the previous sequence stays until this one's first frame replaces it
	if (_hdClean)
		hdSeqLoadIdx(fileNr);
}

// A clip the game plays over a room (Logic::fnNewSwingSeq). Its frames are drawn over the screen as
// it is when the clip starts, and the script loads the next room meanwhile, so the room's pixels
// and HD image are kept until the clip is over and the game redraws the screen.
void Screen::hdSeqStartItem(uint16 itemNum) {
	hdSeqEndItem();
	_hdSeqFile = hdFullFileNr(itemNum);
	_hdSeqFrame = 0;
	_hdSeqRects.clear();
	_hdDumpIdx.clear();
	const uint8 *layer0 = Logic::_scriptVariables[LAYER_0_ID] ? (const uint8 *)SkyEngine::fetchItem(Logic::_scriptVariables[LAYER_0_ID]) : nullptr;
	if (!_currentScreen || !layer0 || _hdItem != Logic::_scriptVariables[LAYER_0_ID])
		return;
	const uint32 size = GAME_SCREEN_WIDTH * GAME_SCREEN_HEIGHT;
	_hdSeqL0 = (uint8 *)malloc(size);
	memcpy(_hdSeqL0, layer0, size);
	_hdSeqBase = (uint8 *)malloc(size);
	memcpy(_hdSeqBase, _currentScreen, size);
	_hdSeqClean = (uint8 *)malloc(size);
	memcpy(_hdSeqClean, _currentScreen, size);
	_hdSeqItem = true;
	debug(1, "Sky HD: clip %u over room %u", _hdSeqFile, hdFullFileNr(_hdItem));
	hdSeqLoadIdx(_hdSeqFile);
}

void Screen::hdSeqEndItem() {
	if (!_hdSeqItem)
		return;
	_hdSeqItem = false;
	free(_hdSeqL0);
	free(_hdSeqBase);
	free(_hdSeqClean);
	_hdSeqL0 = _hdSeqBase = _hdSeqClean = nullptr;
	hdSeqDrop();
}

void Screen::hdSeqLoadIdx(uint32 fileNr) {
	const Common::FSNode node = Common::FSNode(ConfMan.getPath("path")).getChild("hd").getChild("seq").getChild(Common::String::format("%u.idx", fileNr));
	Common::SeekableReadStream *in = node.exists() ? node.createReadStream() : nullptr;
	if (!in) {
		debug(1, "Sky HD: no hd/seq/%u.idx, animation drawn at 4x", fileNr);
		return;
	}
	while (!in->eos() && !in->err()) {
		const Common::String line = in->readLine();
		int frame, x, y, w, h;
		if (sscanf(line.c_str(), "%d %d %d %d %d", &frame, &x, &y, &w, &h) == 5 && frame >= 0 && frame < 1024) {
			if ((int)_hdSeqRects.size() <= frame)
				_hdSeqRects.resize(frame + 1);
			_hdSeqRects[frame] = Common::Rect(x, y, x + w, y + h);
		}
	}
	delete in;
	debug(1, "Sky HD: hd/seq/%u.idx, %u frames", fileNr, _hdSeqRects.size());
}

void Screen::hdSeqFrame() {
	// what the frames are drawn over, and that plus the frames so far
	const uint8 *base = _hdSeqItem ? _hdSeqBase : _hdStill;
	const uint8 *clean = _hdSeqItem ? _hdSeqClean : _hdClean;
	if (!base || !clean)
		return;
	const int frame = _hdSeqFrame++;

	if (_hdDump) {
		// sky_hd_dump: write the clean frame, the area where it differs from its still, and the palette
		int x0 = GAME_SCREEN_WIDTH, y0 = GAME_SCREEN_HEIGHT, x1 = -1, y1 = -1;
		for (int yy = 0; yy < GAME_SCREEN_HEIGHT; yy++)
			for (int xx = 0; xx < GAME_SCREEN_WIDTH; xx++)
				if (clean[yy * GAME_SCREEN_WIDTH + xx] != base[yy * GAME_SCREEN_WIDTH + xx]) {
					x0 = MIN(x0, xx); x1 = MAX(x1, xx);
					y0 = MIN(y0, yy); y1 = MAX(y1, yy);
				}
		const Common::FSNode dir = Common::FSNode(ConfMan.getPath("sky_hd_dump"));
		Common::DumpFile f;
		if (f.open(dir.getChild(Common::String::format("%u-%03d.raw", _hdSeqFile, frame)))) {
			f.write(clean, GAME_SCREEN_WIDTH * GAME_SCREEN_HEIGHT);
			f.close();
		}
		if (frame == 0 && f.open(dir.getChild(Common::String::format("%u.pal", _hdSeqFile)))) {
			f.write(_palette, VGA_COLORS * 3);
			f.close();
		}
		_hdDumpIdx += x1 < 0 ? Common::String::format("%d 0 0 0 0\n", frame)
		                     : Common::String::format("%d %d %d %d %d\n", frame, x0, y0, x1 - x0 + 1, y1 - y0 + 1);
		if (f.open(dir.getChild(Common::String::format("%u.idx", _hdSeqFile)))) {
			f.writeString(_hdDumpIdx);
			f.close();
		}
	}

	if (frame >= (int)_hdSeqRects.size())
		return;
	const Common::Rect r = _hdSeqRects[frame];
	hdSeqDrop();
	if (r.isEmpty())
		return;
	const int s = SkyEngine::kHdScale;
	const Common::FSNode node = Common::FSNode(ConfMan.getPath("path")).getChild("hd").getChild("seq")
		.getChild(Common::String::format("%u-%03d.png", _hdSeqFile, frame));
	Common::SeekableReadStream *in = node.exists() ? node.createReadStream() : nullptr;
	Image::PNGDecoder decoder;
	if (in && decoder.loadStream(*in)) {
		const Graphics::Surface *src = decoder.getSurface();
		if (src->w == r.width() * s && src->h == r.height() * s) {
			Graphics::Surface *rgba = src->convertTo(Graphics::PixelFormat(4, 8, 8, 8, 8, 24, 16, 8, 0), decoder.getPalette().data(), decoder.getPalette().size());
			_hdSeqRgb = hdResample(*rgba, r.top, r.height());
			_hdSeqRect = r;
			// the frame draws where the animation changed the still, and also where a pixel only
			// happens to match the still but most of its neighbours changed (in a zoom, say)
			_hdSeqUse.resize(r.width() * r.height());
			for (int yy = r.top; yy < r.bottom; yy++)
				for (int xx = r.left; xx < r.right; xx++) {
					const int pos = yy * GAME_SCREEN_WIDTH + xx;
					bool use = clean[pos] != base[pos];
					if (!use) {
						int changed = 0;
						for (int dy = -1; dy <= 1; dy++)
							for (int dx = -1; dx <= 1; dx++) {
								const int nx = xx + dx, ny = yy + dy;
								if ((dx || dy) && nx >= 0 && nx < GAME_SCREEN_WIDTH && ny >= 0 && ny < GAME_SCREEN_HEIGHT)
									changed += clean[ny * GAME_SCREEN_WIDTH + nx] != base[ny * GAME_SCREEN_WIDTH + nx];
							}
						use = changed >= 5;
					}
					_hdSeqUse[(yy - r.top) * r.width() + (xx - r.left)] = use;
				}
			rgba->free();
			delete rgba;
		} else {
			warning("Sky HD: hd/seq/%u-%03d.png is %dx%d, expected %dx%d", _hdSeqFile, frame, src->w, src->h, r.width() * s, r.height() * s);
		}
	}
	delete in;
}

// Resamples an RGBA image covering game rows gameY0 .. gameY0 + gameRows (4 image rows per game
// row) to the screen's rows, blending neighbouring rows. Rows are placed exactly as for a whole
// image, so a crop lines up with the image around it. Returns 3 bytes per pixel.
uint8 *Screen::hdResample(const Graphics::Surface &src, int gameY0, int gameRows) {
	const int s = SkyEngine::kHdScale;
	const int w = src.w, h = src.h;
	const int sy0 = SkyEngine::hdRow(gameY0), sy1 = SkyEngine::hdRow(gameY0 + gameRows);
	uint8 *out = (uint8 *)malloc(w * MAX(1, sy1 - sy0) * 3);
	for (int sy = sy0; sy < sy1; sy++) {
		// centre of screen row sy, in image rows of the whole picture, 8.8 fixed point
		const int pos = MAX(0, ((2 * sy + 1) * FULL_SCREEN_HEIGHT * s * 256 / SkyEngine::_hdHeight - 256) / 2) - gameY0 * s * 256;
		const int p = CLIP(pos, 0, (h - 1) * 256);
		const int y0 = p >> 8, y1 = MIN(y0 + 1, h - 1), f = p & 255;
		const uint32 *row0 = (const uint32 *)src.getBasePtr(0, y0);
		const uint32 *row1 = (const uint32 *)src.getBasePtr(0, y1);
		uint8 *dst = out + (sy - sy0) * w * 3;
		for (int x = 0; x < w; x++, dst += 3) {
			uint8 r0, g0, b0, r1, g1, b1;
			src.format.colorToRGB(row0[x], r0, g0, b0);
			src.format.colorToRGB(row1[x], r1, g1, b1);
			dst[0] = (r0 * (256 - f) + r1 * f) >> 8;
			dst[1] = (g0 * (256 - f) + g1 * f) >> 8;
			dst[2] = (b0 * (256 - f) + b1 * f) >> 8;
		}
	}
	return out;
}

// Loads hd/<fileNr>.png (1280 wide, 4 rows per game row) and hd/<fileNr>.pal into _hdRgb,
// _hdPalA and _hdRows, resampled to the screen's rows.
bool Screen::hdLoadImage(uint32 fileNr) {
	const Common::FSNode dir = Common::FSNode(ConfMan.getPath("path")).getChild("hd");
	const Common::FSNode pngNode = dir.getChild(Common::String::format("%u.png", fileNr));
	const Common::FSNode palNode = dir.getChild(Common::String::format("%u.pal", fileNr));
	if (!pngNode.exists() || !palNode.exists()) {
		debug(1, "Sky HD: no hd/%u.png or .pal, drawn from the original art", fileNr);
		return false;
	}

	Common::SeekableReadStream *palStream = palNode.createReadStream();
	const bool palOk = palStream && palStream->read(_hdPalA, sizeof(_hdPalA)) == sizeof(_hdPalA);
	delete palStream;

	Common::SeekableReadStream *pngStream = pngNode.createReadStream();
	Image::PNGDecoder decoder;
	const int s = SkyEngine::kHdScale;
	const int w = GAME_SCREEN_WIDTH * s;
	bool ok = false;
	if (palOk && pngStream && decoder.loadStream(*pngStream)) {
		const Graphics::Surface *src = decoder.getSurface();
		const int h = src->h;
		if (src->w == w && (h == GAME_SCREEN_HEIGHT * s || h == FULL_SCREEN_HEIGHT * s)) {
			Graphics::Surface *rgba = src->convertTo(Graphics::PixelFormat(4, 8, 8, 8, 8, 24, 16, 8, 0), decoder.getPalette().data(), decoder.getPalette().size());
			_hdRows = h / s;
			_hdRgb = hdResample(*rgba, 0, _hdRows);
			rgba->free();
			delete rgba;
			_hdLutValid = false;
			ok = true;
			debug(1, "Sky HD: hd/%u.png", fileNr);
		} else {
			warning("Sky HD: hd/%u.png is %dx%d, expected %dx%d or %dx%d", fileNr, src->w, h,
				w, GAME_SCREEN_HEIGHT * s, w, FULL_SCREEN_HEIGHT * s);
		}
	} else {
		warning("Sky HD: can't read hd/%u.png or hd/%u.pal", fileNr, fileNr);
	}
	delete pngStream;
	return ok;
}

void Screen::hdBuildLut() {
	memcpy(_hdLutPal, _palette, sizeof(_hdLutPal));
	// the top 16 are interface colours, not part of any room's art: never transfer them
	memcpy(_hdPalA + GAME_COLORS * 3, _hdLutPal + GAME_COLORS * 3, (VGA_COLORS - GAME_COLORS) * 3);
	_hdIdentity = memcmp(_hdLutPal, _hdPalA, sizeof(_hdPalA)) == 0;
	// k is how much brighter colour i is now. A dark colour can't say (black stays black in a
	// fade), so it leans on the palette's overall ratio g: k = (lb + 8g) / (la + 8). For a
	// uniform fade, lb = g * la, and every colour gets exactly g, edges over black included.
	int la[VGA_COLORS], lb[VGA_COLORS];
	int64 sumA = 0, sumB = 0;
	for (int i = 0; i < VGA_COLORS; i++) {
		const uint8 *a = _hdPalA + i * 3, *b = _hdLutPal + i * 3;
		la[i] = (299 * a[0] + 587 * a[1] + 114 * a[2]) / 1000;
		lb[i] = (299 * b[0] + 587 * b[1] + 114 * b[2]) / 1000;
		if (i < GAME_COLORS) {
			sumA += la[i];
			sumB += lb[i];
		}
	}
	const int32 g = sumA ? (int32)CLIP<int64>(sumB * 256 / sumA, 0, 384) : 256;
	for (int i = 0; i < VGA_COLORS; i++)
		_hdK[i] = CLIP<int32>((lb[i] * 256 + 8 * g) / (la[i] + 8), 0, 384);
	_hdLutValid = true;
	if (gDebugLevel >= 2) {
		int diff = 0, first = -1;
		for (int i = 0; i < VGA_COLORS * 3; i++) {
			const int d = ABS((int)_hdLutPal[i] - (int)_hdPalA[i]);
			diff += d;
			if (d && first < 0)
				first = i;
		}
		debug(2, "Sky HD: transfer table, identity %d, palette difference %d, first at %d (A %d B %d)", _hdIdentity, diff, first,
			first >= 0 ? _hdPalA[first] : 0, first >= 0 ? _hdLutPal[first] : 0);
	}
}

void Screen::hdRefresh() {
	if (!SkyEngine::isHd())
		return;
	if (_hdPanel)
		renderHd(_hdPanel, 0, 0, GAME_SCREEN_WIDTH, GAME_SCREEN_HEIGHT, false);
	else if (_currentScreen)
		renderHd(_currentScreen, 0, 0, GAME_SCREEN_WIDTH, (_hdStill && _hdRows == FULL_SCREEN_HEIGHT) ? FULL_SCREEN_HEIGHT : GAME_SCREEN_HEIGHT);
	else
		return;
	_system->updateScreen();
}

void Screen::renderHd(const uint8 *frame, uint16 x, uint16 y, uint16 width, uint16 height, bool useHd) {
	if (!frame || !_screen32.getPixels())
		return;
	_hdPanel = useHd ? nullptr : frame;
	const int s = SkyEngine::kHdScale;
	hdSyncBackground();
	if (_hdRgb && (!_hdLutValid || memcmp(_hdLutPal, _palette, sizeof(_hdLutPal)) != 0))
		hdBuildLut();

	// the original pixels the HD image stands for: an intro still, or the room's layer 0 (in tiles)
	const uint8 *still = (_hdRgb && useHd) ? _hdStill : nullptr;
	const uint8 *layer0 = (_hdRgb && useHd && !_hdStill) ? (_hdSeqItem ? _hdSeqL0 : (const uint8 *)SkyEngine::fetchItem(_hdItem)) : nullptr;
	const Graphics::PixelFormat &fmt = _screen32.format;
	const uint32 pitch = _screen32.pitch / 4;
	const uint32 hdRow = GAME_SCREEN_WIDTH * s * 3;
	uint32 *pixels = (uint32 *)_screen32.getPixels();
	const uint nSpr = (layer0 && _hdSprOn) ? _hdSprites.size() : 0;
	// a colour frame's light: the palette now against the one it was painted under, per channel, for
	// the characters' skin colours and for their cloth. The same palette gives exactly 1; a fade to
	// black gives 0. A room can light skin and cloth differently, and the near-black of a coat says
	// nothing about the light: (28, 8, 12) is (28, 28, 28) in some rooms, which would turn him green.
	for (uint i = 0; i < nSpr; i++) {
		HdSprite &p = _hdSprites[i];
		if (!p.colour)
			continue;
		const int range[2][2] = { { 193, 198 }, { 201, 206 } };   // the same colours in every room
		for (int part = 0; part < 2; part++)
			for (int c = 0; c < 3; c++) {
				int now = 0, then = 0;
				for (int n = range[part][0]; p.refPal && n <= range[part][1]; n++) {
					now += _palette[n * 3 + c];
					then += p.refPal[n * 3 + c];
				}
				p.gain[part][c] = then ? CLIP(now * 256 / then, 0, 512) : 256;
			}
	}
	// layer 0's pixel at a game position
	auto l0At = [&](int gx, int gy) {
		return layer0[((gy >> 3) * GRID_X + (gx >> 4)) * (GRID_W * GRID_H) + (gy & 7) * GRID_W + (gx & 15)];
	};
	// a sprite's own pixel that differs from the room under it (a sprite can copy the scenery)
	auto differs = [&](const HdSprite &p, int gx, int gy) {
		if (gx < p.x || gx >= p.x + p.w || gy < p.y || gy >= p.y + p.h || gx < 0 || gx >= GAME_SCREEN_WIDTH || gy < 0 || gy >= GAME_SCREEN_HEIGHT)
			return false;
		const uint8 n = p.pixels[(gy - p.y) * p.w + (gx - p.x)];
		return n && n != l0At(gx, gy);
	};

	// a foreground layer covers a sprite within the two game pixels a painted edge may stray
	auto besideFg = [&](int gx, int gy) {
		for (int yy = MAX(0, gy - 2); yy <= MIN(GAME_SCREEN_HEIGHT - 1, gy + 2); yy++)
			for (int xx = MAX(0, gx - 2); xx <= MIN(GAME_SCREEN_WIDTH - 1, gx + 2); xx++)
				if (_hdFg[yy * GAME_SCREEN_WIDTH + xx])
					return true;
		return false;
	};
	// the room image over one game pixel's worth of the screen row, under the current palette
	auto roomArt = [&](const uint8 *src, uint8 index, int rgb[][3]) {
		const uint8 *a = _hdPalA + index * 3, *b = _palette + index * 3;
		const int32 k = _hdK[index];
		for (int i = 0; i < s; i++, src += 3)
			for (int c = 0; c < 3; c++)
				rgb[i][c] = _hdIdentity ? src[c] : CLIP(b[c] + (((src[c] - a[c]) * k) >> 8), 0, 255);
	};

	const bool panel = !useHd && _hdSprOn && !_hdPanelSprites.empty();
	const bool introText = still && _hdSprOn && !_hdIntroText.empty();
	// a piece that shows in the frame here, so not one that was drawn over or taken away since
	auto shows = [&](const HdSprite &p, int gx, int gy) {
		const uint8 n = (gx >= 0 && gx < GAME_SCREEN_WIDTH && gy >= 0 && gy < GAME_SCREEN_HEIGHT) ? p.at(gx, gy) : 0;
		return n && n == frame[gy * GAME_SCREEN_WIDTH + gx];
	};
	auto besideShown = [&](const HdSprite &p, int gx, int gy) {
		return shows(p, gx - 1, gy) || shows(p, gx + 1, gy) || shows(p, gx, gy - 1) || shows(p, gx, gy + 1);
	};
	// one row of a sprite's HD art over one game pixel's worth of the screen row
	auto drawArt = [&](const HdSprite &p, int gx, int gy, int qy, int rgb[][3]) {
		if (!p.atlas) {
			const uint8 n = p.at(gx, gy);
			for (int i = 0; n && i < s; i++)
				for (int c = 0; c < 3; c++)
					rgb[i][c] = _palette[n * 3 + c];
			return;
		}
		const int row = CLIP(qy - p.y * s, (gy - p.y) * s, (gy - p.y) * s + s - 1);
		const uint32 *art = (const uint32 *)p.atlas->getBasePtr((gx - p.x) * s, (p.frame * p.h) * s + row);
		if (p.colour) {
			for (int i = 0; i < s; i++) {
				const uint32 v = art[i];
				const int alpha = v & 0xFF;
				// skin is much redder than it is blue, cloth and hair hardly
				const int skin = CLIP(((int)(v >> 24) - (int)((v >> 8) & 0xFF) - 24) * 8, 0, 256);
				for (int c = 0; alpha && c < 3; c++) {
					const int gain = (p.gain[0][c] * (256 - skin) + p.gain[1][c] * skin) >> 8;
					const int col = MIN(255, (int)((v >> (24 - 8 * c)) & 0xFF) * gain >> 8);
					rgb[i][c] += ((col - rgb[i][c]) * alpha) / 255;
				}
			}
			return;
		}
		for (int i = 0; i < s; i++) {
			const uint32 v = art[i];
			const int alpha = v & 0xFF;
			if (!alpha)
				continue;
			const uint8 second = (v >> 16) & 0xFF;
			const uint8 *c1 = _palette + (v >> 24) * 3, *c2 = _palette + (p.pen ? p.pen : second) * 3;
			const int blend = (v >> 8) & 0xFF;
			for (int c = 0; c < 3; c++) {
				const int col = (c1[c] * (255 - blend) + c2[c] * blend) / 255;
				rgb[i][c] += ((col - rgb[i][c]) * alpha) / 255;
			}
		}
	};

	// the same for a scenery patch. Its colours go with the room image's palette, so they take the
	// same transfer (e is the palette index the game shows here) and the same row blending
	auto drawPatch = [&](const HdSprite &p, int gx, int e, int sy, int rgb[][3]) {
		const int pos = MAX(0, ((2 * sy + 1) * FULL_SCREEN_HEIGHT * s * 256 / SkyEngine::_hdHeight - 256) / 2) - p.artY * s * 256;
		const int at = CLIP(pos, 0, (p.h * s - 1) * 256), row = at >> 8, f = at & 255;
		const int top = p.frame * p.h * s, left = (gx - p.artX) * s;
		const uint32 *art0 = (const uint32 *)p.atlas->getBasePtr(left, top + row);
		const uint32 *art1 = (const uint32 *)p.atlas->getBasePtr(left, top + MIN(row + 1, p.h * s - 1));
		const uint8 *a = _hdPalA + e * 3, *b = _palette + e * 3;
		for (int i = 0; i < s; i++) {
			const int w0 = (art0[i] & 0xFF) * (256 - f), w1 = (art1[i] & 0xFF) * f, wt = w0 + w1;
			if (wt < 256)
				continue;
			for (int c = 0; c < 3; c++) {
				const int shift = 24 - 8 * c;
				int col = (int)(((art0[i] >> shift) & 0xFF) * w0 + ((art1[i] >> shift) & 0xFF) * w1) / wt;
				if (!_hdIdentity)
					col = CLIP<int>(b[c] + (((col - a[c]) * _hdK[e]) >> 8), 0, 255);
				rgb[i][c] += (col - rgb[i][c]) * (wt >> 8) / 255;
			}
		}
	};

	// screen rows y0..y1 hold game rows y..y+height; each is 4 pixels across per game pixel
	const int y0 = SkyEngine::hdRow(y), y1 = MIN<int>(SkyEngine::hdRow(y + height), _screen32.h);
	for (int sy = y0; sy < y1; sy++) {
		const int yy = sy * FULL_SCREEN_HEIGHT / SkyEngine::_hdHeight;
		uint32 *out = pixels + sy * pitch + x * s;
		const uint8 *hdLine = _hdRgb ? _hdRgb + sy * hdRow : nullptr;
		// this screen row in quarter game rows, for the HD sprites
		const int qy = ((2 * sy + 1) * FULL_SCREEN_HEIGHT * s) / (2 * SkyEngine::_hdHeight);
		for (int xx = x; xx < x + width; xx++, out += s) {
			uint8 idx = frame[yy * GAME_SCREEN_WIDTH + xx];

			if (panel) {
				// the pieces up to the topmost one that shows here, over black, and the smoothed
				// edges of pieces that show beside it; a pixel no piece accounts for is a block
				int top = -1;
				for (int n = (int)_hdPanelSprites.size() - 1; n >= 0 && top < 0; n--)
					if (shows(_hdPanelSprites[n], xx, yy))
						top = n;
				if (top >= 0 || !idx) {
					int rgb[SkyEngine::kHdScale][3];
					for (int i = 0; i < s; i++)
						for (int c = 0; c < 3; c++)
							rgb[i][c] = _palette[c];
					for (int n = 0; n < (int)_hdPanelSprites.size(); n++) {
						const HdSprite &p = _hdPanelSprites[n];
						if (p.covers(xx, yy) && (p.at(xx, yy) ? n <= top : besideShown(p, xx, yy)))
							drawArt(p, xx, yy, qy, rgb);
					}
					for (int i = 0; i < s; i++)
						out[i] = fmt.RGBToColor(rgb[i][0], rgb[i][1], rgb[i][2]);
					continue;
				}
			}

			// where the HD pixels come from: the still or room image, an animation frame, or nowhere
			const uint8 *src = nullptr;
			uint8 srcIdx = idx;         // the index the HD pixels stand for, for the colour transfer
			bool sprites = false;       // HD sprites draw over this pixel
			const uint8 *cut = nullptr; // the painted foreground goes back over them, by this much
			int cutRgb[SkyEngine::kHdScale][3];
			if (yy < _hdRows) {
				if (still) {
					// the intro: pixels the text covers differ from the clean frame and stay blocks;
					// the rest is the still where the animation hasn't changed it, else the frame
					const int pos = yy * GAME_SCREEN_WIDTH + xx;
					const uint8 clean = _hdClean ? _hdClean[pos] : still[pos];
					if (clean == idx || (introText && shows(_hdIntroText[0], xx, yy))) {
						srcIdx = clean;
						const bool inSeq = _hdSeqRgb && _hdSeqRect.contains(xx, yy);
						const int seqPos = inSeq ? (yy - _hdSeqRect.top) * _hdSeqRect.width() + (xx - _hdSeqRect.left) : 0;
						if (inSeq && _hdSeqUse[seqPos])
							src = _hdSeqRgb + ((sy - SkyEngine::hdRow(_hdSeqRect.top)) * _hdSeqRect.width() + (xx - _hdSeqRect.left)) * s * 3;
						else if (clean == still[pos])
							src = hdLine + xx * s * 3;
					}
				} else if (layer0 && _hdSeqRgb && _hdSeqItem && _hdSeqRect.contains(xx, yy) && _hdSeqClean[yy * GAME_SCREEN_WIDTH + xx] == idx
				           && _hdSeqUse[(yy - _hdSeqRect.top) * _hdSeqRect.width() + (xx - _hdSeqRect.left)]) {
					// a clip over the room has changed this pixel
					src = _hdSeqRgb + ((sy - SkyEngine::hdRow(_hdSeqRect.top)) * _hdSeqRect.width() + (xx - _hdSeqRect.left)) * s * 3;
				} else if (layer0) {
					const uint32 tile = (yy >> 3) * GRID_X + (xx >> 4);
					const uint8 l0 = layer0[tile * (GRID_W * GRID_H) + (yy & 7) * GRID_W + (xx & 15)];
					// the room shows here, or a sprite with HD art that no foreground layer covers
					const int pos = yy * GAME_SCREEN_WIDTH + xx;
					bool covered = nSpr && _hdFg[pos];
					// at a painted foreground's edge, what it covers is drawn, then the foreground over it
					if (nSpr && _hdCut && (covered ? (_hdCutKind[pos] < 2 && idx == l0) : (_hdCutKind[pos] && besideFg(xx, yy)))) {
						cut = _hdCut + (sy * GAME_SCREEN_WIDTH + xx) * s;
						roomArt(hdLine + xx * s * 3, l0, cutRgb);
						if (covered)
							idx = _hdFgBehind[pos];
						covered = false;
					}
					bool shown = l0 == idx;
					if (nSpr && !covered) {
						for (uint i = 0; i < nSpr; i++) {
							const HdSprite &p = _hdSprites[i];
							if (p.artCovers(xx, yy))
								sprites = true;
							if (!p.covers(xx, yy))
								continue;
							sprites = true;
							const uint8 n = p.pixels[(yy - p.y) * p.w + (xx - p.x)];
							if (n && n == idx)
								shown = true;
						}
					}
					if (shown) {
						src = hdLine + xx * s * 3;
						srcIdx = l0;
					} else {
						sprites = false;
					}
				}
			}

			// the foreground over what was drawn
			auto overlay = [&](int rgb[][3]) {
				for (int i = 0; cut && i < s; i++)
					for (int c = 0; c < 3; c++)
						rgb[i][c] += (cutRgb[i][c] - rgb[i][c]) * cut[i] / 255;
			};

			if (!src && cut) {
				int rgb[SkyEngine::kHdScale][3];
				for (int i = 0; i < s; i++)
					for (int c = 0; c < 3; c++)
						rgb[i][c] = _palette[idx * 3 + c];
				overlay(rgb);
				for (int i = 0; i < s; i++)
					out[i] = fmt.RGBToColor(rgb[i][0], rgb[i][1], rgb[i][2]);
				continue;
			}
			if (!src) {
				const uint32 c = fmt.RGBToColor(_palette[idx * 3], _palette[idx * 3 + 1], _palette[idx * 3 + 2]);
				for (int i = 0; i < s; i++)
					out[i] = c;
				continue;
			}

			int rgb[SkyEngine::kHdScale][3];
			roomArt(src, srcIdx, rgb);

			// HD sprites over it, in drawing order: where the sprite shows and differs from the
			// room (where it copies the scenery, the room's image is better), and its smoothed edge
			// beside such pixels. A sprite pixel something else covers is skipped.
			// A repainted frame can be empty where the original had a pixel, and then what it hides
			// shows: the sprites from base to top, and under is the pixel behind repainted ones.
			int top = -1, base = -1;
			uint8 under = idx;
			for (int n = (int)nSpr - 1; sprites && n >= 0; n--) {
				const uint8 own = _hdSprites[n].at(xx, yy);
				if (!own || (top < 0 && own != idx))
					continue;
				if (top < 0)
					top = n;
				base = n;
				under = own;
				if (!_hdSprites[n].colour)
					break;
				under = srcIdx;
			}
			for (uint n = 0; sprites && n < nSpr; n++) {
				const HdSprite &p = _hdSprites[n];
				// the pixel this sprite's own is held against to tell whether it shows
				const uint8 mine = p.at(xx, yy);
				const uint8 seen = (int)n > top ? idx : (mine && (int)n >= base) ? mine : under;
				if (p.painted) {
					// drawn where this sprite or the room shows; see-through where it changes nothing
					if (p.artCovers(xx, yy) && (mine ? mine : srcIdx) == seen)
						drawPatch(p, xx, seen, sy, rgb);
					continue;
				}
				if (!p.covers(xx, yy))
					continue;
				if (p.colour) {
					// a repainted frame has its own outline: drawn over its whole box where it or
					// the room shows, not where something else covers its own pixels
					if (!mine || mine == seen)
						drawArt(p, xx, yy, qy, rgb);
					continue;
				}
				if (mine ? (mine != seen || mine == srcIdx)
				        : !(differs(p, xx - 1, yy) || differs(p, xx + 1, yy) || differs(p, xx, yy - 1) || differs(p, xx, yy + 1)))
					continue;
				drawArt(p, xx, yy, qy, rgb);
			}
			if (introText) {
				const HdSprite &p = _hdIntroText[0];
				if (p.covers(xx, yy) && (p.at(xx, yy) ? shows(p, xx, yy) : besideShown(p, xx, yy)))
					drawArt(p, xx, yy, qy, rgb);
			}
			overlay(rgb);
			for (int i = 0; i < s; i++)
				out[i] = fmt.RGBToColor(rgb[i][0], rgb[i][1], rgb[i][2]);
		}
	}
	if (y1 > y0)
		_system->copyRectToScreen(_screen32.getBasePtr(x * s, y0), _screen32.pitch, x * s, y0, width * s, y1 - y0);
}

void Screen::renderRect(const uint8 *buffer, uint16 x, uint16 y, uint16 width, uint16 height) {
	if (SkyEngine::isHd()) {
		renderHd(_currentScreen, x, y, width, height);
	} else if (SkyEngine::isIbass()) {
		update32BitScreen(_currentScreen, x, y, width, height);
		if (_screen32.getPixels())
			_system->copyRectToScreen(_screen32.getBasePtr(x, y), _screen32.pitch, x, y, width, height);
	} else {
		_system->copyRectToScreen(buffer, GAME_SCREEN_WIDTH, x, y, width, height);
	}
}

void Screen::renderFinalFrame() {
	if (SkyEngine::isHd()) {
		// a full-screen intro still has 200 rows; everything else, 192
		renderHd(_currentScreen, 0, 0, GAME_SCREEN_WIDTH, (_hdStill && _hdRows == FULL_SCREEN_HEIGHT) ? FULL_SCREEN_HEIGHT : GAME_SCREEN_HEIGHT);
		_paletteDirty = false;
		_system->updateScreen();
	} else {
		renderFrame(_currentScreen, GAME_SCREEN_HEIGHT);
	}
}

// Draws the top 'height' rows of an 8-bit 320-wide buffer: GAME_SCREEN_HEIGHT
// for the game, FULL_SCREEN_HEIGHT for the intro's full-screen stills.
void Screen::renderFrame(uint8 *buffer, uint16 height) {
	if (SkyEngine::isIbass()) {
		update32BitScreen(buffer, 0, 0, GAME_SCREEN_WIDTH, height);
		_paletteDirty = false;
		setIcon(UI_ICON_INV, 0, GAME_SCREEN_HEIGHT - 35);
		setIcon(UI_ICON_OPTIONS, 4, 4);
		setIcon(UI_ICON_HELP, FULL_SCREEN_WIDTH - 30, 2);
		drawIbassIcon();
		drawIbassInventory();
		if (_screen32.getPixels()) {
			_system->copyRectToScreen(_screen32.getPixels(), _screen32.pitch, 0, 0, _screen32.w, _screen32.h);
			_system->updateScreen();
		}
	} else {
		_system->copyRectToScreen(buffer, GAME_SCREEN_WIDTH, 0, 0, GAME_SCREEN_WIDTH, height);
		_system->updateScreen();
	}
}

void Screen::renderControlPanel(uint8 *buffer) {
	if (SkyEngine::isHd()) {
		renderHd(buffer, 0, 0, GAME_SCREEN_WIDTH, GAME_SCREEN_HEIGHT, false);
		_system->updateScreen();
	} else if (SkyEngine::isIbass()) {
		update32BitScreen(buffer, 0, 0, GAME_SCREEN_WIDTH, GAME_SCREEN_HEIGHT);
		if (_screen32.getPixels())
			_system->copyRectToScreen(_screen32.getPixels(), _screen32.pitch, 0, 0, _screen32.w, _screen32.h);
	} else {
		_system->copyRectToScreen(buffer, GAME_SCREEN_WIDTH, 0, 0, GAME_SCREEN_WIDTH, GAME_SCREEN_HEIGHT);
	}
}

void Screen::clearScreen(bool fullscreen) {
	if (!_currentScreen)
		_currentScreen = (uint8 *)malloc(FULL_SCREEN_WIDTH * FULL_SCREEN_HEIGHT);

	if (_currentScreen)
		memset(_currentScreen, 0, FULL_SCREEN_WIDTH * FULL_SCREEN_HEIGHT);

	if (SkyEngine::isHd())
		renderFinalFrame();
	else
		renderFrame(_currentScreen, fullscreen ? FULL_SCREEN_HEIGHT : GAME_SCREEN_HEIGHT);
}

void Screen::setFocusRectangle(const Common::Rect& rect) {
	_system->setFocusRectangle(rect);
}

//set a new palette, pal is a pointer to dos vga rgb components 0..63
void Screen::setPalette(uint8 *pal) {
	convertPalette(pal, _palette);
	_paletteDirty = true;
	if (_system->getScreenFormat().bytesPerPixel == 1)
		_system->getPaletteManager()->setPalette(_palette, 0, GAME_COLORS);
	hdSyncCursorPalette();
	if (SkyEngine::isHd())
		hdRefresh();
	else
		_system->updateScreen();
}

void Screen::setPaletteEndian(uint8 *pal) {
#ifdef SCUMM_BIG_ENDIAN
	uint8 endPalette[VGA_COLORS * 3];
	for (uint16 cnt = 0; cnt < VGA_COLORS * 3; cnt++)
		endPalette[cnt] = pal[cnt ^ 1];
	convertPalette(endPalette, _palette);
#else
	convertPalette(pal, _palette);
#endif
	_paletteDirty = true;
	if (_system->getScreenFormat().bytesPerPixel == 1)
		_system->getPaletteManager()->setPalette(_palette, 0, GAME_COLORS);
	hdSyncCursorPalette();
	if (SkyEngine::isHd())
		hdRefresh();
	else
		_system->updateScreen();
}

void Screen::halvePalette() {
	uint8 halfPalette[VGA_COLORS * 3];

	for (uint8 cnt = 0; cnt < GAME_COLORS; cnt++) {
		halfPalette[cnt * 3 + 0] = _palette[cnt * 3 + 0] >> 1;
		halfPalette[cnt * 3 + 1] = _palette[cnt * 3 + 1] >> 1;
		halfPalette[cnt * 3 + 2] = _palette[cnt * 3 + 2] >> 1;
	}
	if (_system->getScreenFormat().bytesPerPixel == 1)
		_system->getPaletteManager()->setPalette(halfPalette, 0, GAME_COLORS);
}

void Screen::setPalette(uint16 fileNum) {
	uint8 *tmpPal = _skyDisk->loadFile(fileNum);
	if (tmpPal) {
		setPalette(tmpPal);
		free(tmpPal);
	} else
		warning("Screen::setPalette: can't load file nr. %d",fileNum);
}

void Screen::showScreen(uint16 fileNum, bool fullscreen) {
	if (SkyEngine::isIbass()) {
		uint8 *imgData = _skyDisk->loadFile(fileNum);

		if (imgData) {
			Common::MemoryReadStream stream(imgData, _skyDisk->_lastLoadedFileSize);

			Image::PNGDecoder decoder;
			free(_currentScreen);
			if (decoder.loadStream(stream)) {
				const Graphics::Surface *surface = decoder.getSurface();
				_currentScreen = (uint8 *)malloc(surface->pitch * surface->h);
				memcpy(_currentScreen, surface->getPixels(), surface->w * surface->h);

				renderFinalFrame();
				free(imgData);
				return;
			}
		}
		return;
	}

	// This is only used for static images in the floppy and cd intro
	free(_currentScreen);
	_currentScreen = _skyDisk->loadFile(fileNum);
	if (!fullscreen && _currentScreen) {
		// make sure the last 8 lines are forced to black.
		memset(_currentScreen + GAME_SCREEN_HEIGHT * GAME_SCREEN_WIDTH, 0, (FULL_SCREEN_HEIGHT - GAME_SCREEN_HEIGHT) * GAME_SCREEN_WIDTH);
	}

	if (SkyEngine::isHd())
		hdLoadStill(fileNum);

	if (_currentScreen)
		showScreen(_currentScreen, fullscreen);
	else
		warning("Screen::showScreen: can't load file nr. %d",fileNum);
}

void Screen::showScreen(uint8 *pScreen, bool fullscreen) {
	// Draw the buffer given, which is not always _currentScreen: the room
	// scroll in fnFadeUp passes _scrollScreen here frame by frame. HD draws
	// the room from its own images; its scroll frames come from showScrollFrame.
	if (SkyEngine::isHd())
		renderFinalFrame();
	else
		renderFrame(pScreen, fullscreen ? FULL_SCREEN_HEIGHT : GAME_SCREEN_HEIGHT);
}

//convert 3 byte 0..63 rgb to 3 byte 0..255 rgb
void Screen::convertPalette(uint8 *inPal, uint8* outPal) {
	int i;

	for (i = 0; i < VGA_COLORS; i++) {
		outPal[3 * i + 0] = (inPal[3 * i + 0] << 2) + (inPal[3 * i + 0] >> 4);
		outPal[3 * i + 1] = (inPal[3 * i + 1] << 2) + (inPal[3 * i + 1] >> 4);
		outPal[3 * i + 2] = (inPal[3 * i + 2] << 2) + (inPal[3 * i + 2] >> 4);
	}
}

void Screen::recreate() {
	// a clip over the room is over once the game redraws the room
	if (_hdSeqItem && !_seqInfo.running)
		hdSeqEndItem();
	// check the game grid for changed blocks
	if (!Logic::_scriptVariables[LAYER_0_ID])
		return;
	uint8 *gridPos = _gameGrid;
	uint8 *screenData = (uint8 *)SkyEngine::fetchItem(Logic::_scriptVariables[LAYER_0_ID]);
	if (!screenData) {
		error("Screen::recreate():\nSkyEngine::fetchItem(Logic::_scriptVariables[LAYER_0_ID](%X)) returned NULL", Logic::_scriptVariables[LAYER_0_ID]);
	}
	uint8 *screenPos = _currentScreen;

	for (uint8 cnty = 0; cnty < GRID_Y; cnty++) {
		for (uint8 cntx = 0; cntx < GRID_X; cntx++) {
			if (gridPos[0] & 0x80) {
				gridPos[0] &= 0x7F; // reset recreate flag
				gridPos[0] |= 1;    // set bit for flip routine
				uint8 *savedScreenY = screenPos;
				for (uint8 gridCntY = 0; gridCntY < GRID_H; gridCntY++) {
					memcpy(screenPos, screenData, GRID_W);
					screenPos += GAME_SCREEN_WIDTH;
					screenData += GRID_W;
				}
				screenPos = savedScreenY + GRID_W;
			} else {
				screenPos += GRID_W;
				screenData += GRID_W * GRID_H;
			}
			gridPos++;
		}
		screenPos += (GRID_H - 1) * GAME_SCREEN_WIDTH;
	}
}

void Screen::flip(bool doUpdate) {
	// iBASS renderer needs a full pass whenever the UI layer is visible
	// or the palette changed
	if ((SkyEngine::isIbass() && (isUIOpen() || _paletteDirty)) || (SkyEngine::isHd() && _paletteDirty)) {
		bool isDirty = false;

		// just clear the dirty grid flags and detect if anything changed
		for (uint8 cnty = 0; cnty < GRID_Y; cnty++) {
			for (uint8 cntx = 0; cntx < GRID_X; cntx++) {
				if (_gameGrid[cnty * GRID_X + cntx] & 1) {
					_gameGrid[cnty * GRID_X + cntx] &= ~1;
					isDirty = true;
				}
			}
		}

		if (isDirty || isUIOpen() || SkyEngine::isHd())
			renderFinalFrame();
		else if (doUpdate)
			_system->updateScreen();
		return;
	}

	bool copied = false;
	uint32 copyX, copyWidth;
	copyX = copyWidth = 0;
	for (uint8 cnty = 0; cnty < GRID_Y; cnty++) {
		for (uint8 cntx = 0; cntx < GRID_X; cntx++) {
			if (_gameGrid[cnty * GRID_X + cntx] & 1) {
				_gameGrid[cnty * GRID_X + cntx] &= ~1;
				if (!copyWidth)
					copyX = cntx * GRID_W;
				copyWidth += GRID_W;
			} else if (copyWidth) {
				renderRect(_currentScreen + cnty * GRID_H * GAME_SCREEN_WIDTH + copyX, copyX, cnty * GRID_H, copyWidth, GRID_H);
				copied = true;
				copyWidth = 0;
			}
		}
		if (copyWidth) {
			renderRect(_currentScreen + cnty * GRID_H * GAME_SCREEN_WIDTH + copyX, copyX, cnty * GRID_H, copyWidth, GRID_H);
			copied = true;
			copyWidth = 0;
		}
	}
	if (doUpdate || (SkyEngine::isIbass() && copied))
		_system->updateScreen();
}

void Screen::fnDrawScreen(uint32 palette, uint32 scroll) {
	// set up the new screen
	fnFadeDown(scroll);
	forceRefresh();
	recreate();
	spriteEngine();
	flip(false);
	fnFadeUp(palette, scroll);
}

void Screen::fnFadeDown(uint32 scroll) {
	if (((scroll != 123) && (scroll != 321)) || (SkyEngine::_systemVars->systemFlags & SF_NO_SCROLL)) {
		uint32 delayTime = _system->getMillis();
		for (uint8 cnt = 0; cnt < 32; cnt++) {
			delayTime += 20;
			palette_fadedown_helper(_palette, GAME_COLORS);
			_paletteDirty = true;
			if (!SkyEngine::isIbass() && _system->getScreenFormat().bytesPerPixel == 1)
				_system->getPaletteManager()->setPalette(_palette, 0, GAME_COLORS);
			if (SkyEngine::isHd())
				hdRefresh();
			else
				_system->updateScreen();
			int32 waitTime = (int32)delayTime - _system->getMillis();
			if (waitTime < 0)
				waitTime = 0;
			_system->delayMillis((uint)waitTime);
		}
	} else {
		// scrolling is performed by fnFadeUp. It's just prepared here
		_scrollScreen = _currentScreen;
		if (SkyEngine::isHd() && _screen32.getPixels())
			_hdSlideOld.copyFrom(_screen32);	// the old room as it is on screen, in HD
		_currentScreen = (uint8 *)malloc(FULL_SCREEN_WIDTH * FULL_SCREEN_HEIGHT);
		// the game will draw the new room into _currentScreen which
		// will be scrolled into the visible screen by fnFadeUp
		// fnFadeUp also frees the _scrollScreen
	}
}

void Screen::palette_fadedown_helper(uint8 *pal, uint num) {
	do {
		if (pal[0] >= 8)
			pal[0] -= 8;
		else
			pal[0] = 0;

		if (pal[1] >= 8)
			pal[1] -= 8;
		else
			pal[1] = 0;

		if (pal[2] >= 8)
			pal[2] -= 8;
		else
			pal[2] = 0;

		pal += 3;
	} while (--num);
}

void Screen::paletteFadeUp(uint16 fileNr) {
	if (!SkyEngine::isIbass()) {
		uint8 *pal = _skyDisk->loadFile(fileNr);
		if (pal) {
			paletteFadeUp(pal);
			free(pal);
		} else
			warning("Screen::paletteFadeUp: Can't load palette #%d",fileNr);
	}
}

void Screen::paletteFadeUp(uint8 *pal) {
	byte tmpPal[VGA_COLORS * 3];

	convertPalette(pal, tmpPal);

	uint32 delayTime = _system->getMillis();
	for (uint8 cnt = 1; cnt <= 32; cnt++) {
		delayTime += 20;

		for (uint8 colCnt = 0; colCnt < GAME_COLORS; colCnt++) {
			_palette[colCnt * 3 + 0] = (tmpPal[colCnt * 3 + 0] * cnt) >> 5;
			_palette[colCnt * 3 + 1] = (tmpPal[colCnt * 3 + 1] * cnt) >> 5;
			_palette[colCnt * 3 + 2] = (tmpPal[colCnt * 3 + 2] * cnt) >> 5;
		}
		_paletteDirty = true;
		if (!SkyEngine::isIbass() && _system->getScreenFormat().bytesPerPixel == 1)
			_system->getPaletteManager()->setPalette(_palette, 0, GAME_COLORS);
		if (SkyEngine::isHd())
			hdRefresh();
		else
			_system->updateScreen();

		int32 waitTime = (int32)delayTime - _system->getMillis();
		if (waitTime < 0)
			waitTime = 0;
		_system->delayMillis((uint)waitTime);
	}
	hdSyncCursorPalette();
}

void Screen::fnFadeUp(uint32 palNum, uint32 scroll) {
	//_currentScreen points to new screen,
	//_scrollScreen points to graphic showing old room
	if ((scroll != 123) && (scroll != 321))
		scroll = 0;

	if ((scroll == 0) || (SkyEngine::_systemVars->systemFlags & SF_NO_SCROLL)) {
		uint8 *palette = (uint8 *)_skyCompact->fetchCpt(palNum);
		if (palette == NULL)
			error("Screen::fnFadeUp: can't fetch compact %X", palNum);
#ifdef SCUMM_BIG_ENDIAN
		byte tmpPal[VGA_COLORS * 3];
		for (uint16 cnt = 0; cnt < VGA_COLORS * 3; cnt++)
			tmpPal[cnt] = palette[cnt ^ 1];
		paletteFadeUp(tmpPal);
#else
		paletteFadeUp(palette);
#endif
	} else if (scroll == 123) {	// scroll left (going right)
		assert(_currentScreen && _scrollScreen);
		uint8 *scrNewPtr, *scrOldPtr;
		for (uint8 scrollCnt = 0; scrollCnt < (GAME_SCREEN_WIDTH / SCROLL_JUMP) - 1; scrollCnt++) {
			scrNewPtr = _currentScreen + scrollCnt * SCROLL_JUMP;
			scrOldPtr = _scrollScreen;
			for (uint8 lineCnt = 0; lineCnt < GAME_SCREEN_HEIGHT; lineCnt++) {
				memmove(scrOldPtr, scrOldPtr + SCROLL_JUMP, GAME_SCREEN_WIDTH - SCROLL_JUMP);
				memcpy(scrOldPtr + GAME_SCREEN_WIDTH - SCROLL_JUMP, scrNewPtr, SCROLL_JUMP);
				scrNewPtr += GAME_SCREEN_WIDTH;
				scrOldPtr += GAME_SCREEN_WIDTH;
			}
			showScrollFrame(scroll, (scrollCnt + 1) * SCROLL_JUMP);
			waitForTick();
		}
		showScreen(_currentScreen);
	} else if (scroll == 321) {	// scroll right (going left)
		assert(_currentScreen && _scrollScreen);
		uint8 *scrNewPtr, *scrOldPtr;
		for (uint8 scrollCnt = 0; scrollCnt < (GAME_SCREEN_WIDTH / SCROLL_JUMP) - 1; scrollCnt++) {
			scrNewPtr = _currentScreen + GAME_SCREEN_WIDTH - (scrollCnt + 1) * SCROLL_JUMP;
			scrOldPtr = _scrollScreen;
			for (uint8 lineCnt = 0; lineCnt < GAME_SCREEN_HEIGHT; lineCnt++) {
				memmove(scrOldPtr + SCROLL_JUMP, scrOldPtr, GAME_SCREEN_WIDTH - SCROLL_JUMP);
				memcpy(scrOldPtr, scrNewPtr, SCROLL_JUMP);
				scrNewPtr += GAME_SCREEN_WIDTH;
				scrOldPtr += GAME_SCREEN_WIDTH;
			}
			showScrollFrame(scroll, (scrollCnt + 1) * SCROLL_JUMP);
			waitForTick();
		}
		showScreen(_currentScreen);
	}
	if (_scrollScreen) {
		free(_scrollScreen);
		_scrollScreen = NULL;
	}
	_hdSlideOld.free();
	_hdSlideNew.free();
}

// One frame of a scrolling room exit, 'shift' game pixels in: _scrollScreen holds it at 320x192.
// In HD the 8-bit frame can't be drawn (the HD images are one room each), so the two rooms'
// HD frames slide across each other by the same amount at kHdScale.
void Screen::showScrollFrame(uint32 scroll, uint16 shift) {
	if (!SkyEngine::isHd() || !_hdSlideOld.getPixels()) {
		showScreen(_scrollScreen);
		return;
	}
	if (!_hdSlideNew.getPixels()) {
		// the new room in HD, into _screen32 without showing it
		renderHd(_currentScreen, 0, 0, GAME_SCREEN_WIDTH, GAME_SCREEN_HEIGHT);
		_paletteDirty = false;
		_hdSlideNew.copyFrom(_screen32);
	}
	if (_hdSlideOld.w != _screen32.w || _hdSlideOld.h != _screen32.h || _screen32.format.bytesPerPixel != 4) {
		renderFinalFrame();
		return;
	}
	const int w = _screen32.w;
	const int px = MIN<int>(shift * SkyEngine::kHdScale, w);
	for (int y = 0; y < _screen32.h; y++) {
		uint32 *out = (uint32 *)_screen32.getBasePtr(0, y);
		const uint32 *oldRow = (const uint32 *)_hdSlideOld.getBasePtr(0, y);
		const uint32 *newRow = (const uint32 *)_hdSlideNew.getBasePtr(0, y);
		if (scroll == 123) {	// old room leaves to the left, new room comes in from the right
			memcpy(out, oldRow + px, (w - px) * 4);
			memcpy(out + w - px, newRow, px * 4);
		} else {				// old room leaves to the right, new room comes in from the left
			memcpy(out, newRow + w - px, px * 4);
			memcpy(out + px, oldRow, (w - px) * 4);
		}
	}
	_system->copyRectToScreen(_screen32.getPixels(), _screen32.pitch, 0, 0, _screen32.w, _screen32.h);
	_system->updateScreen();
}

void Screen::waitForTick() {
	uint32 start = _system->getMillis();
	uint32 end = start + 20 - (start % 20);
	uint32 remain;

	Common::EventManager *eventMan = _system->getEventManager();
	Common::Event event;

	while (true) {
		while (eventMan->pollEvent(event))
			;

		start = _system->getMillis();

		if (start >= end)
			return;

		remain = end - start;
		if (remain < 10) {
			_system->delayMillis(remain);
			return;
		}

		_system->delayMillis(10);
	}
}

void Screen::waitForSequence() {
	Common::EventManager *eventMan = _system->getEventManager();
	Common::Event event;

	while (_seqInfo.running) {
		processSequence();

		_system->delayMillis(20);
		while (eventMan->pollEvent(event))
			;
	}
}

void Screen::startSequence(uint16 fileNum) {
	if (SkyEngine::isHd())
		hdSeqStart(fileNum);
	_seqInfo.seqData = _skyDisk->loadFile(fileNum);
	_seqInfo.nextFrame = _system->getMillis() + 60;
	_seqInfo.framesLeft = _seqInfo.seqData[0];
	_seqInfo.seqDataPos = _seqInfo.seqData + 1;
	_seqInfo.running = true;
	_seqInfo.runningItem = false;
}

void Screen::startSequenceItem(uint16 itemNum) {
	if (SkyEngine::isHd())
		hdSeqStartItem(itemNum);
	_seqInfo.seqData = (uint8 *)SkyEngine::fetchItem(itemNum);
	_seqInfo.nextFrame = _system->getMillis() + 60;
	_seqInfo.framesLeft = _seqInfo.seqData[0] - 1;
	_seqInfo.seqDataPos = _seqInfo.seqData + 1;
	_seqInfo.running = true;
	_seqInfo.runningItem = true;
}

void Screen::stopSequence() {
	_seqInfo.running = false;
	waitForTick();
	waitForTick();
	_seqInfo.nextFrame = _seqInfo.framesLeft = 0;
	free(_seqInfo.seqData);
	_seqInfo.seqData = _seqInfo.seqDataPos = NULL;
}

void Screen::processSequence() {
	if (!_seqInfo.running)
		return;

	if (_system->getMillis() < _seqInfo.nextFrame)
		return;

	_seqInfo.nextFrame += 60;

	memset(_seqGrid, 0, 12 * 20);

	uint32 screenPos = 0;

	uint8 nrToSkip, nrToDo, cnt;
	do {
		do {
			nrToSkip = _seqInfo.seqDataPos[0];
			_seqInfo.seqDataPos++;
			screenPos += nrToSkip;
		} while (nrToSkip == 0xFF);

		do {
			nrToDo = _seqInfo.seqDataPos[0];
			_seqInfo.seqDataPos++;

			uint8 gridSta = (uint8)((screenPos / (GAME_SCREEN_WIDTH * 16))*20 + ((screenPos % GAME_SCREEN_WIDTH) >> 4));
			uint8 gridEnd = (uint8)(((screenPos+nrToDo) / (GAME_SCREEN_WIDTH * 16))*20 + (((screenPos+nrToDo) % GAME_SCREEN_WIDTH) >> 4));
			gridSta = MIN(gridSta, (uint8)(12 * 20 - 1));
			gridEnd = MIN(gridEnd, (uint8)(12 * 20 - 1));
			if (gridEnd >= gridSta)
				for (cnt = gridSta; cnt <= gridEnd; cnt++)
					_seqGrid[cnt] = 1;
			else {
				for (cnt = gridSta; cnt < (gridSta / 20 + 1) * 20; cnt++)
					_seqGrid[cnt] = 1;
				for (cnt = (gridEnd / 20) * 20; cnt <= gridEnd; cnt++)
					_seqGrid[cnt] = 1;
			}

			for (cnt = 0; cnt < nrToDo; cnt++) {
				_currentScreen[screenPos] = _seqInfo.seqDataPos[0];
				if (_hdClean && !_seqInfo.runningItem)
					_hdClean[screenPos] = _seqInfo.seqDataPos[0];
				else if (_hdSeqItem && _seqInfo.runningItem)
					_hdSeqClean[screenPos] = _seqInfo.seqDataPos[0];
				_seqInfo.seqDataPos++;
				screenPos++;
			}
		} while (nrToDo == 0xFF);
	} while (screenPos < (GAME_SCREEN_WIDTH * GAME_SCREEN_HEIGHT));
	if (SkyEngine::isHd() && (!_seqInfo.runningItem || _hdSeqItem))
		hdSeqFrame();
	if (SkyEngine::isIbass() && (isUIOpen() || _paletteDirty)) {
		renderFinalFrame();
	} else {
		uint8 *gridPtr = _seqGrid; uint8 *scrPtr = _currentScreen; uint8 *rectPtr = NULL;
		uint8 rectWid = 0, rectX = 0, rectY = 0;
		for (uint8 cnty = 0; cnty < 12; cnty++) {
			for (uint8 cntx = 0; cntx < 20; cntx++) {
				if (*gridPtr) {
					if (!rectWid) {
						rectX = cntx;
						rectY = cnty;
						rectPtr = scrPtr;
					}
					rectWid++;
				} else if (rectWid) {
					renderRect(rectPtr, rectX << 4, rectY << 4, rectWid << 4, 16);
					rectWid = 0;
				}
				scrPtr += 16;
				gridPtr++;
			}
			if (rectWid) {
				renderRect(rectPtr, rectX << 4, rectY << 4, rectWid << 4, 16);
				rectWid = 0;
			}
			scrPtr += 15 * GAME_SCREEN_WIDTH;
		}
		// the whole area of an HD animation frame, not just the blocks this frame changed
		if (_hdSeqRgb)
			renderHd(_currentScreen, _hdSeqRect.left, _hdSeqRect.top, _hdSeqRect.width(), _hdSeqRect.height());
	}
	_system->updateScreen();
	_seqInfo.framesLeft--;

	if (_seqInfo.framesLeft == 0) {
		_seqInfo.running = false;
		if (!_seqInfo.runningItem)
			free(_seqInfo.seqData);
		_seqInfo.seqData = _seqInfo.seqDataPos = NULL;
	}
}

//- sprites.asm routines

void Screen::spriteEngine() {
	if (SkyEngine::isHd()) {
		_hdSprites.clear();
		memset(_hdFg, 0, sizeof(_hdFg));
	}
	doSprites(BACK);
	sortSprites();
	doSprites(FORE);
}

void Screen::sortSprites() {
	StSortList sortList[30];
	uint32 currDrawList = DRAW_LIST_NO;
	uint32 loadDrawList;

	bool nextDrawList = false;
	while (Logic::_scriptVariables[currDrawList]) {
		// big_sort_loop
		uint32 spriteCnt = 0;
		loadDrawList = Logic::_scriptVariables[currDrawList];
		currDrawList++;

		do { // a_new_draw_list:
			uint16 *drawListData = (uint16 *)_skyCompact->fetchCpt(loadDrawList);
			nextDrawList = false;
			while ((!nextDrawList) && (drawListData[0])) {
				if (drawListData[0] == 0xFFFF) {
					loadDrawList = drawListData[1];
					nextDrawList = true;
				} else {
					// process_this_id:
					Compact *spriteComp = _skyCompact->fetchCpt(drawListData[0]);
					if ((spriteComp->status & 4) && // is it sortable playfield?(!?!)
						(spriteComp->screen == Logic::_scriptVariables[SCREEN])) { // on current screen
							DataFileHeader *spriteData =
								(DataFileHeader *)SkyEngine::fetchItem(spriteComp->frame >> 6);
							if (!spriteData) {
								debug(9,"Missing file %d", spriteComp->frame >> 6);
								spriteComp->status = 0;
							} else {
								sortList[spriteCnt].yCood = spriteComp->ycood + spriteData->s_offset_y + spriteData->s_height;
								sortList[spriteCnt].compact = spriteComp;
								sortList[spriteCnt].sprite = spriteData;
								spriteCnt++;
							}
					}
					drawListData++;
				}
			}
		} while (nextDrawList);
		// made_list:
		if (spriteCnt > 1) { // bubble sort
			for (uint32 cnt1 = 0; cnt1 < spriteCnt - 1; cnt1++)
				for (uint32 cnt2 = cnt1 + 1; cnt2 < spriteCnt; cnt2++)
					if (sortList[cnt1].yCood > sortList[cnt2].yCood) {
						StSortList tmp;
						tmp.yCood = sortList[cnt1].yCood;
						tmp.sprite = sortList[cnt1].sprite;
						tmp.compact = sortList[cnt1].compact;
						sortList[cnt1].yCood = sortList[cnt2].yCood;
						sortList[cnt1].sprite = sortList[cnt2].sprite;
						sortList[cnt1].compact = sortList[cnt2].compact;
						sortList[cnt2].yCood = tmp.yCood;
						sortList[cnt2].sprite = tmp.sprite;
						sortList[cnt2].compact = tmp.compact;
					}
		}
		for (uint32 cnt = 0; cnt < spriteCnt; cnt++) {
			drawSprite((uint8 *)sortList[cnt].sprite, sortList[cnt].compact);
			if (sortList[cnt].compact->status & 8)
				vectorToGame(0x81);
			else
				vectorToGame(1);
			if (!(sortList[cnt].compact->status & 0x200))
				verticalMask();
		}
	}
}

void Screen::doSprites(uint8 layer) {
	uint16 drawListNum = DRAW_LIST_NO;
	uint32 idNum;
	uint16* drawList;
	while (Logic::_scriptVariables[drawListNum]) { // std sp loop
		idNum = Logic::_scriptVariables[drawListNum];
		drawListNum++;

		drawList = (uint16 *)_skyCompact->fetchCpt(idNum);
		while (drawList[0]) {
			// new_draw_list:
			while ((drawList[0] != 0) && (drawList[0] != 0xFFFF)) {
				// back_loop:
				// not_new_list
				Compact *spriteData = _skyCompact->fetchCpt(drawList[0]);
				drawList++;
				if ((spriteData->status & (1 << layer)) &&
						(spriteData->screen == Logic::_scriptVariables[SCREEN])) {
					uint8 *toBeDrawn = (uint8 *)SkyEngine::fetchItem(spriteData->frame >> 6);
					if (!toBeDrawn) {
						debug(9, "Spritedata %d not loaded", spriteData->frame >> 6);
						spriteData->status = 0;
					} else {
						drawSprite(toBeDrawn, spriteData);
						if (layer == BACK)
							verticalMask();
						if (spriteData->status & 8)
							vectorToGame(0x81);
						else
							vectorToGame(1);
					}
				}
			}
			while (drawList[0] == 0xFFFF)
				drawList = (uint16 *)_skyCompact->fetchCpt(drawList[1]);
		}
	}
}

void Screen::drawSprite(uint8 *spriteInfo, Compact *sprCompact) {
	if (spriteInfo == NULL) {
		warning("Screen::drawSprite Can't draw sprite. Data %d was not loaded", sprCompact->frame >> 6);
		sprCompact->status = 0;
		return;
	}
	DataFileHeader *sprDataFile = (DataFileHeader *)spriteInfo;
	_sprWidth = sprDataFile->s_width;
	_sprHeight = sprDataFile->s_height;
	_maskX1 = _maskX2 = 0;
	uint8 *spriteData = spriteInfo + (sprCompact->frame & 0x3F) * sprDataFile->s_sp_size;
	spriteData += sizeof(DataFileHeader);
	int32 spriteY = sprCompact->ycood + sprDataFile->s_offset_y - TOP_LEFT_Y;
	if (spriteY < 0) {
		spriteY = -spriteY;
		if (_sprHeight <= (uint32)spriteY) {
			_sprWidth = 0;
			return;
		}
		_sprHeight -= spriteY;
		spriteData += sprDataFile->s_width * spriteY;
		spriteY = 0;
	} else {
		int32 botClip = GAME_SCREEN_HEIGHT - sprDataFile->s_height - spriteY;
		if (botClip < 0) {
			botClip = -botClip;
			if (_sprHeight <= (uint32)botClip) {
				_sprWidth = 0;
				return;
			}
			_sprHeight -= botClip;
		}
	}
	_sprY = (uint32)spriteY;
	int32 spriteX = sprCompact->xcood + sprDataFile->s_offset_x - TOP_LEFT_X;
	if (spriteX < 0) {
		spriteX = -spriteX;
		if (_sprWidth <= (uint32)spriteX) {
			_sprWidth = 0;
			return;
		}
		_sprWidth -= spriteX;
		_maskX1 = spriteX;
		spriteX = 0;
	} else {
		int32 rightClip = GAME_SCREEN_WIDTH - (sprDataFile->s_width + spriteX);
		if (rightClip < 0) {
			rightClip = (-rightClip) + 1;
			if (_sprWidth <= (uint32)rightClip) {
				_sprWidth = 0;
				return;
			}
			_sprWidth -= rightClip;
			_maskX2 = rightClip;
		}
	}
	_sprX = (uint32)spriteX;
	uint8 *screenPtr = _currentScreen + _sprY * GAME_SCREEN_WIDTH + _sprX;
	if ((_sprHeight > 192) || (_sprY > 192)) {
		_sprWidth = 0;
		return;
	}
	if ((_sprX + _sprWidth > 320) || (_sprY + _sprHeight > 192)) {
		warning("Screen::drawSprite fatal error: got x = %d, y = %d, w = %d, h = %d",_sprX, _sprY, _sprWidth, _sprHeight);
		_sprWidth = 0;
		return;
	}

	if (SkyEngine::isHd())
		hdRecordSprite(spriteInfo, sprCompact);
	for (uint16 cnty = 0; cnty < _sprHeight; cnty++) {
		for (uint16 cntx = 0; cntx < _sprWidth; cntx++)
			if (spriteData[cntx + _maskX1]) {
				screenPtr[cntx] = spriteData[cntx + _maskX1];
				// it now stands in front of the foreground that covered a sprite behind it
				_hdFg[screenPtr + cntx - _currentScreen] = 0;
			}
		spriteData += _sprWidth + _maskX2 + _maskX1;
		screenPtr += GAME_SCREEN_WIDTH;
	}
	// Convert the sprite coordinate/size values to blocks for vertical mask and/or vector to game
	_sprWidth += _sprX + GRID_W-1;
	_sprHeight += _sprY + GRID_H-1;

	_sprX >>= GRID_W_SHIFT;
	_sprWidth >>= GRID_W_SHIFT;
	_sprY >>= GRID_H_SHIFT;
	_sprHeight >>= GRID_H_SHIFT;

	_sprWidth -= _sprX;
	_sprHeight -= _sprY;
}

void Screen::vectorToGame(uint8 gridVal) {
	if (_sprWidth == 0)
		return;
	uint8 *trgGrid = _gameGrid + _sprY * GRID_X +_sprX;
	for (uint32 cnty = 0; cnty < _sprHeight; cnty++) {
		for (uint32 cntx = 0; cntx < _sprWidth; cntx++)
			trgGrid[cntx] |= gridVal;
		trgGrid += GRID_X;
	}
}

void Screen::vertMaskSub(uint16 *grid, uint32 gridOfs, uint8 *screenPtr, uint32 layerId) {
	for (uint32 cntx = 0; cntx < _sprHeight; cntx++) { // start_x | block_loop
		if (grid[gridOfs]) {
			if (!(FROM_LE_16(grid[gridOfs]) & 0x8000)) {
				uint32 gridVal = FROM_LE_16(grid[gridOfs]) - 1;
				gridVal *= GRID_W * GRID_H;
				uint8 *dataSrc = (uint8 *)SkyEngine::fetchItem(Logic::_scriptVariables[layerId]) + gridVal;
				uint8 *dataTrg = screenPtr;
				for (uint32 grdCntY = 0; grdCntY < GRID_H; grdCntY++) {
					for (uint32 grdCntX = 0; grdCntX < GRID_W; grdCntX++)
						if (dataSrc[grdCntX]) {
							const int pos = dataTrg + grdCntX - _currentScreen;
							if (!_hdFg[pos])
								_hdFgBehind[pos] = dataTrg[grdCntX];
							dataTrg[grdCntX] = dataSrc[grdCntX];
							_hdFg[pos] = 1;
						}
					dataSrc += GRID_W;
					dataTrg += GAME_SCREEN_WIDTH;
				}
			} // dummy_end:
			screenPtr -= GRID_H * GAME_SCREEN_WIDTH;
			gridOfs -= GRID_X;
		} else
			return;
	} // next_x
}

void Screen::verticalMask() {
	if (_sprWidth == 0)
		return;
	uint32 startGridOfs = (_sprY + _sprHeight - 1) * GRID_X + _sprX;
	uint8 *startScreenPtr = (_sprY + _sprHeight - 1) * GRID_H * GAME_SCREEN_WIDTH + _sprX * GRID_W + _currentScreen;

	for (uint32 layerCnt = LAYER_1_ID; layerCnt <= LAYER_3_ID; layerCnt++) {
		uint32 gridOfs = startGridOfs;
		uint8 *screenPtr = startScreenPtr;
		for (uint32 widCnt = 0; widCnt < _sprWidth; widCnt++) { // x_loop
			uint32 nLayerCnt = layerCnt;
			while (Logic::_scriptVariables[nLayerCnt + 3]) {
				uint16 *scrGrid;
				scrGrid = (uint16 *)SkyEngine::fetchItem(Logic::_scriptVariables[layerCnt + 3]);
				if (scrGrid[gridOfs]) {
					vertMaskSub(scrGrid, gridOfs, screenPtr, layerCnt);
					break;
				} else
					nLayerCnt++;
			}
			// next_x:
			screenPtr += GRID_W;
			gridOfs++;
		}
	}
}

void Screen::paintBox(uint16 x, uint16 y) {
	uint8 *screenPos = _currentScreen + y * GAME_SCREEN_WIDTH + x;
	memset(screenPos, 255, 8);
	for (uint8 cnt = 1; cnt < 8; cnt++) {
		*(screenPos + cnt * GAME_SCREEN_WIDTH) = 255;
		*(screenPos + cnt * GAME_SCREEN_WIDTH + 7) = 255;
	}
	memset(screenPos + 7 * GAME_SCREEN_WIDTH, 255, 7);
}

void Screen::showGrid(uint8 *gridBuf) {
	uint32 gridData = 0;
	uint8 bitsLeft = 0;
	for (uint16 cnty = 0; cnty < GAME_SCREEN_HEIGHT >> 3; cnty++) {
		for (uint16 cntx = 0; cntx < GAME_SCREEN_WIDTH >> 3; cntx++) {
			if (!bitsLeft) {
				bitsLeft = 32;
				gridData = *(uint32 *)gridBuf;
				gridBuf += 4;
			}
			if (gridData & 0x80000000)
				paintBox(cntx << 3, cnty << 3);
			bitsLeft--;
			gridData <<= 1;
		}
	}
	renderFinalFrame();

}

} // End of namespace Sky
