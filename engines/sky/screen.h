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

#ifndef SKY_SCREEN_H
#define SKY_SCREEN_H


#include "common/scummsys.h"
#include "common/array.h"
#include "common/rect.h"
#include "common/str.h"
#include "common/hash-str.h"
#include "common/hashmap.h"
#include "sky/skydefs.h"
#include "sky/struc.h"

#include "graphics/surface.h"

class OSystem;

namespace Common {
struct Rect;
}

namespace Sky {

class Disk;
class SkyEngine;
class SkyCompact;
struct Compact;
struct DataFileHeader;
struct Icon;

#define SCROLL_JUMP		16
#define VGA_COLORS		256
#define GAME_COLORS		240

#define FORE 1
#define BACK 0
#define NUM_INV_ANIMS	44	// unique textures
#define NUM_INV_ICONS	20	// (max) number of on-screen items
#define NUM_PROXIMITY_ICONS 16	// (max) number of proximity icons

typedef struct {
	uint16 yCood;
	Compact *compact;
	DataFileHeader *sprite;
} StSortList;

enum UIIcon : uint8{
	UI_ICON_INV = 0,
	UI_ICON_LOOK,
	UI_ICON_USE,
	UI_ICON_HAND,
	UI_ICON_MOUTH,
	UI_ICON_HELP,
	UI_ICON_OPTIONS,
	UI_ICON_UP,
	UI_ICON_DOWN,
	UI_ICON_LEFT,
	UI_ICON_RIGHT,
	NUM_UI_ICONS
};

extern const int invIconId[];

class Screen {
public:
	Screen(OSystem *pSystem, Disk *pDisk, SkyCompact *skyCompact);
	~Screen();
	void setPalette(uint8 *pal);
	void setPaletteEndian(uint8 *pal);
	void setPalette(uint16 fileNum);
	void paletteFadeUp(uint8 *pal);
	void paletteFadeUp(uint16 fileNr);

	void showScreen(uint16 fileNum, bool fullscreen = false);
	void showScreen(uint8 *pScreen, bool fullscreen = false);

	void handleTimer();
	void startSequence(uint16 fileNum);
	void startSequenceItem(uint16 itemNum);
	void stopSequence();
	bool sequenceRunning() { return _seqInfo.running; }
	void processSequence();
	void waitForSequence();
	uint32 seqFramesLeft() { return _seqInfo.framesLeft; }
	uint8 *giveCurrent() { return _currentScreen; }
	void halvePalette();

	//- regular screen.asm routines
	void forceRefresh() { memset(_gameGrid, 0x80, GRID_X * GRID_Y); }
	void fnFadeUp(uint32 palNum, uint32 scroll);
	void fnFadeDown(uint32 scroll);
	void fnDrawScreen(uint32 palette, uint32 scroll);
	void clearScreen(bool fullscreen = false);
	void setFocusRectangle(const Common::Rect& rect);

	void recreate();
	void flip(bool doUpdate = true);

	void spriteEngine();

