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

#include "terraglyph/mmfw/anim.h"
#include "terraglyph/mmfw/mystery.h"
#include "terraglyph/mmfw/script.h"
#include "terraglyph/mmfw/text.h"

namespace Terraglyph {

class TerraglyphEngine;
struct MmfwGameState;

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
		bool enabled; // a disabled one isn't drawn and takes no input (0x4117D0, WP-160)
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

	/**
	 * The top button with an opaque pixel at @p p, by index, or -1 (0x425040).
	 * In a scene whose pictures block (WP-163), one of them opaque at @p p
	 * above that button takes the point instead, and it is -1.
	 */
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
	 * be drawn. With @p allowEmpty, a button with no picture at rest is
	 * disabled until setButtonPictures() gives it some.
	 */
	bool loadButtons(const MmfwScripts &scripts, const TerraglyphEngine &engine, MmfwScripts::Resource background, int buttons,
	                 const char *what, bool allowEmpty = false);
	/**
	 * Give the button with ID @p id its three pictures (0x432010), by
	 * state, and enable it. One that can't be drawn is shown at
	 * rest, after a warning naming @p owner. Returns false, after a warning,
	 * if the one at rest can't: the button is then disabled.
	 */
	bool setButtonPictures(const TerraglyphEngine &engine, uint32 id, const MmfwScripts::Resource pictures[3], const Common::String &owner);
	/** Any pictures the scene draws besides its buttons */
	virtual void getLayers(Common::Array<Layered> &layers) const {}
	/**
	 * Enable or disable the button with ID @p id, as 0x4117D0 does one
	 * button: disabled, its region takes no input and its picture is hidden
	 * (0x40A6E0, WP-160). One without pictures stays disabled.
	 */
	void setButtonEnabled(uint32 id, bool enabled);

	MmfwScripts::Resource _backgroundResource;
	Common::SharedPtr<Graphics::ManagedSurface> _background;
	bool _backgroundBlend = false;
	Common::Array<Button> _buttons; // in drawing order, by layer
	int _hovered = -1;
	bool _locked = false;
	/**
	 * Whether getLayers()' pictures take the mouse as the buttons do. The
	 * game's dispatcher (0x40D450) asks the stage's sprites from the top
	 * layer down (0x4103E0); the first opaque one under the mouse answers
	 * (0x424B10), and one with no mouse region, an animation's, answers with
	 * nothing (0x412A40), so no button under it hears the click (WP-163).
	 * Only the Diary sets it; the other scenes keep their own tests.
	 */
	bool _layersBlock = false;
	/**
	 * The least alpha a pixel needs to take the mouse. A sprite's hit test
	 * (0x425040) hits where the pixel's transparency is at most the sprite's
	 * +0x18, which its constructor (0x425210, 0x425270) copies from the
	 * global at 0x4CD15C. That is 0 in the file, but the application's
	 * constructor (0x402480, through 0x43C650) sets it to 0xFE with
	 * 0x4251C0 before any sprite is made: so any pixel not wholly clear
	 * hits, alpha 1 and up (WP-163). The Diary's button 1 has no opaque
	 * pixel and needs it. The other scenes keep 255, as before.
	 */
	uint8 _hitAlpha = 255;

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

/**
 * A knob on a groove, as SliderMolecule (0x433150) makes it from a Slider
 * record (WP-154). The knob is a sprite whose top-left corner runs along the
 * groove, at its left end's y. Its place gives a value in 0-1024, the range
 * every slider of the Sound scene is set to (0x4334A0).
 */
class MmfwSlider {
public:
	static const int kMaxValue = 0x400;

	/**
	 * Read Slider object @p index and decode its knob. Returns what is wrong,
	 * or an empty string: a groove that isn't level and left to right, or a
	 * knob that doesn't decode. The knob starts at the left end.
	 */
	Common::String load(const MmfwScripts &scripts, int index, const TerraglyphEngine &engine);
	bool isLoaded() const { return _knob != nullptr; }
	const MmfwScripts::Slider &getRecord() const { return _record; }
	int getIndex() const { return _index; }

