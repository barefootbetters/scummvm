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

#ifndef TERRAGLYPH_MMFW_ROOM_H
#define TERRAGLYPH_MMFW_ROOM_H

#include "audio/mixer.h"
#include "common/array.h"
#include "common/ptr.h"
#include "common/rect.h"
#include "common/str.h"
#include "graphics/managed_surface.h"

#include "terraglyph/mmfw_anim.h"
#include "terraglyph/mmfw_script.h"
#include "terraglyph/mmfw_sequence.h"

namespace Terraglyph {

class TerraglyphEngine;
struct MmfwGameState;

/**
 * The mouth an avatar shows at a lip-sync tick (LipsThread, 0x441C70,
 * WP-157): the level, the sound's byte at @p place / 40 as a signed char or
 * 0 past its end (0x4116D0); the first mouth whose threshold is above it,
 * compared unsigned, else the last; held within one of @p previous.
 */
int pickMouth(const Common::Array<byte> &lip, uint32 place, const Common::Array<byte> &thresholds, int previous);

/**
 * An avatar's mouths over a whole line, one digit a tick from 0 ms while
 * the sound plays, as tools/Get-MmfwScript.ps1 -Mouths prints them.
 */
Common::String describeMouths(const Common::Array<byte> &lip, uint32 lengthMs, const Common::Array<byte> &thresholds, uint32 tick);

/**
 * Check every object of the rooms' 17 types and log each at resource level
 * 3 as tools/Get-MmfwScript.ps1's rooms CSV gives it: "<n> records, md5
 * <md5>", the MD5 of its records as the probe's -Name prints them. Only in
 * an archive whose application is Jinx's or Activity Challenge's (WP-157).
 * Returns how many failed.
 */
uint checkRoomObjects(const MmfwScripts &scripts, const TerraglyphEngine &engine);

/** Whether @p type is one of the rooms' 17 types */
bool isRoomType(const Common::String &type);
/** A record of a room type as the probe's -Name prints it, or "FAIL: " and what is wrong */
Common::String describeRoomRecord(const MmfwScripts &scripts, const TerraglyphEngine &engine, uint index, uint record);

/**
 * A room, a CommonInteractionScene (0x4353C0), as scene 12, the Game
 * Center, builds it (WP-157): the background, the music, the gang at rest,
 * the still pictures and animations, the clickables and exits as regions,
 * the arrival (0x437230), and the sequence player. Its clicks are a later
 * packet's (D2): a click is logged naming what it would run.
 */
class MmfwRoom : public MmfwSequenceHost {
public:
	/** MummyApplication: offset 0 is the Game Center, scene 12 (0x402939) */
	static const uint kApplicationGameCenter = 0;
	/** The background's region's cursor, as the other scenes' (0x431890) */
	static const uint32 kBackgroundCursor = 100;
	/** The label an avatar talks at (0x440575) */
	static const int16 kTalkLabel = 6;

	struct Avatar {
		int object = -1;
		int32 id = 0;
		Common::String name;
		Common::Point origin;
		int16 layer = 0;
		int16 restLabel = 0;
		int mouthSprite = 0;
		uint32 tick = 80;
		Common::Array<byte> thresholds;
		Common::Array<Common::SharedPtr<Graphics::ManagedSurface> > mouths;
		Common::Array<bool> mouthBlend;
		Common::SharedPtr<MmfwAnimPlayer> player;
		Common::Array<int32> dialog; // its Dialog's second values that aren't -1

		// The line it says, if any
		bool talking = false;
		MmfwScripts::Resource line = { 0xFFFFFFFF };
		Audio::SoundHandle voice;
		Common::Array<byte> lip;
		uint32 lengthMs = 0;
		uint32 startedAt = 0;
		uint32 ticks = 0; // ticks run
		int mouth = 0;
		Common::String mouthsShown;
	};

	struct Region {
		enum Kind { kAvatar, kClickable, kExit } kind;
		int index;           // into the avatars, clickables or exits
		Common::Rect rect;
		int layer;
		uint32 cursor;
	};

	MmfwRoom(TerraglyphEngine &engine, MmfwGameState &state);
	~MmfwRoom() override;

	/**
	 * Build the room from @p room, a CommonInteractionScene, as scene
	 * @p scene. Writes the scene to slot 2. A record that fails is warned of,
	 * naming it, and left out. Returns false, after a warning, only if the
	 * room can't be drawn at all.
	 */
	bool load(const MmfwScripts &scripts, int room, int scene, Common::String &summary);
	/** Log sounds and lines instead of playing them; a line lasts its length on the clock given to update() */
	void setSilent(bool silent) { _silent = silent; }

	/**
	 * The arrival (0x437230) after scene @p previous: the first arrival,
	 * the logic pool's or the entrance set's sequence, then the startup
	 * pool's, silently. Returns what it chose, as the log gives it.
	 */
	Common::String arrive(int previous, uint32 now);
	/** Start sequence @p id from the room's sets; false if they lack it */
	bool playSequence(int32 id, uint32 now);
	/** Start Sequence object @p object */
	bool playSequenceObject(int object, uint32 now);

