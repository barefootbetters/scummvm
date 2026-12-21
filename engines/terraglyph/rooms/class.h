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

#ifndef TERRAGLYPH_ROOMS_CLASS_H
#define TERRAGLYPH_ROOMS_CLASS_H

#include "common/array.h"
#include "common/formats/ini-file.h"
#include "common/rect.h"
#include "common/str.h"

#include "terraglyph/graphics/room.h"
#include "terraglyph/hotspot_magnet/input.h"
#include "terraglyph/rooms/script.h"

namespace Terraglyph {

class TerraglyphEngine;

/**
 * A room's own class. The game's room factory (Showdown 0x42E0E0, game
 * vtable +0x14) builds one object per room name when the game starts, and
 * keeps it: a class's state lasts across visits. Rooms without a class of
 * their own get the base class (vtable 0x45E5FC), which is the engine's
 * default behaviour. A class runs after the base behaviour it extends.
 */
class RoomClass : public RoomHooks, public Room::PlacementHook {
public:
	explicit RoomClass(TerraglyphEngine &engine) : _engine(engine) {}
	/** A class the checks delete stops hearing from the base room. */
	virtual ~RoomClass();

	/** Room vtable +0x0C, after the base entry (0x40B920): @p from is the room left. */
	virtual void enter(const Common::String &from) {}
	/** Room vtable +0x10, after the base leave (0x40BB70): the room is left. */
	virtual void roomLeft() {}
	/** Room vtable +0x04, after the base tick (0x40B490). */
	virtual void tick() {}
	/** A click on @p sprite (-1 for none), before the engine's own handling. Returns true if taken. */
	virtual bool click(int sprite) { return false; }
	/**
	 * The button came up over @p sprite (-1 for none): game +0x20 bit 4, with
	 * the sprite's +0x08, which some rooms' sprites read where most take the
	 * press. Returns true if taken.
	 */
	virtual bool release(int sprite) { return false; }
	/** A key that skips (the original's input slots 4 and 5). Returns true if taken. */
	virtual bool skip() { return false; }
	/** A typed key (ASCII, or a keycode with no character). Returns true if taken. */
	virtual bool key(uint16 ascii, int keycode) { return false; }
	/** Room vtable +0x08: back to how the factory built it, for a new game (0x435780). */
	virtual void reset() {}
	/**
	 * Room vtable +0x1C / +0x20: write or read the class's own keys, after
	 * the game's (0x42F3A0, 0x42F640). Every class is called, built or not.
	 * They go in the room's own section, named for the room (0x4376E0 and
	 * 0x437720 pass the object's name, +0x8), after the base room's
	 * OpeningPlayed and SnacksGiven. A flag read with 0x40C560 is false when
	 * its key is missing.
	 */
	virtual void saveKeys(Common::INIFile &profile) {}
	virtual void loadKeys(const Common::INIFile &profile) {}
	/** Input is held (game +0x24) and the cursor is hidden. */
	virtual bool isBusy() const { return false; }
	/** The cursor is hidden (0x435150 on it) while input stays on: a piece carried. */
	virtual bool hidesCursor() const { return false; }
	/**
	 * The class shows or hides the cursor itself every tick, after the base
	 * tick, so its rule holds over a scene's or the opening's fade (the KST,
	 * 0x419E40). The cursor then follows the mouse while input is held too.
	 */
	virtual bool setsCursor() const { return false; }

	/**
	 * Hotspot Magnet's room-class targets (its plan's 4.3, 4.6; H11, H13):
	 * objects the class takes clicks on that aren't of a kind the provider
	 * lists itself.
	 */
	struct NavTarget {
		/** Where the cursor goes, or (-1, -1) for the provider to search the sprite's (4.5). */
		Common::Point point;
		Common::String label;
		int sprite = -1;  // -1 if the target isn't a sprite
		/** An item's cursor the target also answers, for the check to hold; empty if the arrow only. */
		Common::String cursor;
	};
	/** The class's targets now, in a fixed order; a target's number is its index. */
	virtual void addNavTargets(Common::Array<NavTarget> &targets) {}
	/** Whether target @p index is still one to select and click. */
	virtual bool isNavTargetValid(int index) const { return false; }
	/** The class target under @p p, or -1: 5.5's hover row (H17). */
	virtual int navTargetAt(const Common::Point &p) const { return -1; }
	/**
	 * Hotspot Magnet's mode on entering the room (H10): Magnet, or cursor
	 * mode for the rooms played with the pointer (its plan's 6.8).
	 */
	virtual HotspotMagnet::Mode startMode() const { return HotspotMagnet::kModeMagnet; }
	/** The room keeps the mode the player was in (a close-up, Big Head; H10). */
	virtual bool keepsMode() const { return false; }
	/** OK clicks at the cursor in Magnet mode with no target under it (the corral; H11). */
	virtual bool clicksWithoutTarget() const { return false; }

	/**
	 * For the hooks of a class that answers a click on a character (WP-107's
	 * audit, Jeff's call of 2026-12-02): @p name as a target, its point
	 * searched, with the item's @p cursor it also answers, if any.
	 */
	static void addCharacterTarget(TerraglyphEngine &engine, Common::Array<NavTarget> &targets, const char *name,
	                               const char *cursor = "");
	/** @p name's sprite while it's shown and takes hits, else -1. */
	static int getTargetCharacterSprite(TerraglyphEngine &engine, const char *name);
	/** The index in @p names of the character whose sprite is under @p p, or -1. */
	static int characterAt(TerraglyphEngine &engine, const Common::Point &p, const char *const *names, uint count);

protected:
	TerraglyphEngine &_engine;
};

/**
 * The menus' button (0x436C50): a sprite whose step is its state, 0 at
 * rest, 1 under the mouse, 2 pressed (its vtable +0x08, 0x436D70). Coming
 * under the mouse plays its sound (+0x60), unless that one is the button
 * sound already playing, and calls the room's rollover callback (+0x80);
 * leaving calls it again; a click calls the room's click callback (+0x78).
 * Its hit test is the step polygon if any step has one, else its cels
 * (0x436FC0).
 */
class ButtonRoom : public RoomClass {
public:
	explicit ButtonRoom(TerraglyphEngine &engine) : RoomClass(engine) {}

	void tick() override;
	bool click(int sprite) override;
	/** Each button, visible or not (H13); the visible ones are valid. */
	void addNavTargets(Common::Array<NavTarget> &targets) override;
	bool isNavTargetValid(int index) const override;
	int navTargetAt(const Common::Point &p) const override;
	uint getButtonCount() const { return _buttons.size(); }
	int getButtonSprite(uint button) const { return _buttons[button].sprite; }

protected:
	struct Button {
		int sprite;
		Common::String sound;
		int state;
	};

	/** Make @p sprite a button, its step held at its state. Returns its index. */
	int addButton(int sprite, const Common::String &sound = Common::String());
	/** The button at @p sprite, or -1. */
	int findButton(int sprite) const;
	/** The first sprite showing @p object, or -1. */
	int findSprite(const Common::String &object) const;
	void clearButtons() { _buttons.clear(); }

	virtual void onClick(int button) {}
	virtual void onRollover(int button, bool over) {}

	Common::Array<Button> _buttons;
};

/** The class the factory builds for @p room, or nullptr for the base class. */
RoomClass *createRoomClass(TerraglyphEngine &engine, const Common::String &room);

} // End of namespace Terraglyph

#endif // TERRAGLYPH_ROOMS_CLASS_H