	/** The value of the knob's place (0x4334C0), truncated as __ftol does */
	int getValue() const;
	/** Put the knob at a value's place (0x433520), truncated */
	void setValue(int value);
	/** The knob's top-left corner */
	Common::Point getKnobAt() const { return Common::Point(_x, _record.y0); }
	const Graphics::ManagedSurface &getKnob() const { return *_knob; }
	bool getKnobBlend() const { return _blend; }

	/** Whether @p p is on an opaque pixel of the knob (Inferred: the buttons' hit test) */
	bool hitKnob(const Common::Point &p) const;
	/** An opaque point of the knob, nearest its middle row */
	bool findKnobPoint(Common::Point &p) const;

	/** A press on the knob keeps its offset from the mouse (0x4333E0). */
	void press(const Common::Point &p);
	/**
	 * While held, the knob follows the mouse's x plus that offset, held
	 * between the groove's ends, at its left end's y (0x433420). Returns
	 * whether it was held: the move callback then runs.
	 */
	bool drag(const Common::Point &p);
	/** Let go (0x433480). Returns whether it was held: the release callback then runs. */
	bool release();
	bool isHeld() const { return _held; }

private:
	MmfwScripts::Slider _record = {};
	int _index = -1;
	Common::SharedPtr<Graphics::ManagedSurface> _knob;
	bool _blend = false;
	int _x = 0;
	int _offset = 0;
	bool _held = false;
};

/**
 * Jinx's Sound scene, scene 9, as SceneSoundMenu builds it (0x45A840,
 * WP-154): its background, the back vase and three sliders. The music
 * slider's callback runs as its knob moves (0x45ADE0), the dialog's and
 * the effects' when theirs is let go (0x45AE20, 0x45AE70). The vase goes
 * back to scene 8 (0x45A7E0). The engine sets the volumes and plays the
 * samples.
 */
class MmfwSoundScene : public MmfwButtonScene {
public:
	/** The sliders, in the order of the record's fields 0x14, 0x18, 0x1C */
	enum {
		kMusic = 0,
		kDialog = 1,
		kEffects = 2,
		kSliders = 3
	};
	/** The vase's ID; its click goes to scene 8 (0x45A7E0) */
	static const uint32 kButtonBack = 0;
	static const int kBackScene = 8;
	/** The cursor any click shows (0x43CB30) */
	static const uint32 kClickCursor = 151;

	/** What an input did to the sliders, as well as the buttons */
	struct Input {
		Changes buttons;
		int moved;    // the slider whose move callback ran, or -1
		int released; // the slider whose release callback ran, or -1
		int letGo;    // the slider let go, with a callback or not, or -1
		bool redraw;
	};

	/**
	 * The callbacks 0x45A840 gives each slider: a move callback for music
	 * only (0x45ADE0), a release callback for dialog and effects only
	 * (0x45AE20, 0x45AE70); the others are empty (0x40EA10).
	 */
	static bool hasMoveCallback(uint which) { return which == kMusic; }
	static bool hasReleaseCallback(uint which) { return which == kDialog || which == kEffects; }

	/**
	 * Read the application's Sound scene and decode its pictures. Returns
	 * false, after a warning, if the scene can't be drawn. A slider that
	 * fails is warned of, naming it, and left out. Else @p summary says what
	 * it holds.
	 */
	bool load(const MmfwScripts &scripts, const TerraglyphEngine &engine, Common::String &summary);
	const MmfwScripts::SoundScene &getScene() const { return _scene; }

	MmfwSlider &getSlider(uint which) { return _sliders[which]; }
	const MmfwSlider &getSlider(uint which) const { return _sliders[which]; }
	/** The sample a slider's release plays: the scene's 0xC for dialog, 8 for effects (0x4352F0); none for music */
	MmfwScripts::Resource getSample(uint which) const;

	Input mouseMoveAt(const Common::Point &p, bool held);
	Input mouseDownAt(const Common::Point &p);
	Input mouseUpAt(const Common::Point &p);

	/** The cursor the mouse's place asks for: a held or hovered knob's, else the buttons' */
	uint32 getSceneCursorId() const;

	/** The slider whose knob is under @p p, by layer, or -1 */
	int hitSlider(const Common::Point &p) const;

protected:
	void getLayers(Common::Array<Layered> &layers) const override;

private:
	Input fromButtons(const Changes &c) const;

