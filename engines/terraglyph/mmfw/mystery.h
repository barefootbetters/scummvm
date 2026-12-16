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

#ifndef TERRAGLYPH_MMFW_MYSTERY_H
#define TERRAGLYPH_MMFW_MYSTERY_H

#include "common/array.h"
#include "common/random.h"
#include "common/str.h"

namespace Terraglyph {

class MmfwScripts;
struct MmfwGameState;

/**
 * Jinx's random number generator (0x42B800 seeds it, 0x42B950 draws):
 * Park-Miller, y = 16807 y mod (2^31 - 1) by Schrage's method, behind a
 * 32-entry shuffle table (WP-156). See docs/formats/mmfw-scripts.md in the
 * TerraGlyph repository.
 */
class MmfwGenerator {
public:
	explicit MmfwGenerator(int32 seed);
	/** A number from @p lo to @p hi */
	int32 draw(int32 lo, int32 hi);

private:
	static int32 step(int32 y);

	int32 _y;         // +0x88
	int32 _out;       // +0x84
	int32 _table[32]; // +4 to +0x80
};

/**
 * The seeds Jinx takes from its clock (0x405EB0): here each is drawn from
 * the engine's random source (WP-156 D1), so the self-test's random_seed
 * makes every mystery the same. Each is kept, in order, for the log.
 */
class MmfwSeeds {
public:
	explicit MmfwSeeds(Common::RandomSource &source) : _source(source) {}
	/** A seed from 1 to 2^31 - 2, as a clock's would be */
	int32 next();
	const Common::Array<int32> &getUsed() const { return _used; }

private:
	Common::RandomSource &_source;
	Common::Array<int32> _used;
};

/**
 * Jinx's deck (0x42BA60 makes it, 0x42BAB0 draws): the numbers 0 to n - 1,
 * filled (0x42BB80) and shuffled (0x42BB00) at the first draw and again
 * once every card is drawn. Only the first fill sets 0 to n - 1; a later
 * shuffle starts from the last order. Each shuffle seeds a new generator,
 * swaps each card with one drawn from 0 to n - 1, and never starts with the
 * card drawn last.
 */
class MmfwDeck {
public:
	MmfwDeck(uint size, MmfwSeeds &seeds) : _size(size), _seeds(seeds) {}
	/** The next card, or -1 from a deck of none (where the game reads past its end) */
	int32 draw();

private:
	uint _size;
	MmfwSeeds &_seeds;
	Common::Array<int32> _cards;
	uint _next = 0;
	int32 _last = -1;
	bool _started = false;
};

/** A clue as the mystery reads it: its ID, suspect and level rule */
struct MmfwClue {
	int object;
	int32 id;
	int32 suspect;
	int32 rule;
};

/**
 * The new mystery Jinx draws when a level is chosen (0x4013E0, WP-156): the
 * suspects left out, slot 15's suspect, the culprit, and five clues, one or
 * two of them red herrings, into the player's game state.
 */
class MmfwMystery {
public:
	enum {
		kLevels = 3,
		kSuspects = 5,
		kFinalSuspect = 5, // a clue's suspect 5: the final clue
		kClues = 5,
		kSlotLevel = 3,
		kSlotCulprit = 7,
		kSlotFirstClue = 9,
		kSlotFirstLeftOut = 16
	};
	/** The game state's flags for what the player has found (0x45D520, WP-160) */
	enum {
		kCluesFound = 6,       // the five clues, then the final one: slots 9 to 14
		kFlagNewClue = 66,     // a clue found since Suspects and Clues was last open
		kFlagFirstClue = 67,   // to 72, one a clue
		kFlagFinalClue = 72,
		kFlagFirstSuspect = 73 // to 77, one a suspect met
	};
	static const char *const kLevelNames[kLevels];
	static const char *const kSuspectNames[kSuspects];
	/** The names the culprit setting takes, by suspect: the table at 0x4A2128 (D2) */
	static const char *const kCulpritKeys[kSuspects];

	/** Whether a clue with @p rule may be dealt at @p level: 0 any, 1 Spooky only, else any but Spooky */
	static bool isAllowed(int32 rule, int level);

	/**
	 * The clues of the application's ClueList (+0xC8), in its order. One that
	 * isn't a ClueInformation is warned of, naming it, and left out.
	 * @p summary says how many were read.
	 */
	static Common::Array<MmfwClue> loadClues(const MmfwScripts &scripts, Common::String &summary);

	struct Result {
		int level = -1;
		int culprit = -1;
		bool culpritSet = false; // by the culprit setting, not drawn
		int herrings[2] = { -1, -1 };
		int32 finalClue = -1;
		Common::Array<int32> seeds;
		Common::String fault; // a deck with no cards: the game reads past it
	};

	/**
	 * Draw a mystery at @p level, as 0x4013E0 does, into @p slots, a game
	 * state's 26. @p culpritKey is the culprit setting, or empty.
	 */
	static Result draw(const Common::Array<MmfwClue> &clues, int level, const Common::String &culpritKey, MmfwSeeds &seeds, uint32 *slots);

	/**
	 * Give the next clue, as op 11 does (0x438230, then 0x401A60): the first
	 * of flags 67 to 72 that is clear is set, then flag 66. Returns the flag
	 * set, or -1 if all six were, when only flag 66 is.
	 */
	static int giveNextClue(MmfwGameState &state);

	/** The line tools/Get-MmfwScript.ps1 -Mystery gives for it */
	static Common::String describe(const Result &result, const uint32 *slots);
};

} // End of namespace Terraglyph

#endif // TERRAGLYPH_MMFW_MYSTERY_H
