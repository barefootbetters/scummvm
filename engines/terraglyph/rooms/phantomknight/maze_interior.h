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

#ifndef TERRAGLYPH_ROOMS_PHANTOMKNIGHT_MAZE_INTERIOR_H
#define TERRAGLYPH_ROOMS_PHANTOMKNIGHT_MAZE_INTERIOR_H

#include "common/str.h"

#include "terraglyph/graphics/room.h"
#include "terraglyph/rooms/class.h"
#include "terraglyph/rooms/phantomknight/doors.h" // JesterControl

namespace Terraglyph {

/**
 * Phantom's maze interior (WP-075), the three rooms reached from the hedge
 * maze (WP-074): the centre, the fountain close-up off it, and the well.
 * The addresses are Phantom's; Showdown has none of these rooms.
 */

/**
 * ROOM_P23_Maze_Center (class 0x42A090, vtable 0x45F344): the hub at the heart
 * of the maze. A water sprite babbles (SFX_P23_MAZE_CENTER_WATER at volume 90);
 * the way to the fountain close-up (OBJ_P23_TO_P44) is open until the tokens are
 * grabbed, then it closes; the rusty shears lie here to take, and two hotspots
 * cycle their lines. Entering from the garden or from below the balcony sets the
 * flag the hedge maze reads to pick its start cell (game+0x289), and the room
 * saves its entrance list (the "Entrances" key). Music "1", no opening.
 */
class MazeCenterRoom : public RoomClass {
public:
	explicit MazeCenterRoom(TerraglyphEngine &engine) : RoomClass(engine) {}

	void enter(const Common::String &from) override;                                 // 0x42A580
	void roomLeft() override;                                                         // 0x42A5F0
	void tick() override;                                                             // 0x42A410
	void event(const Common::String &object, bool success) override;                 // 0x42A110
	void reset() override;                                                            // 0x42A0F0
	void claimPlacement(const Common::String &object, Room::Claim &claim) override;   // 0x42A280
	void saveKeys(Common::INIFile &profile) override;                                 // 0x42A200
	void loadKeys(const Common::INIFile &profile) override;                           // 0x42A240
	void prepare() override;                                                          // 0x42A1A0 (+0x30)
	bool leaveBy(const Common::String &exitObject) override;                          // 0x42A640 (+0x24)
	// Input held and the cursor hidden every tick the shears' take is pending
	// (0x42A410).
	bool isBusy() const override { return _takingShears; }
	bool hidesCursor() const override { return _takingShears; }

	static const char *kWaterSfx;       // SFX_P23_MAZE_CENTER_WATER (no dot)
	enum { kWaterVolume = 90 };         // 0x5a
	static const char *kTakeShears;     // Maze_Center.Shaggy_Takes_Shears
	static const char *kShearsScene;    // Center_of_Maze.250B_
	static const char *kHotspot4Lines[2]; // Center_of_Maze.250X_, .250X1_
	static const char *kOpenings[2];      // Center_of_Maze.250_, .250C_ (the opening, by Entrances)

	// An exit to one of these goes into the hedge maze instead, setting its
	// start flag (game+0x289, named MazeCenterFromGarden): toward the garden
	// 1, toward below the balcony 0; -1 for any other, which leaves the exit
	// as it is (0x42A640).
	static int exitFlagFor(const Common::String &destination);

	// For the check.
	int getEntrances() const { return _entrances; }
	int getShears() const { return _shears; }
	bool isTakingShears() const { return _takingShears; }
	bool isTaking() const { return _tookShears; }

private:
	int findSprite(const Common::String &object) const;

	bool _takingShears = false; // +0xc0: the rusty shears are being taken
	bool _tookShears = false;   // +0xc1: Shaggy has reached them
	int _hotspot4 = 0;          // +0xb8: the HOTSPOT4 line cycle
	int _entrances = 0;         // +0xBC, saved Entrances: which opening is next (0: 250_, 1: 250C_)
	int _water = -1;
	int _shears = -1;           // +0xC4: the rusty shears, a requires object
};

/**
 * ROOM_P44_Fountain_Closeup (class 0x429740, vtable 0x45F304): the close-up off
 * the centre, where a piranha guards the tokens. The piranha (a requires object
 * wanting the burger) swims, its idle played once and again with its swim; a
 * plain click on it or the tokens plays the next of three lines and makes it
 * lunge once its idle ends. Fed the burger (input held) it starts eating; then
 * it is hidden while Shaggy grabs the tokens, which go into the toolbar; it
 * finishes eating and the gang goes back to the centre with Fountain.250F_.
 * Music "1", opening Fountain.250D_.
 */
class FountainCloseupRoom : public RoomClass {
public:
	explicit FountainCloseupRoom(TerraglyphEngine &engine) : RoomClass(engine) {}
	/** A close-up: the player's Hotspot Magnet mode carries in (H10). */
	bool keepsMode() const override { return true; }

	void enter(const Common::String &from) override;                                 // 0x4297D0
	void roomLeft() override;                                                         // 0x42A040
	void tick() override;                                                             // 0x429800
	void event(const Common::String &object, bool success) override;                 // 0x429B50
	void reset() override;                                                            // 0x4297A0
	void claimPlacement(const Common::String &object, Room::Claim &claim) override;   // 0x429CC0
	// Input held and the cursor hidden from the burger fed to the way back (+0xCA).
	bool isBusy() const override { return _fed; }
	bool hidesCursor() const override { return _fed; }