	MmfwScripts::SoundScene _scene;
	MmfwSlider _sliders[kSliders];
	int _overKnob = -1;
};

/**
 * Jinx's Sign In scene, scene 5, as SceneSignIn builds it (0x44E870,
 * WP-155): its background, 42 buttons, the typed name, the player list with
 * its arrows and yellow bar, and the letter map. It keeps the typed name and
 * the list as the game's code does; the engine plays the sounds, runs the
 * idle timer and acts on Play, Quit and Delete.
 */
class MmfwSignInScene : public MmfwButtonScene {
public:
	/** The buttons' IDs (0x44F9D0) */
	enum {
		kButtonPlay = 0,
		kButtonQuit = 1,
		kButtonUp = 2,
		kButtonDown = 3,
		kButtonBackspace = 4,
		kButtonSpace = 5,
		kFirstLetter = 6
	};
	enum {
		/** A space's letter ID, which no button has: button 5 types it (0x44E6E0) */
		kSpace = 0x2A,
		/** The highest ID a button types (0x44F9D0) */
		kLastLetter = 1000,
		/** The most letters a name has: 0x44E6E0 adds a letter only below it */
		kMaxName = 10,
		/** The scene a new player goes to: theLevelScene (0x44EE70) */
		kNewPlayerScene = 3,
		/** Quit's scene (0x44F9D0 case 1) */
		kQuitScene = 4,
		/** A second press on a row within this many ms plays it: Windows' default double-click time, Inferred */
		kDoubleClickTime = 500
	};

	/** What an input did, as well as to the buttons */
	struct Input {
		Changes buttons;
		int rowPressed;  // the row pressed, or -1
		bool twice;      // the second press on it in time: select and play (0x44FC60)
		bool redraw;
	};

	/**
	 * Read the application's Sign In scene and decode its pictures and fonts.
	 * Returns false, after a warning, if the scene can't be drawn. The typed
	 * name or a list row whose font fails is warned of, naming it, and left
	 * out. Else @p summary says what it holds.
	 */
	bool load(const MmfwScripts &scripts, const TerraglyphEngine &engine, Common::String &summary);
	const MmfwScripts::SignInScene &getScene() const { return _scene; }

	/** The players, each a name as letter IDs (application +0x70) */
	void setPlayers(const Common::Array<Common::Array<uint32> > &players);
	uint getPlayerCount() const { return _players.size(); }
	const Common::Array<uint32> &getPlayer(uint index) const { return _players[index]; }
	/** Take a player out of the list and deselect, as Delete does (0x44F120) */
	void removePlayer(uint index);

	/** The typed name (+0x84) */
	const Common::Array<uint32> &getTyped() const { return _typed; }
	/** Whether a button with @p id types (0x44F9D0): a letter, backspace or space */
	static bool isTypingButton(uint32 id) { return (id >= kFirstLetter && id <= kLastLetter) || id == kButtonBackspace || id == kButtonSpace; }
	/**
	 * Edit the typed name as 0x44E6E0 does: a letter is added while there are
	 * fewer than 10, a space (ID 42) not first nor after a space; backspace
	 * takes the last off; button 5 adds a space by the same rule, at any
	 * length. Returns whether the name changed.
	 */
	bool edit(uint32 id);
	/** A typed character's letter ID: lowered (0x46B0D7), then through the map (+0x98) */
	bool mapCharacter(char c, uint32 &id) const;
	/** A name's characters through the map (+0xA8); a letter it lacks is '?' */
	Common::String toCharacters(const Common::Array<uint32> &ids) const;

	/** The list's rows that loaded (+0x18) */
	uint getRowCount() const { return _rows.size(); }
	/** The first player shown (+0x28) */
	int getOffset() const { return _offset; }
	/** The selected row, from the top of the list as shown, or -1 (+0x2C) */
	int getSelectedRow() const { return _selected; }
	/** The selected player, or -1 (0x44F840) */
	int getSelectedPlayer() const;
	/** Deselect (0x44F810) */
	void deselect();
	/** The arrows' cases (0x44F9D0 cases 2 and 3) */
	void scrollUp();
	void scrollDown();
	/** Select a row if a player shows there (0x44FBD0). Returns whether it did. */
	bool selectRow(int row);
	/** The row whose mouse region is under @p p, or -1 */
	int hitRow(const Common::Point &p) const;
	/** The row under the mouse, drawn in its highlight font (Inferred), or -1 */
	int getRowUnderMouse() const { return _rowUnder; }
	/** A point in row @p row's region */
	bool findRowPoint(int row, Common::Point &p) const;
	/** Whether arrow @p id takes input (0x44F860) */
	bool isArrowEnabled(uint32 id) const;

