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


#ifndef TERRAGLYPH_MMFW_INPUT_H
#define TERRAGLYPH_MMFW_INPUT_H

#include "common/array.h"
#include "common/ptr.h"
#include "common/rect.h"
#include "common/str.h"
#include "graphics/managed_surface.h"

#include "terraglyph/mmfw_anim.h"
#include "terraglyph/mmfw_script.h"

namespace Terraglyph {

class TerraglyphEngine;

/**
 * Decode a picture field from the open pictures archives, and say whether it
 * blends (its alpha flag). Returns what is wrong, or an empty string.
 */
Common::String decodeScenePicture(const TerraglyphEngine &engine, MmfwScripts::Resource r,
                                  Common::SharedPtr<Graphics::ManagedSurface> &out, bool &blend);

/**
 * The game's cursors, from the application's CursorSet, theGameCursors in
 * Jinx (WP-152). Each frame is decoded from the pictures archives, 32-bit
 * with its alpha. See docs/formats/mmfw-scripts.md in the TerraGlyph
 * repository.
 */
class MmfwCursors {
public:
	struct Cursor {
		uint32 id;
		int object;
		Common::String name;
		int16 hotX, hotY;
		uint32 frameTime; // between frames, in ms (Inferred); 0 for a still cursor
		Common::Array<MmfwScripts::Resource> pictures; // every record
		Common::Array<Common::SharedPtr<Graphics::ManagedSurface> > frames; // the first only, for a still cursor

		bool isAnimated() const { return id >= MmfwScripts::kFirstAnimatedCursor; }
	};

	/**
	 * Read the application's cursors and decode their frames, logging each
	 * at resource level 3 as tools/Get-MmfwScript.ps1 writes it. A cursor
	 * that fails is left out, after a warning naming it. Returns how many
	 * failed, or the set's size if there is no set.
	 */
	uint load(const MmfwScripts &scripts, const TerraglyphEngine &engine);

	uint getCount() const { return _cursors.size(); }
	/** A cursor by its ID, or nullptr */
	const Cursor *find(uint32 id) const;

private:
	Common::Array<Cursor> _cursors;
};

/**
 * A scene of ThreeStateButtons over a background, with the input of the
 * buttons' mouse regions (0x4345B0) (WP-152). It draws and hit-tests only:
 * the engine plays the sounds, sets the cursor and acts on the clicks. Since
 * WP-153 the main menu and the Quit scene share it.
 */
class MmfwButtonScene {
public:
	/** The background's region's cursor (both scenes pass 100 to 0x431890). */
	static const uint32 kBackgroundCursor = 100;

	enum State {
		kAtRest = 0,     // offset 10
		kUnderMouse = 1, // offset 18
		kPressed = 2     // offset 14
	};

	struct Button {
		MmfwScripts::ThreeStateButton record;
		Common::SharedPtr<Graphics::ManagedSurface> pictures[3]; // by state
		bool blend[3]; // the picture has an alpha mask
		uint state;
		bool pressed;
	};

	/** What an input changed. Each is a button's ID, or -1. */
	struct Changes {
		bool redraw;
		int entered;
		int left;
		int clicked;
	};

	virtual ~MmfwButtonScene() {}

	/** The scene as it now looks, 640x480, over black. */
	void compose(Graphics::ManagedSurface &frame) const;

	/** The top button with an opaque pixel at @p p, by index, or -1 (0x425040). */
	int hitTest(const Common::Point &p) const;
	/** An opaque point of button @p index that no button above covers */
	bool findPoint(uint index, Common::Point &p) const;
	/** A point over no button */
	bool findOffPoint(Common::Point &p) const;

	// The region's handlers (0x4346D0, enter 0x4346B0, leave 0x434790).
	Changes mouseMove(const Common::Point &p, bool held);
	Changes mouseDown(const Common::Point &p);
	Changes mouseUp(const Common::Point &p);

	/** The cursor the mouse's place asks for: the button's, else 100 */
	uint32 getCursorId() const;
	uint getButtonCount() const { return _buttons.size(); }
	const Button &getButton(uint index) const { return _buttons[index]; }
	/** The button with ID @p id, by index, or -1 */
	int findButton(uint32 id) const;

	/**
	 * Take no more input on the buttons, as a scene that disables them
	 * (0x4117D0) does: each event changes nothing, and the cursor is the
	 * background's.
	 */
	void lock() { _locked = true; }
	bool isLocked() const { return _locked; }

protected:
	/** A picture drawn by layer among the buttons, after them at the same layer */
	struct Layered {
		int layer;
		Common::Point at;
		const Graphics::ManagedSurface *surface;
		bool blend;
	};