	// The state a check reads.
	int getPiranha() const { return _piranha; }
	int getGrab() const { return _grab; }
	int getTokens() const { return _tokens; }
	bool isLungePending() const { return _lunge; }
	bool isGrabbing() const { return _grabbing; }
	bool isFed() const { return _fed; }
	int getClickCycle() const { return _clickCycle; }

	static const char *kOpening;        // Fountain.250D_ (also the first click line)
	static const char *kClickLines[3];  // Fountain.250D_, .250D1_, .250D2_
	static const char *kExitLine;       // Fountain.250F_ (the return exit's scene)
	static const char *kWater;          // FOUNTAIN_CLOSEUP.WATER
	static const char *kSwimLoop;       // Fountain_Closeup.Fountain_Closeup.Piranha_Swims (the exe's doubled prefix)
	static const char *kGrabTokens;     // Fountain_Closeup.Shaggy_Takes_Tokens
	static const char *kLunge;          // Fountain_Closeup.Piranha_Lunge_Attack
	static const char *kEats;           // Fountain_Closeup.Piranha_Eats
	static const char *kPiranhaIdle;    // ANIM_PIRANHAIDLE
	static const char *kPiranhaFull;    // ANIM_PIRANHAFULL (when the burger is held)
	static const char *kEatStart;       // ANIM_PIRANHALUNGE_EAT_START
	static const char *kEatFinish;      // ANIM_PIRANHALUNGE_EAT_FINISH
	static const char *kLungeAttack;    // ANIM_PIRANHALUNGE_ATTACK
	static const char *kCenter;         // ROOM_P23_Maze_Center, the way back

private:
	int findSprite(const Common::String &object) const;

	int _piranha = -1;    // +0xb8: the piranha, a requires object
	int _tokens = -1;     // +0xbc: the tokens, until taken
	int _grab = -1;       // +0xc0: Shaggy grabbing the tokens, hidden until then
	int _clickCycle = 0;  // +0xc4: the click line cycle
	bool _lunge = true;   // +0xc8: a lunge when the idle next ends (set by reset and by a click)
	bool _grabbing = false; // +0xc9: Shaggy's grab under way; leaving then still gives the tokens
	bool _fed = false;    // +0xca: the burger fed, input held until the way back
};

/**
 * ROOM_P22_Well_In_Maze (class 0x42C740, vtable 0x45F404): the well in the maze,
 * which links back to the royal gallery. The yellow ball (the Jester's) found
 * here plays movie 66, or 4 once the blue ball is found, and is marked found;
 * the Jester is placed only once it is found, to take it. The rope lets the gang
 * climb (OBJ_P22_WELL / OBJ_P22_WELL_ROPE / OBJ_P22_TO_P21, gated by the used
 * rope); a plain click on the well cycles three lines. Entering sets
 * WellVisited; a pending return enters the well again through movie 57 (54 were
 * it the gallery), unless the full bottle has been used. Music "1", no opening.
 */
class WellInMazeRoom : public RoomClass {
public:
	explicit WellInMazeRoom(TerraglyphEngine &engine) : RoomClass(engine) {}

	void enter(const Common::String &from) override;                                 // 0x42C810
	void tick() override;                                                            // 0x42C7F0
	void event(const Common::String &object, bool success) override;                 // 0x42C8E0
	void reset() override;                                                           // 0x42C7D0
	void claimPlacement(const Common::String &object, Room::Claim &claim) override;  // 0x42CA20
	bool click(int sprite) override { _jester.click(sprite); return false; }
	/** Hotspot Magnet: the Jester, with the arrow (WP-107's audit). */
	void addNavTargets(Common::Array<NavTarget> &targets) override;
	bool isNavTargetValid(int index) const override;
	int navTargetAt(const Common::Point &p) const override;
	bool isBusy() const override { return _jester.isHolding(); }

	JesterControl &getJester() { return _jester; }
	bool isReturnPending() const { return _returnPending; }

	static const char *kClickLines[3];  // Well_in_Maze.290_, Well_In_Maze.330X1_, Well_In_Maze.330X2_
	enum {
		kMovieBallFirst = 66, // 0x42: the yellow ball, BlueBallFound (game+0x25c) clear
		kMovieBallAgain = 4,  // the yellow ball, once the blue ball is found
		kMovieWellRope = 59,  // 0x3b: the rope used on the well
		kMovieReturnGallery = 54, // 0x36: the pending return, were the room loaded the gallery
		kMovieReturnOther = 57    // 0x39: the pending return, the well again
	};
	static const char *kGallery; // ROOM_P07_Royal_Gallery

private:
	int findSprite(const Common::String &object) const;

	JesterControl _jester; // +0xB8: the Jester, as the gallery and the room of doors keep him
	bool _jesterHere = false; // his entry ran this visit (not on a visit that bounces)
	int _clickCycle = 0;   // +0xcc: the well-click line cycle
	bool _returnPending = false; // +0xd0: a return is queued, after the yellow ball's movie
};

/** The maze interior's room class for @p room, or nullptr. */
RoomClass *createMazeInteriorRoom(TerraglyphEngine &engine, const Common::String &room);

} // End of namespace Terraglyph

#endif // TERRAGLYPH_ROOMS_PHANTOMKNIGHT_MAZE_INTERIOR_H
