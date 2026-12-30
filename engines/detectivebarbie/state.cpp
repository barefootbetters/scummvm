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
#include "detectivebarbie/state.h"

namespace DetectiveBarbie {

enum {
	kPlaceAnyHut = 15,         ///< Its clues are those of three other places
	kChaseBeach = 12,
	kChaseBoats = 13,
	kChaseGliders = 14,
	kRoomBoathouse = 13,       ///< These two are the rooms' numbers
	kRoomBeach = 18
};

enum {
	kFirstPostcards = 1 << 5 | 7 << 13, ///< The friends, and three for the player's own pictures
	kStudyPostcard = 9
};

/** Where each clue points. These are the story's places, not the rooms' numbers. */
static const byte kCluePlaces[GameState::kClues] = {
	9, 9, 9, 12, 2, 2, 2, 2, 2, 11, 11, 11, 11, 11, 8, 8, 8, 8, 1, 13, 10, 10, 10, 10, 10,
	5, 5, 5, 5, 5, 14, 6, 6, 6, 7, 7, 7, 7, 7, 4, 4, 4, 3, 3, 3, 3, 3, 1, 1, 1
};

int GameState::cluePlace(int clue) {
	return clue >= 0 && clue < kClues ? kCluePlaces[clue] : -1;
}

void GameState::reset(Common::RandomSource &random) {
	for (int i = 0; i < kSpots; i++) {
		clueAt[i] = -1;
		clueFound[i] = false;
	}
	clues.clear();
	suspects.clear();
	tools.clear();
	toolUsed.clear();
	selectedClue = selectedSuspect = selectedTool = 0;
	memset(_uses, 0, sizeof(_uses));
	memset(hints, 0, sizeof(hints));
	memset(pictureHeard, 0, sizeof(pictureHeard));
	addTool(kToolGuideBook);
	memset(talks, 0, sizeof(talks));
	lastSuspect = -1;
	newGame = true;
	scene = 0;
	memset(portraitPieces, 0, sizeof(portraitPieces));
	portraitPieces[0] = 1;
	secretDoor = false;
	beckyTalked = false;
	pianoSolved = false;
	balloon = 0;
	balloonFlown = false;
	postcards = kFirstPostcards;
	wonChase = false;
	chaseLevel = kHardestChase;
	gameRoomStage = 0;
	for (byte &note : pianoTune)
		note = random.getRandomNumber(2);
	for (byte &way : globeCode)
		way = random.getRandomNumber(3);
	gazeboOpen = false;
	closeHedges(random);

	step = 0;
	_hiddenFor = -1;
	culprit = random.getRandomNumber(2);
	memset(places, 0, sizeof(places));
	places[0] = 1;
	places[1] = pickPlace(random, 2, 4, 1);
	places[2] = pickPlace(random, 12, 3, 2);
	places[3] = pickPlace(random, 2, 4, 3);
	places[4] = pickPlace(random, 2, 4, 4);
	places[5] = kPlaceAnyHut;
	places[6] = pickPlace(random, 6, 6, 6);
	places[7] = pickPlace(random, 12, 3, 7);

	// Three of the torn pictures are where the story will send her
	static const struct {
		int step, picture;
	} kPictures[] = { { 1, kToolPicture2 }, { 3, kToolPicture3 }, { 4, kToolPicture4 } };
	static const byte kPictureSpots[4] = { 49, 48, 46, 29 };
	for (const auto &p : kPictures)
		clueAt[kPictureSpots[places[p.step] - 2]] = p.picture;

	// And three tools are each in one of three spots
	static const byte kGearSpots[3] = { 26, 27, 28 };
	static const byte kCrystalSpots[3] = { 14, 17, 42 };
	static const byte kSpokeSpots[3] = { 18, 41, 47 };
	clueAt[kGearSpots[random.getRandomNumber(2)]] = kToolGear;
	clueAt[kCrystalSpots[random.getRandomNumber(2)]] = kToolCrystal;
	clueAt[kSpokeSpots[random.getRandomNumber(2)]] = kToolSpoke;
	clueAt[0] = pickClue(random, places[1]);

	shufflePicture(random);
	liftUpstairs = false;
}

// One of the two in the middle is always closed, and up to three of the others
void GameState::closeHedges(Common::RandomSource &random) {
	static const byte kOthers[4] = { 1, 2, 5, 6 };
	hedges = 1 << (random.getRandomNumber(1) ? 3 : 4);
	for (int n = random.getRandomNumber(3); n > 0; n--) {
		int at = random.getRandomNumber(3);
		while (hedges & (1 << kOthers[at]))
			at = (at + 1) % 4;
		hedges |= 1 << kOthers[at];
	}
}

int GameState::firstTool(int place) {
	static const byte kFirstTool[4] = { kToolKey, kToolDeskKey, kToolLighthouseKey, kToolFlower };
	return kFirstTool[CLIP(place - 2, 0, 3)];
}

void GameState::checkPortrait() {
	if (hasTool(kToolPicture2) || hasTool(kToolPicture3))
		portraitPieces[1] = 1;
	if (portraitPieces[0] == 1 && portraitPieces[1] && portraitPieces[2] && portraitPieces[3])
		portraitPieces[0] = 2;
}

int GameState::portraitPicture() const {
	static const byte kPicture[4] = { 1, 3, 0, 2 };
	return kPicture[CLIP(places[4] - 2, 0, 3)];
}

void GameState::startCase() {
	addTool(firstTool(places[1]));
	addTool(kToolPicture1);
	addPostcard(kStudyPostcard);
	step = 1;
}

// One of a row of places that no earlier step uses
int GameState::pickPlace(Common::RandomSource &random, int first, int count, int before) const {
	int at = random.getRandomNumber(count - 1);
	for (int i = before - 1; i >= 0; i--) {
		if (places[i] == first + at) {
			at = (at + 1) % count;
			i = before;
		}
	}
	return first + at;
}

// One of the clues for a place, among those picked least
int GameState::pickClue(Common::RandomSource &random, int place) {
	if (place == kPlaceAnyHut) {
		static const byte kHuts[3] = { 9, 4, 8 };
		place = kHuts[random.getRandomNumber(2)];
	}
	Common::Array<int> choices;
	for (int clue = 0; clue < kClues; clue++) {
		if (kCluePlaces[clue] == place)
			choices.push_back(clue);
	}
	if (choices.empty())
		return -1;
	const uint start = random.getRandomNumber(choices.size() - 1);
	int best = choices[start];
	for (uint i = 1; i < choices.size(); i++) {
		const int clue = choices[(start + i) % choices.size()];
		if (_uses[clue] < _uses[best])
			best = clue;
	}
	_uses[best]++;
	return best;
}

// Puts a clue for this step in an empty spot
void GameState::moveClue(Common::RandomSource &random, int spot) {
	if (clueFound[spot])
		return;
	if (clueAt[spot] >= 0)
		_uses[clueAt[spot]]--;
	clueAt[spot] = pickClue(random, storyPlace());
}

void GameState::hideClue(Common::RandomSource &random) {
	static const byte kSpotList[] = { 5, 6, 7, 8, 9, 20, 21, 30, 31, 44, 45 };
	static const byte kSpotList2[] = { 20, 21, 30, 31, 44, 45 };
	static const byte kSpotList5[] = { 5, 6, 7, 8, 9, 20, 21, 44, 45 };
	const byte *spots = kSpotList;
	int count = ARRAYSIZE(kSpotList);
	if (storyPlace() == 2) {
		spots = kSpotList2;
		count = ARRAYSIZE(kSpotList2);
	} else if (storyPlace() == 5) {
		spots = kSpotList5;
		count = ARRAYSIZE(kSpotList5);
	} else if (storyPlace() == 4) {
		count = 9;
	}
	const int start = random.getRandomNumber(count - 1);
	for (int i = 0; i < count; i++) {
		int &spot = clueAt[spots[(start + i) % count]];
		if (spot < 0) {
			spot = pickClue(random, storyPlace());
			return;
		}
	}
}

// Takes away clues to earlier steps that weren't found. Some spots keep theirs.
void GameState::clearOldClues() {
	static const byte kKeep[] = {
		10, 11, 12, 14, 17, 18, 22, 23, 26, 27, 28, 29, 33, 34, 35, 36, 37, 38, 39, 40, 41, 42, 43, 46, 47, 48, 49
	};
	if (!step)
		return;
	for (int i = 0; i < kSpots; i++) {
		if (!memchr(kKeep, i, sizeof(kKeep)) && !clueFound[i] && clueAt[i] >= 0 && cluePlace(clueAt[i]) != storyPlace())
			clueAt[i] = -1;
	}
}

// What people say about where to go depends on the coming chase and on where she is
void GameState::setHints(int chase, int from) {
	static const struct {
		int from, chase;
		int8 hint[4];
	} kHintList[] = {
		{ 1, kChaseGliders, { 1, 2, 11, 17 } }, { 1, kChaseBoats, { 1, 3, 15, -1 } }, { 1, kChaseBeach, { 1, 2, 8, -1 } },
		{ 3, kChaseBoats, { 12, 6, 15, -1 } }, { 3, kChaseBeach, { 10, -1, -1, -1 } },
		{ 5, kChaseGliders, { 19, -1, -1, -1 } }, { 5, kChaseBoats, { 18, 9, 6, 15 } }, { 5, kChaseBeach, { 18, 8, -1, -1 } },
		{ 6, kChaseGliders, { 0, 2, 11, 17 } }, { 6, kChaseBoats, { 0, 3, 15, -1 } }, { 6, kChaseBeach, { 0, 2, 8, -1 } },
		{ 15, kChaseGliders, { 4, 20, 11, 17 } }, { 15, kChaseBoats, { 5, 15, -1, -1 } }, { 15, kChaseBeach, { 4, 20, 8, -1 } },
		{ 22, kChaseGliders, { 13, 17, -1, -1 } }, { 22, kChaseBoats, { 14, 6, 15, -1 } },
		{ 23, kChaseGliders, { 16, 7, 11, 17 } }, { 23, kChaseBeach, { 16, 7, 8, -1 } }
	};
	for (const auto &h : kHintList) {
		if (h.from == from && h.chase == chase) {
			memset(hints, 0, sizeof(hints));
			for (int8 hint : h.hint) {
				if (hint >= 0)
					hints[hint] = true;
			}
			return;
		}
	}
}

void GameState::advance(Common::RandomSource &random, int place) {
	switch (step) {
	case 1:
		if (hasTool(kToolPicture2)) {
			step = 2;
			clueAt[2 + random.getRandomNumber(1)] = pickClue(random, places[2]);
			setHints(places[2], 1);
		}
		break;
	case 3:
		if (wonChase && place == kRoomBoathouse) {
			clueAt[32] = pickClue(random, places[3]);
			clueFound[32] = false;
		} else if (wonChase && place == kRoomBeach) {
			const int spot = places[2] == kChaseBeach ? 24 : 25;
			clueAt[spot] = pickClue(random, places[3]);
			clueFound[spot] = false;
		}
		if (hasTool(kToolPicture3)) {
			step = 4;
			scene = MAX<int>(scene, kSceneThief);
		}
		break;
	case 7:
		if (!clues.empty() && cluePlace(clues.back()) == places[7]) {
			memset(hints, 0, sizeof(hints));
			hints[places[7] == kChaseBeach ? 8 : places[7] == kChaseBoats ? 15 : 17] = true;
		}
		break;
	default:
		break;
	}
	clearOldClues();
	if (_hiddenFor == step)
		return;
	_hiddenFor = step;

	static const byte kCluesInStep[kLastStep + 1] = { 2, 2, 0, 1, 1, 1, 4, 0, 0 };
	for (int i = 0; i < kCluesInStep[step]; i++)
		hideClue(random);
	if (step == 6) {
		// A clue to the last chase, in the place this step sends her to
		static const int8 kLastSpots[6][3] = {
			{ 10, 12, 11 }, { 43, 40, 40 }, { 34, 33, 33 }, { 37, 39, 38 }, { 36, 35, 35 }, { 23, 22, 22 }
		};
		static const byte kChoices[6] = { 3, 2, 2, 3, 2, 2 };
		const int clue = pickClue(random, places[7]);
		const int at = places[6] - 6;
		const int spot = kLastSpots[at][random.getRandomNumber(kChoices[at] - 1)];
		clueAt[spot] = clue;
		clueFound[spot] = false;
	}
}

bool GameState::isChaseOn(int room) const {
	const int chase = room == 3 ? kChaseGliders : room == 22 ? kChaseBeach : kChaseBoats;
	return (step == 2 || step == 7) && storyPlace() == chase;
}

// Whoever got away is at one of the other two next, and goes a little slower
void GameState::endChase(Common::RandomSource &random, int room, bool won) {
	wonChase = won;
	if (won) {
		chaseLevel = kHardestChase;
		step++;
		memset(hints, 0, sizeof(hints));
		return;
	}
	if (chaseLevel)
		chaseLevel--;
	const int was = places[step];
	places[step] = kChaseBeach + (was - kChaseBeach + 1 + random.getRandomNumber(1)) % 3;
	setHints(places[step], room);
}

// Some places can't be seen from everywhere, and the same view twice in a row shows nothing new
Common::String GameState::lookOut(Common::RandomSource &random, int room) {
	enum { kFromSpyglass = 24, kFromAttic = 25, kFromBalloon = 26, kUsuallyNothing = 5 };
	const bool first = room == kFromBalloon && !balloonFlown;
	const bool again = room == lastLookout;
	lastLookout = room;
	if (room == kFromBalloon)
		balloonFlown = true;
	if (!first && (step < 5 || again || (step > 5 && random.getRandomNumber(kUsuallyNothing - 1))))
		return Common::String();

	const char *seen = nullptr;
	switch (places[step == 5 ? 6 : step]) {
	case 0:
	case 1:
	case 2:
	case 3:
	case 6:
	case 7:
	case 9:
		seen = room == kFromAttic ? nullptr : "ho"; // They're in the hotel, and so is the attic
		break;
	case 5:
		seen = "ga";
		break;
	case 8:
		seen = room == kFromBalloon ? nullptr : "bh";
		break;
	case 10:
		seen = "gh";
		break;
	case 11:
		seen = "be";
		break;
	default:
		break;
	}
	if (!seen)
		return Common::String();
	if (step == 5)
		step = 6;
	return Common::String::format("hu%s%s", room == kFromBalloon ? "ba" : room == kFromAttic ? "wi" : "sg", seen);
}

// Finding a clue again moves it to the end of the list. The clues to a chase end step 6.
void GameState::addClue(int clue) {
	enum { kBeachKey = 3, kSailboat = 19, kGliderClue = 30 };
	news = true;
	for (uint i = 0; i < clues.size(); i++) {
		if (clues[i] == clue) {
			clues.remove_at(i);
			break;
		}
	}
	clues.push_back(clue);
	selectedClue = clues.size() - 1;
	if (step == 6 && (clue == kBeachKey || clue == kSailboat || clue == kGliderClue))
		step = 7;
}

void GameState::addSuspect(int recording) {
	suspects.push_back(recording);
	selectedSuspect = suspects.size() - 1;
}

void GameState::addTool(int tool) {
	news = true;
	tools.push_back(tool);
	toolUsed.push_back(0);
	selectedTool = tools.size() - 1;
}

bool GameState::hasTool(int tool) const {
	for (byte t : tools) {
		if (t == tool)
			return true;
	}
	return false;
}

bool GameState::give(const Common::String &what, int number) {
	enum { kRecordings = 10 };
	if (number < 0)
		return false;
	if (what == "clue" && number < kClues)
		addClue(number);
	else if (what == "suspect" && number < kRecordings)
		addSuspect(number);
	else if (what == "tool" && number <= kToolPicture4)
		addTool(number);
	else
		return false;
	return true;
}

bool GameState::isToolUsed(int tool) const {
	for (uint i = 0; i < tools.size(); i++) {
		if (tools[i] == tool && toolUsed[i])
			return true;
	}
	return false;
}

void GameState::setToolUsed(int tool) {
	for (uint i = 0; i < tools.size(); i++) {
		if (tools[i] == tool) {
			toolUsed[i] = 1;
			return;
		}
	}
}

bool GameState::isHot(uint index) const {
	for (uint i = index; i < clues.size(); i++) {
		if (cluePlace(clues[i]) != storyPlace())
			return false;
	}
	return index < clues.size();
}

/** The front desk's ten patterns, row by row. */
static const char *const kPictures[10] = {
	"..... ..#.. ..... .#.#. .....",
	"..... ..#.. .#.#. ..#.. .....",
	"#...# ..... ..... ..... #...#",
	"..#.. ..#.. ..#.. ..#.. ..#..",
	"..... .#.#. ..#.. .#.#. .....",
	"..... .###. ..#.. ..#.. .....",
	"..#.. .###. #.#.# ..#.. .....",
	"..... ..#.. .#.#. ##### .....",
	"..#.. .#.#. #...# .#.#. ..#..",
	"..... .###. .#.#. .###. ....."
};

/** Whether a place in a pattern is lit. */
static bool isLit(int picture, int place) {
	return kPictures[picture][place + place / 5] == '#';
}

int GameState::findGap() const {
	for (int i = 0; i < ARRAYSIZE(pictureTiles); i++) {
		if (pictureTiles[i] >= 2)
			return i;
	}
	return ARRAYSIZE(pictureTiles) - 1;
}

bool GameState::isPictureSolved() const {
	for (int i = 0; i < ARRAYSIZE(pictureTiles); i++) {
		if ((pictureTiles[i] == 1) != isLit(pictureNumber, i))
			return false;
	}
	return true;
}

// Into the gap, if it's next to it. There's none until the last tile has been unlocked.
bool GameState::slideTile(int column, int row) {
	const int gap = findGap();
	if (pictureTiles[gap] != 2 || ABS(column - gap % 5) + ABS(row - gap / 5) != 1)
		return false;
	SWAP(pictureTiles[row * 5 + column], pictureTiles[gap]);
	return true;
}

void GameState::shufflePicture(Common::RandomSource &random) {
	enum { kMoves = 20, kMovesAgain = 5, kCells = 25 };
	pictureNumber = random.getRandomNumber(ARRAYSIZE(kPictures) - 1);
	for (int i = 0; i < kCells; i++)
		pictureTiles[i] = isLit(pictureNumber, i);
	int gap = random.getRandomNumber(kCells - 1);
	while (pictureTiles[gap])
		gap = (gap + 1) % kCells;
	pictureTiles[gap] = 2;

	int moves = kMoves;
	do {
		// The gap wanders, first to where it has been least
		int visits[kCells] = {};
		while (moves > 0 || isPictureSolved()) {
			const int row = gap / 5, column = gap % 5;
			int ways[4], count = 0;
			const int around[4] = { row > 0 ? gap - 5 : -1, row < 4 ? gap + 5 : -1, column > 0 ? gap - 1 : -1, column < 4 ? gap + 1 : -1 };
			for (int to : around) {
				if (to < 0 || (count && visits[to] > visits[ways[0]]))
					continue;
				if (count && visits[to] < visits[ways[0]])
					count = 0;
				ways[count++] = to;
			}
			gap = ways[random.getRandomNumber(count - 1)];
			visits[gap]++;
			slideTile(gap % 5, gap / 5);
			if (!isPictureSolved())
				moves--;
		}
		while (gap / 5 < 4) {
			gap += 5;
			slideTile(gap % 5, gap / 5);
		}
		while (gap % 5 < 4) {
			gap++;
			slideTile(gap % 5, gap / 5);
		}
		moves = kMovesAgain;
	} while (isPictureSolved());
	pictureTiles[gap] = 3;
}

static void syncList(Common::Serializer &s, Common::Array<byte> &list) {
	uint16 count = list.size();
	s.syncAsUint16LE(count);
	list.resize(count);
	for (byte &item : list)
		s.syncAsByte(item);
}

void GameState::sync(Common::Serializer &s) {
	for (int i = 0; i < kSpots; i++) {
		s.syncAsSint16LE(clueAt[i]);
		s.syncAsByte(clueFound[i]);
	}
	for (int &uses : _uses)
		s.syncAsUint16LE(uses);
	syncList(s, clues);
	syncList(s, suspects);
	syncList(s, tools);
	syncList(s, toolUsed);
	s.syncAsByte(news);
	s.syncAsUint16LE(selectedClue);
	s.syncAsUint16LE(selectedSuspect);
	s.syncAsUint16LE(selectedTool);
	s.syncAsByte(step);
	s.syncAsSint16LE(_hiddenFor);
	for (int &place : places)
		s.syncAsByte(place);
	s.syncAsByte(culprit);
	for (bool &hint : hints)
		s.syncAsByte(hint);
	for (bool &heard : pictureHeard)
		s.syncAsByte(heard);
	s.syncBytes(pictureTiles, sizeof(pictureTiles));
	s.syncAsByte(pictureNumber);
	s.syncAsByte(liftUpstairs);
	if (s.getVersion() >= 2) {
		for (int &n : talks)
			s.syncAsByte(n);
		s.syncAsSint16LE(lastSuspect);
		s.syncAsByte(newGame);
		s.syncAsByte(scene);
		s.syncBytes(portraitPieces, sizeof(portraitPieces));
		s.syncAsByte(secretDoor);
		s.syncAsByte(beckyTalked);
		s.syncBytes(pianoTune, sizeof(pianoTune));
		s.syncAsByte(pianoSolved);
		s.syncAsByte(balloon);
		s.syncAsByte(hedges);
		s.syncAsByte(wonChase);
		s.syncAsByte(gameRoomStage);
	} else {
		static const byte kFirstPiece[4] = { 1 };
		enum { kOneHedge = 1 << 3 };
		memset(talks, 0, sizeof(talks));
		s.syncAsByte(talks[kProfessor]);
		memcpy(portraitPieces, kFirstPiece, sizeof(portraitPieces));
		memset(pianoTune, 0, sizeof(pianoTune));
		hedges = kOneHedge;
		lastSuspect = -1;
		scene = balloon = gameRoomStage = 0;
		newGame = secretDoor = beckyTalked = pianoSolved = wonChase = false;
	}
	if (s.getVersion() >= 3) {
		s.syncBytes(globeCode, sizeof(globeCode));
		s.syncAsByte(gazeboOpen);
	} else {
		memset(globeCode, 0, sizeof(globeCode));
		gazeboOpen = false;
	}
	if (s.getVersion() >= 4)
		s.syncAsByte(chaseLevel);
	else
		chaseLevel = kHardestChase;
	if (s.getVersion() >= 5) {
		s.syncAsByte(balloonFlown);
		s.syncAsUint16LE(postcards);
	} else {
		balloonFlown = false;
		postcards = kFirstPostcards | (step ? 1 << kStudyPostcard : 0);
	}
	if (s.isLoading()) {
		// A damaged file mustn't point outside the lists
		step = MIN<int>(step, kLastStep);
		chaseLevel = MIN<int>(chaseLevel, kHardestChase);
		pictureNumber = CLIP<int>(pictureNumber, 0, ARRAYSIZE(kPictures) - 1);
		for (byte &way : globeCode)
			way &= 3;
		toolUsed.resize(tools.size());
		selectedClue = MIN<uint>(selectedClue, MAX<uint>(clues.size(), 1) - 1);
		selectedSuspect = MIN<uint>(selectedSuspect, MAX<uint>(suspects.size(), 1) - 1);
		selectedTool = MIN<uint>(selectedTool, MAX<uint>(tools.size(), 1) - 1);
	}
}

} // End of namespace DetectiveBarbie
