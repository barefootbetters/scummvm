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


#include "detectivebarbie/detectivebarbie.h"

namespace DetectiveBarbie {

/** Milliseconds into the case scenes' recordings. */
enum {
	kThrowFirstPiece = 11000,
	kTurnToProfessor = 20000,
	kThrowSecondPiece = 7000,
	kPhotographPortrait = 20500,
	kLookAtProfessor = 22500,
	kLookBack = 55763
};

void DetectiveBarbieEngine::enterLibrary(int entrance) {
	static const EntranceSpot kEntrances[] = {
		{ 114, 482, 164, 29 },    // The landing
		{ 1143, 466, 290, 35 },   // The attic
		{ 1242, 465, 293, 42 },   // The study
		{ 785, 472, 214, 32 }
	};
	const bool loaded = _loadedSpot.set;
	_state.checkPortrait();

	// The story's scenes play when she comes in
	const char *professorFile = "prof.s16", *scene = nullptr;
	bool family = false;
	if (!loaded && _state.step == 1 && _state.scene == 0) {
		_state.scene = kSceneCase;
		scene = "cs1";
	} else if (!loaded && _state.step == 2 && _state.scene == kSceneCase + 1) {
		_state.scene = kScenePortrait;
		scene = "cs2";
		_state.addPostcard(kPostcardPortrait);
	} else if (!loaded && _state.scene == kSceneThief) {
		scene = "cs3";
	}
	switch (_state.scene) {
	case 0:
		professorFile = "prof1.s16";
		family = _state.newGame;
		if (family && !loaded)
			scene = "bd2x764";
		break;
	case kSceneCase:
		professorFile = "prof2.s16";
		break;
	case kScenePortrait:
		professorFile = "prof2.s16";
		family = true;
		break;
	case kSceneThief:
		professorFile = "prof3.s16";
		break;
	default:
		break;
	}
	_sceneSpeech = scene ? Common::String(scene) + ".wpk" : "";
	if (scene) {
		_controlsOff = true;
		_wipeIn = _state.scene != kSceneThief;
		static const struct {
			const char *scene, *file;
			Lips whose;
		} kSceneLips[] = {
			{ "cs1", "cs1p.lip", kLipsTalker }, { "cs1", "cs1b.lip", kLipsBarbie },
			{ "cs2", "cs2p.lip", kLipsTalker }, { "cs2", "cs2b.lip", kLipsBarbie },
			{ "cs2", "cs2y.lip", kLipsBecky }, { "cs2", "cs2k.lip", kLipsKen },
			{ "cs3", "cs3p.lip", kLipsTalker }, { "cs3", "cs3b.lip", kLipsBarbie },
			{ "bd2x764", "bd2x764.lip", kLipsBecky }
		};
		for (const auto &lips : kSceneLips) {
			if (!strcmp(lips.scene, scene))
				_lips[lips.whose].load(lips.file);
		}
	}

	SpriteFile sprites, professor, becky, ken;
	sprites.load("library.s16");
	professor.load(professorFile);
	_room.load("library", 75, 250, 500, 182);
	_room.setCamera(0.55, 600, 450);
	_room.addBox({ 1294, 1400, 250, 700, -20, 240 });
	_room.addBox({ 530, 824, 300, 700, 364, 1000 });
	_room.addBox({ 872, 1244, 300, 700, -50, 75 });
	_room.addBox({ 0, 80, 300, 700, 172, 500 });
	_room.addBox({ 0, 330, 200, 700, 428, 500 });
	_room.addBox({ 1200, 2000, 200, 700, 360, 1000 });
	_room.addBox({ 0, 100000, 0, 100000, 0, 100 });

	spawnBarbie(kEntrances[entrance < ARRAYSIZE(kEntrances) ? entrance : 0]);
	spawn(&DetectiveBarbieEngine::actPointer, _general);
	add(&DetectiveBarbieEngine::actGlassLoop, _general, { 1367, 353, 356, -1, 252, false });
	add(&DetectiveBarbieEngine::actSecretDoor, sprites, { 1313, 389, 220, 12, 215, true });
	for (int i = 0; i < 4; i++)
		add(&DetectiveBarbieEngine::actPortraitPiece, sprites, { 683, 261, 334, 6, 270, true });
	if (_state.scene == kSceneThief)
		addPerson(professor, kPersonProfessor, 1199, 470, 236);
	else
		addPerson(professor, kPersonProfessor, 1013, 468, 236);
	if (family) {
		becky.load("becky1.s16");
		ken.load("ken.s16");
		add(&DetectiveBarbieEngine::actFamily, becky, { 889, 464, 236, 6, 219, false }, 0, 60);
		spawn(&DetectiveBarbieEngine::actBlink, becky, 889, 464, 236, 0);
		spawn(&DetectiveBarbieEngine::actTalkerMouth, becky, 889, 464, 236, 9, kLipsBecky);
		add(&DetectiveBarbieEngine::actFamily, ken, { 671, 483, 236, 3, 221, false }, 1, 50);
		spawn(&DetectiveBarbieEngine::actBlink, ken, 671, 483, 236, 0);
		spawn(&DetectiveBarbieEngine::actTalkerMouth, ken, 671, 483, 236, 127, kLipsKen);
		if (scene && _state.scene == kScenePortrait)
			throwPiece(3, 383, 726, 308, 237, 10);
	}
	if (scene)
		spawn(&DetectiveBarbieEngine::actBarbieMouth, _general);
	for (int spot = 2; spot <= 4; spot++)
		spawnClue(spot);
	if (scene && _state.scene == 0)
		spawn(&DetectiveBarbieEngine::actGiveLaptop, _general, 320, 240, 0, 387);
	spawn(&DetectiveBarbieEngine::actGlassButton, _general);
	spawn(&DetectiveBarbieEngine::actComputerButton, _general);

	_sound.playMusic("bd2mus01.wav");
	roomLoop();
	_sceneSpeech.clear();
	if (_loadedSpot.set || _signInNext)
		return;                    // It's another game's story now
	if (_nextPlace != kPlaceLibrary)
		_state.newGame = false;
	if (_state.scene & 1)
		_state.scene++;
}

// The guide book opens it for good
void DetectiveBarbieEngine::actSecretDoor(Actor &me) {
	static const SolidBox kDoorBox = { 1234, 1300, 250, 700, -20, 420 };
	ACTOR_BEGIN
	me.draw = kInRoom;
	if (!_state.secretDoor) {
		me.order = kFirst;
		_room.addBox(kDoorBox);
		do {
			me.message = kNoMessage;
			ACTOR_WAIT(50);
		} while (me.message != kClickedWithTool || _toolInHand != kToolGuideBook);
		_toolInHand = -1;
		_lines.say(kSayToolWorks);
		_state.setToolUsed(kToolGuideBook);
		_state.secretDoor = true;
		me.order = kByDepth;
		_sound.playEffect("gasfx003.wpk");
		ACTOR_WAIT(500);
		_room.removeBox(kDoorBox);
		_lines.say(kSayOpened, 5);
		kill(other(me, -1));
		do {
			ACTOR_WAIT(50);
		} while (me.step());
	} else {
		kill(other(me, -1));
		while (me.step()) {
		}
	}
	ACTOR_WAIT_FOREVER;
	ACTOR_END
}

// ---- The torn wedding portrait ----

// The first piece becomes the whole portrait once the other three are up
void DetectiveBarbieEngine::actPortraitPiece(Actor &me) {
	enum { kWhole = 0 };
	ACTOR_BEGIN
	me.order = kFirst;
	for (int i = 0; i < me.number; i++)
		me.step();
	while (!_state.portraitPieces[me.number])
		ACTOR_WAIT(30);
	me.draw = kInRoom;
	if (!me.number) {
		while (_state.portraitPieces[0] != 2)
			ACTOR_WAIT(30);
		me.show(kWhole);
		for (int i = 0; i < _state.portraitPicture(); i++)
			me.step();
		for (int i = 1; i <= 3; i++)
			kill(other(me, i));
	}
	ACTOR_WAIT_FOREVER;
	ACTOR_END
}

void DetectiveBarbieEngine::throwPiece(int piece, int frame, int x, int y, int z, int percent) {
	const Actor &barbie = _actors[_barbie];
	Actor &a = add(&DetectiveBarbieEngine::actThrownPiece, _general, { barbie.x, barbie.y - 20, z, frame, 256, false }, piece, x, y, percent);
	a.p[4] = z;
}

// p0 is the piece, p1, p2 and p4 are where it goes, and p3 is how fast
void DetectiveBarbieEngine::actThrownPiece(Actor &me) {
	ACTOR_BEGIN
	me.draw = kInRoom;
	while (me.x != me.p[1] || me.y != me.p[2]) {
		ACTOR_WAIT(30);
		flyTo(me, me.p[1], me.p[2], me.p[4], me.p[3]);
	}
	_state.portraitPieces[me.p[0]] = 1;
	ACTOR_WAIT(70);
	ACTOR_END
}

// ---- The scenes ----

// Becky and Ken. p0 is 1 for Ken, who moves, and p1 is half of the room they take up.
void DetectiveBarbieEngine::actFamily(Actor &me) {
	enum { kKenStill = 3, kKenMove = 6 };
	ACTOR_BEGIN
	me.draw = kInRoom;
	_room.addBox({ me.x - me.p[1], me.x + me.p[1], 200, 700, 180, 236 });
	other(me, 1).p[1] = me.pos;
	for (;;) {
		ACTOR_WAIT(100);
		if (me.p[0] && _state.scene < 2 && chance(100)) {
			me.show(kKenMove);
			while (me.step())
				ACTOR_WAIT(30);
			me.show(kKenStill);
		}
	}
	ACTOR_END
}

// Becky hands her the laptop, and it goes to its corner. p0 is the one that's there already.
void DetectiveBarbieEngine::actGiveLaptop(Actor &me) {
	enum { kLaptop = 255, kLaptopX = 580, kLaptopY = 440 };
	ACTOR_BEGIN
	me.draw = kOnScreen;
	me.p[0] = spawn(&DetectiveBarbieEngine::actStill, _general, kLaptopX, kLaptopY, 1, kLaptop, kOnScreen);
	ACTOR_WAIT(500);
	while (me.x != kLaptopX || me.y != kLaptopY) {
		ACTOR_WAIT(50);
		flyTo(me, kLaptopX, kLaptopY, me.z, 10);
	}
	me.show(kLaptop);
	kill(_actors[me.p[0]]);
	while (_controlsOff) {
		ACTOR_WAIT(100);
		me.step();
	}
	ACTOR_END
}

// She walks to the wall, puts up a piece of the portrait, and turns to the professor.
// p2 is 1 at the wall.
void DetectiveBarbieEngine::actBarbieFirstScene(Actor &me) {
	enum { kAtWall = 797 };
	ACTOR_BEGIN
	while (!_talkStart)
		ACTOR_WAIT(50);
	me.p[2] = 0;
	me.show(walking(kLeft));
	while (_now - _talkStart < (uint32)_sceneLength) {
		if (me.x >= kAtWall) {
			walk(me, me.z < 237 ? -5 : -4, me.z < 237 ? 0 : -1);
			me.step();
			me.x -= 9;
		} else if (!me.p[2]) {
			me.p[2] = 1;
			me.show(standing(kLeft));
			ACTOR_WAIT(50);
			me.show(standing(kAwayLeft));
			while (_now - _talkStart < kThrowFirstPiece)
				ACTOR_WAIT(30);
			throwPiece(1, 381, 740, 237, me.z + 1, 5);
			while (_now - _talkStart < kTurnToProfessor)
				ACTOR_WAIT(30);
			for (me.p[8] = kLeft; me.p[8] > kFrontRight; me.p[8]--) {
				me.show(standing(me.p[8]));
				ACTOR_WAIT(50);
			}
			me.show(standing(kFrontRight));
		}
		ACTOR_WAIT(30);
	}
	me.p[7] = me.p[8] = _walkDir = kFrontRight;
	me.p[2] = 0;
	centerMouse();
	_state.setToolUsed(kToolPicture1);
	_controlsOff = false;
	ACTOR_END
}

// She adds the last piece, photographs the portrait, and hears the professor out.
// p5 and p6 are the view before, and p3 counts frames.
void DetectiveBarbieEngine::actBarbieLastScene(Actor &me) {
	enum { kPhotoAwayLeft = 626, kFlashFrame = 12 };
	ACTOR_BEGIN
	me.p[5] = _room.viewWidth() - 1;
	me.p[6] = _room.viewHeight() - 1;
	me.show(standing(kAwayLeft));
	_room.aim(me.x, me.y, 426, 320, 1);
	ACTOR_WAIT(1);             // The room comes in when the view is there
	_wipeIn = true;
	while (!_talkStart || _now - _talkStart < kThrowSecondPiece)
		ACTOR_WAIT(50);
	throwPiece(2, 385, 637, 309, me.z + 1, 25);
	while (_now - _talkStart < kPhotographPortrait)
		ACTOR_WAIT(50);
	me.show(kPhotoAwayLeft);
	me.p[3] = 1;
	while (me.step()) {
		if (me.p[3] == kFlashFrame) {
			ACTOR_WAIT(1000);
			_flash = 2;
			_sound.playEffect("camera.wav");
		} else if (me.p[3] == kFlashFrame + 1) {
			_state.portraitPieces[0] = 2;
		}
		me.p[3]++;
		ACTOR_WAIT(50);
	}
	while (_now - _talkStart < kLookAtProfessor)
		ACTOR_WAIT(50);
	_room.aim(me.x + 200, me.y, 720, 540, 15);
	for (me.p[8] = kAway; me.p[8] < kFrontRight; me.p[8]++) {
		me.show(standing(me.p[8]));
		ACTOR_WAIT(50);
	}
	me.show(standing(kFrontRight));
	while (_now - _talkStart < kLookBack)
		ACTOR_WAIT(50);
	_room.aim(me.x, me.y, me.p[5], me.p[6], 15);
	ACTOR_WAIT(2000);
	_room.release();
	me.p[7] = kNowhere;
	_controlsOff = false;
	ACTOR_END
}

// Up the stairs in the corner. A person she'd talk to has to wait.
void DetectiveBarbieEngine::actClimbToAttic(Actor &me) {
	ACTOR_BEGIN
	_walkingOut = true;
	me.show(walking(kAwayRight));
	while (me.x < 1132) {
		ACTOR_WAIT(50);
		me.x += 10;
		me.step();
	}
	me.show(walking(kAwayLeft));
	while (me.x > 1152) {
		ACTOR_WAIT(50);
		me.x -= 10;
		me.step();
	}
	me.show(walking(kAway));
	for (me.p[9] = 0; me.p[9] < 20; me.p[9]++) {
		ACTOR_WAIT(50);
		me.step();
		me.y -= 4;
	}
	leaveTo(kPlaceAttic, 1);
	ACTOR_WAIT_FOREVER;
	ACTOR_END
}

} // End of namespace DetectiveBarbie