	void paintBox(uint16 x, uint16 y);
	void showGrid(uint8 *gridBuf);
	Graphics::Surface _screen32;
	Graphics::Surface _iconSurface;
	void renderFinalFrame();
	void renderFrame(uint8 *buffer, uint16 height);
	void renderRect(const uint8 *buffer, uint16 x, uint16 y, uint16 width, uint16 height);
	void renderControlPanel(uint8 *buffer);
	void update32BitScreen(uint8 *overrideBuffer, uint16 x, uint16 y, uint16 width, uint16 height);
	// CL-004: draw a rect of an 8-bit frame at kHdScale, with the room's HD background
	// wherever the frame still shows layer 0
	void renderHd(const uint8 *frame, uint16 x, uint16 y, uint16 width, uint16 height, bool useHd = true);
	// redraw the last full frame, after a palette change
	void hdRefresh();
	// draw a rect of the current frame, for code that writes to it directly (the intro's text)
	// HD text and control panel; hdInstance() is null unless HD is on
	struct HdGlyph {
		uint8 letter;
		int x, y;
	};
	static Screen *hdInstance();
	void hdMakeText(const uint8 *data, uint32 charSet, const Common::Array<HdGlyph> &glyphs);
	void hdPanelClear() { _hdPanelSprites.clear(); }
	void hdPanelFile(const void *data, uint32 fileNr);
	void hdPanelForget();
	void hdPanelDraw(const void *data, uint32 frame, int x, int y);
	void hdPanelBar(int x, int y, int w, int h, uint8 color);
	void hdIntroText(const uint8 *data, int x, int y);
	void hdIntroTextClear() { _hdIntroText.clear(); }
	void hdRenderRect(uint16 x, uint16 y, uint16 width, uint16 height) { renderHd(_currentScreen, x, y, width, height); }
	Icon _uiIcon[NUM_UI_ICONS];
	Icon _proximityIcon[NUM_PROXIMITY_ICONS];
	Icon _invIcon[NUM_INV_ICONS];
	Icon _dragIcon;

	void setIcon(int idx, int x, int y);
	void drawIbassIcon();
	void drawIbassInventory();
	void initIbassIcon(int idx, const char *filename);
	void clearIbassIcon(int idx, bool fade);
	void clearAllIbassIcons(bool fade);

	bool isUIOpen();

	void addInvIcon(int frame, int x, int y, bool highlighted = false);
	void showInventory(int x1, int y1, int x2, int y2);
	void hideInventory(void);
	void clearAllInvIcons();
	int getInventoryAnimIdx(int frame);

	void setProximityIcon(int idx, int x, int y, float alpha, int frame);
	void clearAllProximityIcons(bool fade = true);
	void clearProximityIcon(int idx, bool fade = true);
	void setProximityNotAnimate(int idx);

	void setDragIcon(int frame, bool highlighted = false);
	void clearDragIcon();
	void setDragIconHighlight(bool highlighted);

protected:

	int _invX1;
	int _invY1;
	int _invX2;
	int _invY2;
	bool _invVisible;
	int _invIconsInUse;

	Animation *_invAnim[NUM_INV_ANIMS];


private:
	OSystem *_system;
	Disk *_skyDisk;
	SkyCompact *_skyCompact;
	static uint8 _top16Colors[16 * 3];
	uint8 _palette[VGA_COLORS * 3];
	uint32 _currentPalette;
	bool _paletteDirty;
	uint8 _seqGrid[20 * 12];

	void waitForTick();

	uint8 *_gameGrid;
	uint8 *_currentScreen;
	uint8 *_scrollScreen;
	struct {
		uint32 nextFrame;
		uint32 framesLeft;
		uint8 *seqData;
		uint8 *seqDataPos;
		volatile bool running;
		bool runningItem; // when playing an item, don't free it afterwards.
	} _seqInfo;

	//- more regular screen.asm + layer.asm routines
	void convertPalette(uint8 *inPal, uint8* outPal);
	void palette_fadedown_helper(uint8 *pal, uint num);

	//- sprite.asm routines
	// fixme: get rid of these globals
	uint32 _sprWidth, _sprHeight, _sprX, _sprY, _maskX1, _maskX2;
	void doSprites(uint8 layer);
	void sortSprites();
	void drawSprite(uint8 *spriteData, Compact *sprCompact);
	void verticalMask();
	void vertMaskSub(uint16 *grid, uint32 gridOfs, uint8 *screenPtr, uint32 layerId);
	void vectorToGame(uint8 gridVal);