	/** Run what is due at @p now. Returns true if the picture changed. */
	bool update(uint32 now);
	/** The room closes (0x436D60): its mark set, the sounds stopped */
	void close();

	void compose(Graphics::ManagedSurface &frame) const;
	/** The region under @p p, topmost first, or -1 */
	int hitTest(const Common::Point &p) const;
	/** What a click at @p p would run (D2), as the log gives it */
	Common::String describeClick(const Common::Point &p) const;
	uint32 getCursorAt(const Common::Point &p) const;
	/** A point inside region @p index, or false */
	bool findPoint(uint index, Common::Point &p) const;

	/** What arrive() chose: the first arrival, or not */
	bool wasFirstArrival() const { return _firstArrival; }
	/** Its sequence ID, or -1 for none */
	int32 getArrivalSequence() const { return _arrivalSequence; }
	/** The entrance's pick: 0 the first time, 1 again, 2 not listed; -1 if none was picked */
	int getEntranceMode() const { return _entranceMode; }
	/** Which of the scene's entrances it picked, or -1 */
	int getEntrancePick() const { return _entrancePick; }

	const MmfwSequencePlayer &getSequence() const { return _sequence; }
	MmfwSequencePlayer &getSequence() { return _sequence; }
	bool isBusy() const { return _sequence.isRunning() || _fullScreen; }
	uint getAvatarCount() const { return _avatars.size(); }
	const Avatar &getAvatar(uint index) const { return *_avatars[index]; }
	int findAvatar(int32 id) const;
	const Common::Array<Region> &getRegions() const { return _regions; }
	int getScene() const { return _scene; }
	int getObject() const { return _room; }
	const Common::String &getName() const { return _name; }
	MmfwScripts::Resource getMusic() const { return _music; }
	/** The films op 4 skipped (D1), as the log names them */
	const Common::Array<Common::String> &getFilmsSkipped() const { return _filmsSkipped; }
	/** A line that ended: its mouths by the rule, as the probe's -Mouths prints them, and the ones the room showed */
	struct SaidLine {
		Common::String probe;
		Common::String shown;
	};
	/** The lines that ended since the last call, in order */
	Common::Array<SaidLine> takeSaidLines();

	// MmfwSequenceHost
	bool say(int32 avatar, MmfwScripts::Resource sound, uint32 now) override;
	void playLabel(int32 avatar, int32 label, uint32 now) override;
	void playFilm(MmfwScripts::Resource film) override;
	bool playAnimation(int object, uint32 now) override;
	bool isAnimationPlaying() const override { return _fullScreen; }
	void setMusic(bool on) override;
	MmfwGameState &getGameState() override { return _state; }

private:
	struct Still {
		int layer;
		Common::Point at;
		Common::SharedPtr<Graphics::ManagedSurface> surface;
		bool blend;
	};
	struct Placed {
		int32 id;
		Common::String name;
		Common::SharedPtr<MmfwAnimPlayer> player;
	};
	struct Exit {
		int32 scene;
		Common::Rect rect;
		int layer;
		uint32 cursor;
	};

	int32 findTagged(uint16 tag) const;
	int findSequence(int32 id) const;
	void lineEnded(Avatar &a, uint32 now);
	void tickMouth(Avatar &a, uint32 place);
	void buildRegions();
	Common::String chooseEntrance(int previous, int32 &sequence);
	bool spritesBounds(const MmfwAnimPlayer &player, const Common::Point &origin, Common::Rect &out) const;

	TerraglyphEngine &_engine;
	MmfwGameState &_state;
	const MmfwScripts *_scripts = nullptr;
	int _room = -1;
	int _scene = 0;
	Common::String _name;
	bool _silent = false;
	Common::Array<MmfwTagged> _records;
	Common::SharedPtr<Graphics::ManagedSurface> _background;
	bool _backgroundBlend = false;
	MmfwScripts::Resource _music = { 0xFFFFFFFF };
	Common::Array<Common::SharedPtr<Avatar> > _avatars;
	Common::Array<Still> _stills;
	Common::Array<Placed> _animations; // AnimationObjects
	Common::Array<Placed> _clickables;
	Common::Array<Exit> _exits;
	Common::Array<Region> _regions;
	MmfwSequencePlayer _sequence;
	Common::SharedPtr<MmfwAnimPlayer> _fullScreenPlayer;
	bool _fullScreen = false;
	Common::Array<Common::String> _filmsSkipped;
	Common::Array<SaidLine> _said;
	bool _closed = false;
	bool _firstArrival = false;
	int32 _arrivalSequence = -1;
	int _entranceMode = -1;
	int _entrancePick = -1;
};

} // End of namespace Terraglyph

#endif // TERRAGLYPH_MMFW_ROOM_H