	Input mouseMoveAt(const Common::Point &p, bool held);
	Input mouseDownAt(const Common::Point &p, uint32 time);
	Input mouseUpAt(const Common::Point &p);

	/** The MD5 of the typed name's letters as drawn, or of the list's */
	Common::String hashName() const;
	Common::String hashList() const;

protected:
	void getLayers(Common::Array<Layered> &layers) const override;

private:
	struct Row {
		MmfwScripts::ListRow record;
		int object;   // the row's place in the SelectableTextDisplay
		const MmfwFont *font;
		const MmfwFont *highlight;
		Common::SharedPtr<Graphics::ManagedSurface> bar;
		bool barBlend;
	};

	/** Show each row's player and enable the arrows (0x44F860) */
	void refresh();
	/** A font by object, loaded once; nullptr if it fails, with @p fault saying why */
	const MmfwFont *loadFont(const MmfwScripts &scripts, const TerraglyphEngine &engine, int index, Common::String &fault);
	Input fromButtons(const Changes &c) const;
	void textLayers(const Common::Array<uint32> &ids, const MmfwFont *font, const Common::Point &at, int layer,
	                Common::Array<Layered> &layers) const;
	Common::String hashLayers(const Common::Array<Layered> &layers) const;

	MmfwScripts::SignInScene _scene;
	Common::Array<Common::SharedPtr<MmfwFont> > _fonts;
	MmfwScripts::TextDisplay _name;
	const MmfwFont *_nameFont = nullptr;
	Common::Array<Row> _rows;
	Common::Array<MmfwScripts::LetterMapEntry> _map;
	Common::Array<Common::Array<uint32> > _players;
	Common::Array<uint32> _typed;
	int _offset = 0;
	int _selected = -1;
	int _rowUnder = -1;
	int _lastRowPressed = -1;
	uint32 _lastRowPressAt = 0;
	bool _arrowEnabled[2] = { true, true };
};

/**
 * Jinx's Level scene, scene 3, as SceneLevelChooser builds it (0x44E330,
 * WP-156): its background and three buttons, Spooky, Spookier and
 * Spooktacular, each speaking its name when the mouse enters it (0x44E600,
 * 0x44E610, 0x44E620). A click (0x44E270) sets the level, draws the mystery
 * and saves the player, then goes to scene 12: the engine does those.
 */
class MmfwLevelScene : public MmfwButtonScene {
public:
	/** The buttons' IDs, each the level it sets in slot 3 */
	enum {
		kButtonSpooky = 0,
		kButtonSpookier = 1,
		kButtonSpooktacular = 2,
		kLevels = 3
	};
	/** Where a click goes: the application's +0x78 (0x403F70), the Game Center */
	static const int kNextScene = 12;
	/** The cursor a click shows while the mystery is drawn (0x43CB30) */
	static const uint32 kWaitCursor = 151;

	/**
	 * Read the application's Level scene and decode its pictures. Returns
	 * false, after a warning, if the scene can't be drawn. A voice that isn't
	 * in an open sounds archive is warned of, naming it, and stays silent; a
	 * missing button is warned of. Else @p summary says what it holds.
	 */
	bool load(const MmfwScripts &scripts, const TerraglyphEngine &engine, Common::String &summary);
	const MmfwScripts::LevelScene &getScene() const { return _scene; }