	// CL-004 HD backgrounds: hd/<dsk file>.png (RGB at kHdScale) and hd/<dsk file>.pal,
	// the palette the background was drawn with
	uint32 _hdItem;                     // layer-0 item the HD image belongs to, or kHdStill
	// a scrolling room exit: both rooms as HD frames, slid across each other like _scrollScreen
	Graphics::Surface _hdSlideOld, _hdSlideNew;
	void showScrollFrame(uint32 scroll, uint16 shift);
	uint8 *_hdRgb;                      // HD image at screen rows, 3 bytes per pixel, or null
	uint8 *_hdStill;                    // intro still: its original 8-bit pixels, while it's the background
	uint8 *_hdClean;                    // the still plus the animation drawn over it, without the intro's text
	// animation frames: hd/seq/<file>.idx lists, per frame, the area (in game pixels) where the
	// frame differs from what it's drawn over (an intro still, or for a clip over a room, the screen
	// as the clip starts); hd/seq/<file>-<frame>.png is that area at 4x
	uint32 _hdSeqFile;
	int _hdSeqFrame;
	Common::Array<Common::Rect> _hdSeqRects;
	uint8 *_hdSeqRgb;                   // the current frame's area at screen rows, or null
	Common::Rect _hdSeqRect;
	Common::Array<uint8> _hdSeqUse;     // per game pixel in _hdSeqRect: draw from the frame
	bool _hdDump;                       // sky_hd_dump: a folder to write every intro frame to
	Common::String _hdDumpIdx;          // the current sequence's .idx text, while dumping
	bool _hdSeqItem;                    // a clip over a room is playing, or its last frame still shows
	uint8 *_hdSeqL0;                    // that room's layer 0 (in tiles), kept while the next room loads
	uint8 *_hdSeqBase;                  // the screen as the clip started
	uint8 *_hdSeqClean;                 // that plus the clip's frames so far
	void hdSeqStart(uint32 fileNr);
	void hdSeqStartItem(uint16 itemNum);
	void hdSeqEndItem();
	void hdSeqLoadIdx(uint32 fileNr);
	void hdSeqFrame();
	void hdSeqDrop();
	uint8 *hdResample(const Graphics::Surface &src, int gameY0, int gameRows);
	int _hdRows;                        // game rows the HD image covers (192, or 200 for a full-screen still)
	static const uint32 kHdStill = 0xFFFFFFFF;
	uint8 _hdPalA[VGA_COLORS * 3];      // palette the HD image matches
	uint8 _hdLutPal[VGA_COLORS * 3];    // palette the transfer table was built for
	int32 _hdK[VGA_COLORS];             // brightness ratio B/A per index, 8.8 fixed point
	bool _hdIdentity;                   // current palette equals _hdPalA
	// HD sprites: hd/spr/<file>.png holds each frame at 4x as palette indices, per pixel
	// R index, G second index, B blend toward G, A opacity (spritescale.py writes them).
	// Animated scenery has hd/patch/<room file>-<file>-<x>-<y>.png instead, painted into the room's
	// HD image at that place (scenepatch.py); hd/patch/places.txt lists them. The game draws some
	// of them a pixel away from where they belong
	struct HdSprite {
		const Graphics::Surface *atlas; // RGBA8888, or null for a plain bar of its pixels' colour
		int x, y, w, h, frame;          // top-left in game pixels (may be off screen), size
		Common::Array<uint8> pixels;    // the frame's own pixels, 0 transparent
		uint8 pen;                      // text: the colour that index 1 in the art stands for; else 0
		bool painted;                   // the atlas is a scenery patch: colours under _hdPalA, with opacity
		bool colour;                    // the atlas is one full-colour frame (hd/sprc), painted under refPal
		const uint8 *refPal;            // colour: the palette the frame was painted under, or null
		int gain[2][3];                 // colour: how much brighter cloth and skin are now than under refPal, per channel, 8.8
		int artX, artY;                 // a patch: where its art belongs in the room
		HdSprite() : atlas(nullptr), x(0), y(0), w(0), h(0), frame(0), pen(0), painted(false), colour(false), refPal(nullptr), artX(0), artY(0) {
			gain[0][0] = gain[0][1] = gain[0][2] = gain[1][0] = gain[1][1] = gain[1][2] = 256;
		}
		bool covers(int gx, int gy) const { return gx >= x && gx < x + w && gy >= y && gy < y + h; }
		bool artCovers(int gx, int gy) const { return painted && gx >= artX && gx < artX + w && gy >= artY && gy < artY + h; }
		uint8 at(int gx, int gy) const { return covers(gx, gy) ? pixels[(gy - y) * w + (gx - x)] : 0; }
	};
	// HD text, made from hd/font/<font file>.png along with the text, and found again by its data
	struct HdText {
		const uint8 *data;              // the text sprite it was made for, or null once that's replaced
		int w, h;
		Common::Array<uint8> shape;     // its pixels: 0, 1 (letter) or 240 (edge)
		Graphics::Surface *art;
	};
	Common::Array<HdText> _hdTexts;
	Graphics::Surface *_hdFonts[3];     // by character set
	bool _hdFontTried[3];
	struct HdPanelFile {
		const void *data;
		Graphics::Surface *art;         // or null
	};
	Common::Array<HdPanelFile> _hdPanelFiles; // the control panel's loaded sprites and their HD art
	Common::Array<HdSprite> _hdPanelSprites;  // what the control panel's buffer holds, in drawing order
	Common::Array<HdSprite> _hdIntroText;     // the text over an intro still
	Graphics::Surface *hdLoadArt(const char *folder, const Common::String &name);
	const Graphics::Surface *hdSpriteArt(const char *folder, const Common::String &name);
	void hdLoadPlaces();
	// Full-colour frames, for sprites repainted by hand: hd/sprc/<file>-<frame>.png, RGBA at
	// kHdScale, listed in hd/sprc/frames.txt as "<file> <frame>" lines, with hd/sprc/<file>.pal,
	// the palette they were painted under (256 RGB, 8-bit). They take the place of hd/spr art.
	void hdLoadColourFrames();
	Common::HashMap<Common::String, bool> _hdColourFrames;          // "<file>-<frame>" listed
	Common::HashMap<uint32, Common::Array<uint8> > _hdColourPals;   // file -> its .pal
	uint32 hdFullFileNr(uint32 item);
	bool hdFindText(const uint8 *data, HdSprite &spr);
	void hdPruneTexts(uint keep);
	void hdPanelAdd(const HdSprite &spr);
	Common::Array<HdSprite> _hdSprites; // this frame's sprites with HD art, in drawing order
	Common::HashMap<Common::String, Graphics::Surface *> _hdSprCache; // <folder>/<name> -> its HD art, or null
	Common::HashMap<uint32, Common::Array<Common::Point> > _hdPlaces; // (room << 16) | sprite file -> its patches' places
	Common::Array<Graphics::Surface *> _hdSprArt;              // owns the art in _hdSprCache
	uint8 _hdFg[GAME_SCREEN_WIDTH * GAME_SCREEN_HEIGHT]; // 1 where a foreground layer covers a sprite
	uint8 _hdFgBehind[GAME_SCREEN_WIDTH * GAME_SCREEN_HEIGHT]; // the pixel it covers there
	// hd/fg/<room file>.png: how much of each HD pixel the foreground covers, as painted. The layers
	// are cut out in game pixels, and the painted things in them don't keep to those
	// (foreground.py writes them). Without one, the layers' own pixels are the cut-out
	uint8 *_hdCut;                      // at screen rows, one byte per pixel, or null
	uint8 _hdCutKind[GAME_SCREEN_WIDTH * GAME_SCREEN_HEIGHT]; // per game pixel: 0 clear, 1 partly, 2 covered
	void hdLoadCut(uint32 fileNr);
	bool _hdSprOn;
	void hdRecordSprite(const uint8 *spriteInfo, const Compact *sprCompact);
	void hdDropSprites(bool keepShown = false);
	bool _hdLutValid;
	const uint8 *_hdPanel;              // the control panel's buffer while it's the last thing drawn, else null
	void hdSyncBackground();
	bool hdLoadImage(uint32 fileNr);
	void hdDropImage();
	void hdLoadStill(uint16 fileNr);
	void hdBuildLut();
	void hdSyncCursorPalette();
};

} // End of namespace Sky

#endif //SKYSCREEN_H