	/**
	 * Decode the background and the buttons of @p buttons. Returns false,
	 * after a warning, if the background or a button's picture at rest can't
	 * be drawn.
	 */
	bool loadButtons(const MmfwScripts &scripts, const TerraglyphEngine &engine, MmfwScripts::Resource background, int buttons,
	                 const char *what);
	/** Any pictures the scene draws besides its buttons */
	virtual void getLayers(Common::Array<Layered> &layers) const {}

	MmfwScripts::Resource _backgroundResource;
	Common::SharedPtr<Graphics::ManagedSurface> _background;
	bool _backgroundBlend = false;
	Common::Array<Button> _buttons; // in drawing order, by layer
	int _hovered = -1;
	bool _locked = false;

private:
	Changes noChanges() const;
	void setState(uint index, uint state, Changes &c);
	void enterLeave(int hit, Changes &c);
};

/**
 * The main menu as Jinx's SceneMainMenu builds it (0x450BB0), scene 8
 * (WP-152).
 */
class MmfwMainMenu : public MmfwButtonScene {
public:
	/**
	 * Read the application's main menu and decode its pictures. Returns
	 * false, after a warning, if a step is missing; else @p summary says
	 * what it holds.
	 */
	bool load(const MmfwScripts &scripts, const TerraglyphEngine &engine, Common::String &summary);

	const MmfwScripts::MainMenuScene &getScene() const { return _scene; }

	/**
	 * The sound SceneMainMenu plays when the mouse enters a button: its
	 * scene's offset 8 for ID 2 and 0xC for ID 3 (0x44E600, 0x44E610).
	 * Returns false for the others.
	 */
	bool getRolloverSound(uint32 id, MmfwScripts::Resource &sound) const;

	/**
	 * Where SceneMainMenu's click handler (0x450AF0) goes for a button's
	 * ID, as "scene <n>, <object> (root 0x<field>)".
	 */
	Common::String describeClick(const MmfwScripts &scripts, uint32 id) const;
	/** The scene number the click handler stores for a button's ID, or -1 (WP-153) */
	int getClickScene(uint32 id) const;

private:
	MmfwScripts::MainMenuScene _scene;
	int _root = -1;
};

/**
 * Jinx's Quit scene, scene 4, as SceneQuit builds it (0x455A60, WP-153):
 * its background, its Yes and No buttons, and Scooby's animation at layer
 * 201. The mouse over a button starts a label, a click locks the buttons
 * and starts the line, and op 10 key 0 at the line's end fires the click's
 * callback: the engine acts on it.
 */
class MmfwQuitScene : public MmfwButtonScene {
public:
	/** The buttons' IDs (0x455920) */
	enum {
		kButtonYes = 0,
		kButtonNo = 1
	};

	// The animation's labels: the constructor's (0x4064C0), the enter and
	// leave callbacks' (0x455E40, 0x455E60, 0x455E80) and the click's.
	static const int16 kLabelAtRest = 2;
	static const int16 kLabelOverNo = 0x91;  // 145
	static const int16 kLabelOverYes = 0x92; // 146
	static const int16 kLabelYes = 0x93;     // 147
	static const int16 kLabelNo = 0x94;      // 148
	/** The animation's layer (0x406250) */
	static const int16 kLayer = 201;
	/** The key the click's callback is registered under (0x406290) */
	static const int32 kLineEndKey = 0;

	/**
	 * Read the application's Quit scene and decode its pictures, and load
	 * its animation at label 2. Returns false, after a warning, if the scene
	 * can't be drawn; an animation that fails is warned of and the scene
	 * opens without it. Else @p summary says what it holds.
	 */
	bool load(const MmfwScripts &scripts, TerraglyphEngine &engine, Common::String &summary);

	/**
	 * Act on an input's changes as SceneQuit's callbacks do. Returns the
	 * label started, or 0 if none.
	 */
	int16 apply(const Changes &c);

	const MmfwScripts::QuitScene &getScene() const { return _scene; }
	MmfwAnimPlayer &getPlayer() { return _player; }
	const MmfwAnimPlayer &getPlayer() const { return _player; }
	/** The button clicked, or -1 */
	int getChoice() const { return _choice; }

protected:
	void getLayers(Common::Array<Layered> &layers) const override;

private:
	MmfwScripts::QuitScene _scene;
	MmfwAnimPlayer _player;
	int _choice = -1;
};
} // End of namespace Terraglyph

#endif // TERRAGLYPH_MMFW_INPUT_H
