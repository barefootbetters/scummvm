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

#ifndef TERRAGLYPH_MMFW_SEQUENCE_H
#define TERRAGLYPH_MMFW_SEQUENCE_H

#include "common/array.h"
#include "common/str.h"

#include "terraglyph/mmfw/script.h"

namespace Terraglyph {

struct MmfwGameState;

/** A tagged record (CommonInteractionScene, Sequence, Avatar, LogicStatement): a u16 tag, a u32 at 2 */
struct MmfwTagged {
	uint16 tag;
	int32 value;
};

/** Read a tagged object's records. Returns false if it has none or its records aren't 10 bytes. */
bool readTagged(const MmfwScripts &scripts, int index, Common::Array<MmfwTagged> &records);

/**
 * A LogicStatement's conditions, as 0x437550 tests them against a context
 * of six values (WP-157). Returns the statement's sequence ID (its tag 14)
 * if every condition holds, else -1. @p mark is the room's mark (tag 13's
 * operand).
 */
int32 evaluateStatement(const Common::Array<MmfwTagged> &statement, const int32 context[6], const MmfwGameState &state, byte mark);

/** What the sequence player asks of the room it plays in */
class MmfwSequenceHost {
public:
	virtual ~MmfwSequenceHost() {}
	/** Op 0: avatar @p avatar says @p sound. Returns false, after a warning, if it can't. */
	virtual bool say(int32 avatar, MmfwScripts::Resource sound, uint32 now) = 0;
	/** Op 2: avatar @p avatar plays @p label, after its rest label */
	virtual void playLabel(int32 avatar, int32 label, uint32 now) = 0;
	/** Whether avatar @p avatar's animation has a frame with @p label; true if the room hasn't the avatar, which playLabel() warns of (WP-169) */
	virtual bool hasAvatarLabel(int32 avatar, int32 label) const = 0;
	/** Op 4: a film in place of the room (WP-161). Returns false, after a warning, if it can't. */
	virtual bool playFilm(MmfwScripts::Resource film, uint32 now) = 0;
	virtual bool isFilmPlaying() const = 0;
	/** Op 5: an Animation full screen. Returns false, after a warning, if it can't. */
	virtual bool playAnimation(int object, uint32 now) = 0;
	virtual bool isAnimationPlaying() const = 0;
	/** Escape (0x4401A0): the film or the animation stopped, and the room back */
	virtual void stopFilm() = 0;
	virtual void stopAnimation() = 0;
	/** Escape, while the sequence waits for the talking: each avatar's line cut off and its label 2 played */
	virtual void cutLines(uint32 now) = 0;
	/** Ops 15 and 16: the room's music on, looping, or off */
	virtual void setMusic(bool on) = 0;
	virtual MmfwGameState &getGameState() = 0;
	/** Op 7 (0x401EC0): @p item into the game state's items. Returns what it did, as the log gives it. */
	virtual Common::String giveItem(int32 item) = 0;
	/** Whether the toolbar's data has @p item (an InventoryData); true if the room has no toolbar (WP-169) */
	virtual bool hasItemData(int32 item) const = 0;
	/** Op 8 (0x4020C0): @p item out of the items, if held (WP-159) */
	virtual Common::String takeItem(int32 item) = 0;
	/** Op 9 (the application's +0x6C): leave the room for scene @p scene (WP-160) */
	virtual void leaveFor(int32 scene) = 0;
	/** Op 10 (0x402270): the toolbar open and its snack box showing (WP-159) */
	virtual Common::String showSnackBox() = 0;
	/** Op 12 (0x402140): flag 4, and the Diary in the toolbar (WP-159) */
	virtual Common::String showDiary() = 0;
	/** Ops 13 and 14 (0x437F30): the still picture, else the animation, with ID @p id shown or hidden. False if the room has neither. */
	virtual bool showObject(int32 id, bool show) = 0;
	/**
	 * Op 6 (0x440740, WP-168): the room's AnimationObject with ID @p id
	 * (0x437D20) sent to @p label (0x4064C0). False if the room has none.
	 */
	virtual bool playObjectLabel(int32 id, int32 label) = 0;
	/**
	 * The room's idle sequences (+0x124, tag 17's, WP-167). Op 17 (0x438320)
	 * adds @p id at the end, false if the room's sets haven't it (added all
	 * the same, as the game does); op 18 (0x438420) takes out the first
	 * equal to it, false if none is; op 19 (0x438490) empties the list.
	 */
	virtual bool addIdleSequence(int32 id) = 0;
	virtual bool removeIdleSequence(int32 id) = 0;
	virtual void clearIdleSequences() = 0;
};

/**
 * A Sequence run as Jinx's player runs it (0x440490, WP-157): its steps
 * until one has to wait. Silent (0x440120's third argument), it skips ops 0,
 * 2, 4, 5, 33 and 34. Ops 7, 13 and 14 run (WP-158); 8, 10 and 12, the
 * items and the toolbar, run (WP-159), and 9 and 11, the scene change and
 * the next clue (WP-160); 17 to 19, the idle sequences (WP-167); 6, an
 * animation object's label (WP-168). Ops 21-28 aren't built: each is warned
 * of, by name, and skipped. Escape runs what is left silently (WP-161).
 */
class MmfwSequencePlayer {
public:
	/** Read object @p index's steps. Returns false, after a warning, if it isn't a Sequence. */
	bool start(const MmfwScripts &scripts, int index, bool silent);

	/** Run steps from where it waits, at @p now, until one waits or the sequence ends */
	void run(MmfwSequenceHost &host, uint32 now);
	/**
	 * Escape (0x4401A0): stop what it waits for, then run the rest silently,
	 * so that its items, clues, flags and scene changes still happen.
	 */
	void skip(MmfwSequenceHost &host, uint32 now);
	/** A line an op 0 started has ended (0x440320) */
	void lineEnded();

	bool isRunning() const { return _object >= 0 && !_done; }
	bool isDone() const { return _done; }
	int getObject() const { return _object; }
	const Common::String &getName() const { return _name; }
	uint getStep() const { return _step; }
	uint getStepCount() const { return _steps.size(); }
	int getTalking() const { return _talking; }
	/** Why it waits: "talking", "delay", "film", "animation", or "" */
	Common::String getWait() const;
	/** The lines the steps logged since the last call, one a step */
	Common::Array<Common::String> takeLog();

	/** An op's name, for the logs and the console */
	static const char *getOpName(uint16 op);

private:
	void log(const Common::String &line);
	int32 valueAfter(uint step, uint16 op) const;

	const MmfwScripts *_scripts = nullptr;
	int _object = -1;
	Common::String _name;
	Common::Array<MmfwTagged> _steps;
	bool _silent = false;
	uint _step = 0;
	int _talking = 0;          // +0x34
	bool _waitTalk = false;    // +0x39
	bool _waitFilm = false;    // +0x3A
	bool _waitAnim = false;    // +0x3B
	uint32 _delayUntil = 0;    // +0x38
	bool _delaying = false;
	bool _done = false;
	Common::Array<Common::String> _log;
};

} // End of namespace Terraglyph

#endif // TERRAGLYPH_MMFW_SEQUENCE_H