	/** The voice the button with @p id speaks; false if it has none that plays */
	bool getVoice(uint32 id, MmfwScripts::Resource &voice) const;

private:
	MmfwScripts::LevelScene _scene;
	bool _voiceOk[kLevels] = { false, false, false };
};

/**
 * Jinx's Suspects and Clues scene, scene 10, as SceneSuspectsAndClues
 * builds it (0x45D520, WP-160): the suspects met (flags 73 to 77) and the
 * clues found (flags 67 to 72, their IDs in slots 9 to 14) on its board,
 * Shaggy's line on arrival, the new clue's voice after it, the clicks, a
 * clue's text under the mouse and the idle lines. It says what to play and
 * where to go; the engine does it.
 */
class MmfwSuspectsScene : public MmfwButtonScene {
public:
	/** The buttons' IDs: done, the suspects' 1 to 5, the clues' 6 to 11 (0x45D4B0) */
	enum {
		kButtonDone = 0,
		kButtonFirstSuspect = 1,
		kButtonFirstClue = 6
	};
	/** The accusation's scene, theFinaleScene; and done's, from the boat trip, the dig site (0x45D2C0) */
	static const int kFinaleScene = 6;
	static const int kBoatTripScene = 27;
	static const int kDigSiteScene = 31;
	/** The cursor while the arrival line plays (0x43FEC0) */
	static const uint32 kWaitCursor = 151;

	/** What the scene does next */
	struct Action {
		enum Kind {
			kNone,
			kSay,   // play sound on the scene's one player, in place of what it plays
			kLeave, // go to scene
			kAccuse // suspect is accused: the finale, scene 6
		};
		Kind kind = kNone;
		MmfwScripts::Resource sound = { 0xFFFFFFFF };
		int scene = -1;
		int suspect = -1;
		Common::String what; // for the log
	};

	/**
	 * Read the application's Suspects and Clues scene, decode its pictures,
	 * and fill the board from @p state; flag 66 is cleared. @p previous is
	 * the scene before. Returns false, after a warning, if the scene can't be
	 * drawn. A clue or suspect whose picture, text or voice fails is warned
	 * of, naming it, and does without. Else @p summary says what is on the
	 * board.
	 */
	bool load(const MmfwScripts &scripts, const TerraglyphEngine &engine, MmfwGameState &state, int previous, Common::String &summary);
	const MmfwScripts::SuspectsScene &getScene() const { return _scene; }

	/** The arrival at @p now: its line. Clicks do nothing until it ends. */
	Action start(uint32 now);
	/**
	 * What is due at @p now, @p playing saying whether the last sound still
	 * plays: the arrival line's end, with the new clue's click if there is
	 * one; or the next idle line.
	 */
	Action update(uint32 now, bool playing);
	/** A click on the button with ID @p id (0x45D2C0) */
	Action click(uint32 id, uint32 now);

	/** Whether the arrival line plays (WaitForMenuSoundToFinishState, 0x478230) */
	bool isWaiting() const { return _waiting; }
	/** Whether the final clue is in (flag 72) */
	bool isFinal() const { return _final; }
	/** The clue button whose text shows, the one under the mouse, or -1 */
	int getTextButton() const;
	/** The cursor: the wait cursor while the arrival line plays, else the buttons' */
	uint32 getSceneCursorId() const { return _waiting ? (uint32)kWaitCursor : getCursorId(); }
	/** The clue on button @p id by name, or the suspect; "" if it has neither */
	Common::String getOwner(uint32 id) const;

protected:
	void getLayers(Common::Array<Layered> &layers) const override;

private:
	struct Clue {
		Common::String name; // empty: not found
		MmfwScripts::Resource voice = { 0xFFFFFFFF };
		MmfwScripts::Picture text = {};
		Common::SharedPtr<Graphics::ManagedSurface> surface; // its text
		bool blend = false;
	};
	struct Suspect {
		int32 id;
		int32 button;
		Common::String name;
		MmfwScripts::Resource voice;
	};

	Action say(MmfwScripts::Resource sound, const Common::String &what) const;

	MmfwScripts::SuspectsScene _scene;
	Clue _clues[MmfwMystery::kCluesFound];
	Common::Array<Suspect> _suspects;
	Common::Array<MmfwScripts::Resource> _idle;
	uint _nextIdle = 0;
	uint32 _idleFrom = 0;
	int _previous = -1;
	int _newClue = -1; // the button the arrival line's end clicks, or -1
	bool _final = false;
	bool _waiting = false;
};

/**
 * Jinx's Diary, scene 11, as DiaryScene builds it (0x449E70, WP-163): a still
 * picture of the room as last drawn, which is button 0, under the book's
 * page player (0x449C50) on the AnimationInstance, and button 1 along the
 * book's right edge. The first page plays at once; button 1 plays the next,
 * after the last the first again (D1); button 0 and Escape go back to the
 * scene it was opened from (0x449BC0, 0x44A190). It says what to do; the
 * engine does it.
 */
class MmfwDiaryScene : public MmfwButtonScene {
public:
	/** MummyApplication: offset 0xA0 is the Diary, scene 11 (0x403690). */
	static const uint kApplicationDiaryScene = 0xA0;
	/** The buttons' IDs (0x449BC0) */
	enum {
		kButtonRoom = 0,
		kButtonNextPage = 1
	};
	/** The page player's one key: its callback holds the page (0x449E60 -> 0x406530) */
	static const int32 kHoldKey = 0;

	struct Action {
		enum Kind {
			kNone,
			kPage, // label plays, from its start
			kLeave // back to scene, with no entrance
		};
		Kind kind = kNone;
		int16 label = 0;
		uint page = 0; // 1 to the page count
		int scene = -1;
		Common::String what; // for the log
	};

	/**
	 * Read the application's Diary, decode its pictures and load its page
	 * player, with @p room the screen as last drawn and @p previous the scene
	 * it was opened from. Returns false, after a warning naming the object,
	 * if it can't be built. A page whose label its animation hasn't is
	 * warned of, naming it, and left out. Else @p summary says what it shows.
	 */
	bool load(const MmfwScripts &scripts, TerraglyphEngine &engine, const Graphics::ManagedSurface &room, int previous, Common::String &summary);

	/** The first page, as the page player's constructor plays it */
	Action start();
	/** A click on the button with ID @p id (0x449BC0) */
	Action click(uint32 id);
	/** Escape, the game's key code 5 (0x44A190) */
	Action escape();
	/** Run the page player at @p now. Returns true if a frame ran. */
	bool update(uint32 now);
	/** Whether the page holds: its frames run, and its key 0 fired */
	bool isHeld() const { return _held; }

	MmfwAnimPlayer &getPlayer() { return _player; }
	const MmfwAnimPlayer &getPlayer() const { return _player; }
	const Common::Array<int16> &getPages() const { return _pages; }
	/** The page the next click on button 1 plays, 0 to the page count - 1 */
	uint getPlace() const { return _place; }
	/** The page that plays, 1 to the page count, or 0 */
	uint getPage() const { return _page; }

protected:
	void getLayers(Common::Array<Layered> &layers) const override;

private:
	Action play(const char *how);

	MmfwAnimPlayer _player;
	Common::String _name;
	Common::Array<int16> _pages; // the PageSetList's labels
	uint _place = 0;
	uint _page = 0;
	int _previous = -1;
	bool _held = false;
};

/**
 * Log every DiaryScene of @p scripts at resource level 3, as
 * tools/Get-MmfwScript.ps1 writes its diary CSV (WP-163). Returns how many
 * failed.
 */
uint checkDiaryObjects(const MmfwScripts &scripts, const TerraglyphEngine &engine);

/**
 * Log every SuspectsAndCluesScene of @p scripts at resource level 3, as
 * tools/Get-MmfwScript.ps1 writes its suspects CSV (WP-160). Returns how
 * many failed.
 */
uint checkSuspectsObjects(const MmfwScripts &scripts, const TerraglyphEngine &engine);

/**
 * Log every LevelScene, ClueList, ClueInformation, SuspectList and
 * SuspectInformation of @p scripts at resource level 3, as
 * tools/Get-MmfwScript.ps1 writes its level CSV (WP-156). Returns how many
 * failed.
 */
uint checkLevelObjects(const MmfwScripts &scripts, const TerraglyphEngine &engine);

/**
 * Log every SignInScene, Letter, TextDisplay, SelectableTextDisplay and
 * CharacterToLetterMap of @p scripts at resource level 3, as
 * tools/Get-MmfwScript.ps1 writes its sign-in CSV, each letter's picture
 * decoded. Returns how many failed.
 */
uint checkSignInObjects(const MmfwScripts &scripts, const TerraglyphEngine &engine);

/**
 * Log every SoundScene and Slider of @p scripts at resource level 3, as
 * tools/Get-MmfwScript.ps1 writes its sound CSV, each slider's knob
 * decoded. Returns how many failed.
 */
uint checkSoundObjects(const MmfwScripts &scripts, const TerraglyphEngine &engine);

} // End of namespace Terraglyph

#endif // TERRAGLYPH_MMFW_INPUT_H
