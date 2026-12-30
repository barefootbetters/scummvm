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
#include "detectivebarbie/screens/chase.h"

namespace DetectiveBarbie {

/**
 * The hang gliders. She has to keep the other one in sight for a minute and a half. They
 * steer with the pointer, a click dives, and gusts and clouds push them about. What's far
 * away is small, so the other glider's size tells how far ahead it is.
 */

enum { kFlightTime = 90000, kEntering = 740, kLeaving = -100 };

/** Animations. The other glider's are the same ones, farther on. */
enum { kAhead = 89, kToRival = 306, kRivalAhead = 770 };
static const int kTurnFromAhead[9] = { 0, 238, 198, 158, 253, 293, 260, 165, 205 };
static const struct {
	int toAhead, back, on;         ///< Counterclockwise and clockwise
} kTurns[9] = {
	{ 0, 0, 0 }, { 245, 315, 308 }, { 217, 327, 350 }, { 177, 369, 388 }, { 272, 407, 426 }, { 300, 445, 452 }, { 280, 433, 414 },
	{ 185, 395, 376 }, { 225, 357, 336 }
};
static const struct {
	int picture, frames;
} kDives[9] = { { 92, 25 }, { 100, 30 }, { 116, 25 }, { 68, 20 }, { 124, 25 }, { 108, 30 }, { 145, 25 }, { 22, 20 }, { 132, 25 } };

/** What each way does every 22 milliseconds. */
static const struct {
	int x, y, along;
} kMoves[9] = { { 0, 0, 2 }, { 0, -4, 0 }, { 4, -2, 0 }, { 6, 0, 1 }, { 4, 4, 2 }, { 0, 6, 3 }, { -4, 4, 2 }, { -6, 0, 1 }, { -4, -2, 0 } };

/** The original waits 20, and then for its next picture. That makes 22 on average. */
enum { kMoveTime = 21, kFrameTime = 33 };

Glider::Glider(DetectiveBarbieEngine &vm, bool practice, int level) : Chase(vm, practice, level, 1), _view(320, 0, 1600, 960) {
	loadPicture("glider.c16", kWidth, kHeight, _picture);
	_sprites.load("glider.s16");
	_pointer.sprites = &_sprites;
	for (Flyer &a : _flyers)
		a.sprites = &_sprites;
}

void Glider::start() {
	_vm._sound.playMusic("bd2mus08.wav");
	if (_practice) {
		_vm._lines.say(kSayGlidersStart, 1);
	} else {
		for (int i = 0; i < 3; i++)
			_vm._lines.say(kSayGlidersStart, i);
	}
	_pointer.z = -100;
	_pointer.alpha = 200;
	_pointer.draw = kOnScreen;

	Flyer &player = _flyers[kPlayer], &rival = _flyers[kRival];
	player.x = 320;
	player.y = 240;
	player.show(kAhead);
	player.draw = rival.draw = kOnScreen;
	rival.z = 100;
	if (_practice) {
		rival.scale = 180;
		rival.wanted = -1;
		rival.frameDue = _vm._random.getRandomNumber(4999);
		rival.x = kEntering;
		rival.way = 3;
	} else {
		rival.x = 270;
		rival.y = 190;
		rival.along = 400;
		rival.scale = (1500 - rival.along) * 256 / 1500;
		rival.show(kRivalAhead);
	}
	for (int i = kFirstBird; i < kFirstCloud; i++)
		_flyers[i].due = _time + 2000 + _vm._random.getRandomNumber(3999);
	for (int i = kFirstCloud; i < kGust; i++) {
		newCloud(_flyers[i]);
		_flyers[i].z = 50 + _vm._random.getRandomNumber(149);
		showCloud(_flyers[i]);
	}
	Flyer &gust = _flyers[kGust];
	gust.x = 10000;
	gust.y = 240;
	gust.show(1284);
	gust.due = _time + 2000;
}

void Glider::measure(Flyer &a) {
	bool mirror;
	const byte *frame = a.frame(mirror);
	if (frame) {
		a.width = READ_LE_UINT16(frame + 4);
		a.height = READ_LE_UINT16(frame + 6);
	}
}

void Glider::tick() {
	_dive |= _clicked;
	movePointer();
	if (isDue(_flyers[kPlayer]))
		movePlayer();
	if (isDue(_flyers[kRival])) {
		if (_practice)
			moveFriend();
		else
			moveRival();
	}
	for (int i = kFirstBird; i < kGust; i++) {
		if (!isDue(_flyers[i]))
			continue;
		if (i < kFirstCloud)
			moveBird(_flyers[i]);
		else
			moveCloud(_flyers[i]);
	}
	if (isDue(_flyers[kGust]))
		moveGust();
}

void Glider::movePointer() {
	static const struct {
		int way, picture;
	} kPointers[3][3] = { { { 8, 18 }, { 1, 2 }, { 2, 4 } }, { { 7, 15 }, { 0, 0 }, { 3, 6 } }, { { 6, 12 }, { 5, 10 }, { 4, 8 } } };
	const auto &pointer = kPointers[_mouseY < 160 ? 0 : _mouseY < 320 ? 1 : 2][_mouseX < 200 ? 0 : _mouseX < 440 ? 1 : 2];
	_way = pointer.way;
	_pointer.show(pointer.picture);
	bool mirror;
	const byte *frame = _pointer.frame(mirror);
	const int w = READ_LE_UINT16(frame + 4) / 2, h = READ_LE_UINT16(frame + 6) / 2;
	_pointer.x = CLIP(_mouseX, w, kScreenWidth - w);
	_pointer.y = CLIP(_mouseY, h, kScreenHeight - h);
}

// One step at a time. Anything but the next way around goes through straight ahead.
void Glider::turn(Flyer &a, int way) {
	const int from = a.way == 1 ? 8 : a.way - 1, to = a.way == 8 ? 1 : a.way + 1;
	int picture;
	if (!a.way) {
		picture = kTurnFromAhead[way];
		a.way = way;
	} else if (way == from) {
		picture = kTurns[a.way].back;
		a.way = from;
	} else if (way == to) {
		picture = kTurns[a.way].on;
		a.way = to;
	} else {
		picture = kTurns[a.way].toAhead;
		a.way = 0;
	}
	a.show(picture + (&a == &_flyers[kRival] ? kToRival : 0));
}

// Returns whether there was another picture
bool Glider::animate(Flyer &a) {
	if (a.frameDue >= _time)
		return false;
	a.frameDue = _time + kFrameTime;
	a.step();
	a.turned = _sprites.next(a.pos) == a.pos;
	return !a.turned;
}

void Glider::fly(Flyer &a) {
	a.x += kMoves[a.way].x;
	a.y += kMoves[a.way].y;
	a.along += kMoves[a.way].along;
}

void Glider::movePlayer() {
	enum { kLiftStep = 3 };
	Flyer &me = _flyers[kPlayer];
	if (_gusted && me.x == _oldX)
		_gusted = false;
	_oldX = me.x;
	if (_lift) {
		me.y -= kLiftStep;
		_lift = _lift <= kLiftStep ? 0 : _lift - kLiftStep;
		_gusted = false;
	}
	if (_push) {
		me.x += _push;
		_lift = 0;
		_way = _push < 0 ? 8 : 2;
		_push = 0;
		if (!_gusted)
			_vm._sound.playEffect("bigturn.wav");
		_gusted = true;
	}
	if (_diving) {
		_gusted = false;
		if (_diving < 22) {
			me.y += 3;
			if (_diving > 5 && _diving < 15)
				me.y += 3;
			if (_diving > 7 && _diving < 12)
				me.y += 3;
		}
	} else if (_dive) {
		_vm._sound.playEffect("bigturn.wav");
		me.turned = false;
		_gusted = false;
		me.show(kDives[me.way].picture);
		_diving = kDives[me.way].frames;
		me.way = 0;
	} else if (me.way != _way && me.turned) {
		turn(me, _way);
	}
	_dive = false;
	if (animate(me) && _diving)
		_diving--;
	if (!_gusted)
		fly(me);
	measure(me);
	movePlayerInView();

	if (_time >= kFlightTime && !_diving && !_push && !_lift) {
		const Flyer &rival = _flyers[kRival];
		const int w = rival.width * rival.scale / 256, h = rival.height * rival.scale / 256;
		const bool gone = rival.x + w < 0 || rival.x - w > 639 || rival.y + h < 0 || rival.y - h > 479;
		const bool close = ABS(rival.x - me.x) < 160 && ABS(rival.y - me.y) < 120;
		_result = _practice ? kLeft : gone && !close ? kLost : kWon;
	}
	shrinkView();
	Flyer &rival = _flyers[kRival];
	if (me.along > 3000 && rival.along > 3000) {
		me.along -= 1500;
		rival.along -= 1500;
	}
	me.due = _time + kMoveTime;
}

// Everything keeps its place in the picture
void Glider::moveView(int dx, int dy) {
	_view.translate(dx, dy);
	for (Flyer &a : _flyers) {
		a.x -= dx;
		a.y -= dy;
	}
}

// The view follows when she gets to the edge of the screen, and slowly at other times
void Glider::movePlayerInView() {
	Flyer &me = _flyers[kPlayer];
	const int w = me.width / 2, h = me.height / 2;
	if (me.x < w) {
		moveView(-CLIP<int>(w - me.x, 0, MAX<int>(_view.left, 0)), 0);
		me.x = MAX(me.x, w);
	} else if (me.x > kScreenWidth - w) {
		moveView(CLIP<int>(me.x - (kScreenWidth - w), 0, MAX(0, kWidth - 1 - _view.right)), 0);
		me.x = MIN(me.x, kScreenWidth - w);
	}
	if (me.y < h) {
		moveView(0, -CLIP<int>(h - me.y, 0, MAX<int>(_view.top, 0)));
		me.y = MAX(me.y, h);
	} else if (me.y > kScreenHeight - h) {
		moveView(0, CLIP<int>(me.y - (kScreenHeight - h), 0, MAX(0, kHeight - 1 - _view.bottom)));
		me.y = MIN(me.y, kScreenHeight - h);
	}
	if (me.x < 310 && _view.left > 0)
		moveView(-1, 0);
	else if (me.x > 330 && _view.right < kWidth - 1)
		moveView(1, 0);
	if (me.y < 230 && _view.top > 0)
		moveView(0, -1);
	else if (me.y > 250 && _view.bottom < kHeight - 1)
		moveView(0, 1);
}

// The ground comes nearer
void Glider::shrinkView() {
	const int h = 960 - MIN(480, (int)((int64)_time * 480 / kFlightTime)), w = h * 640 / 480;
	int top = (_view.top + _view.bottom + 1) / 2 - h / 2, left = (_view.left + _view.right + 1) / 2 - w / 2;
	int bottom = top + h / 2 * 2, right = left + w / 2 * 2;
	if (bottom > kHeight) {
		top -= bottom - (kHeight - 1);
		bottom = kHeight - 1;
	}
	if (top < 0) {
		bottom = MIN(bottom - top, kHeight - 1);
		top = 0;
	}
	if (left < 0) {
		right -= left;
		left = 0;
	} else if (right > kWidth) {
		left = MAX(0, left - (right - (kWidth - 1)));
		right = kWidth - 1;
	}
	_view = Common::Rect(left, top, MIN<int>(right, kWidth), bottom);
}

void Glider::moveRival() {
	enum { kFarthest = 1500, kSmallest = 31, kCalm = 150 };
	static const int kNervous[4] = { 100, 50, 10, 10 };
	Flyer &me = _flyers[kRival];
	const Flyer &player = _flyers[kPlayer];
	if (me.way != me.wanted && me.turned)
		turn(me, me.wanted);
	animate(me);
	fly(me);
	measure(me);

	// They hurry when she's behind them, and slow down when she isn't
	const int dx = me.x - player.x, dy = me.y - player.y, ahead = me.along - player.along;
	const int gap = dx * dx;
	if (gap > _oldGap) {
		me.along++;
		_odds = kCalm;
	} else if (gap < _oldGap) {
		me.along--;
		_odds = kNervous[CLIP(_level, 0, 3)];
	}
	_oldGap = gap;
	_distance = (int)sqrt((double)gap + dy * dy + (double)ahead * ahead);
	me.draw = _distance < kFarthest ? kOnScreen : kHidden;
	if (_distance < kFarthest) {
		me.scale = (kFarthest - _distance) * 256 / kFarthest;
		if (me.scale < kSmallest)
			_result = kLost;
	}
	if (me.turned)
		me.wanted = rivalWay(me);
	me.due = _time + kMoveTime;
}

// Anywhere, but rather away from her, and not out of the picture
int Glider::rivalWay(const Flyer &me) {
	const int x = _view.left + me.x * _view.width() / 640, y = _view.top + me.y * _view.height() / 480;
	const int w = me.width * _view.width() / 640 / 2, h = me.height * _view.height() / 480 / 2;
	const int column = x <= w ? 0 : x < kWidth - w ? 1 : 2, row = y <= h ? 0 : y < kHeight - h ? 1 : 2;
	const bool any = _vm.chance(_odds);
	if (column == 1 && row == 1) {
		if (!any)
			return me.wanted;
		const int way = _vm._random.getRandomNumber(8), other = _vm._random.getRandomNumber(5);
		static const int kLeftwards[3] = { 8, 7, 6 }, kRightwards[3] = { 1, 2, 3 };
		if (me.x < _flyers[kPlayer].x)
			return x > 480 && other < 3 ? kLeftwards[other] : way;
		return x < 1440 && other < 3 ? kRightwards[other] : way;
	}
	static const struct {
		const char *out;           ///< The ways that lead out of the picture there
		int count;
		int ways[6];
	} kEdges[3][3] = {
		{ { "12678", 5, { 3, 5, 0, 4, 4 } }, { "812", 6, { 0, 3, 4, 5, 6, 7 } }, { "12348", 5, { 7, 5, 0, 6, 6 } } },
		{ { "678", 6, { 0, 1, 2, 3, 4, 5 } }, { "", 1, { 0 } }, { "234", 6, { 0, 1, 8, 7, 6, 5 } } },
		{ { "45678", 5, { 0, 1, 2, 3, 3 } }, { "456", 6, { 0, 1, 2, 3, 8, 7 } }, { "23456", 5, { 0, 1, 8, 7, 7 } } }
	};
	const auto &edge = kEdges[row][column];
	if (!any && !strchr(edge.out, '0' + me.wanted))
		return me.wanted;
	return edge.ways[_vm._random.getRandomNumber(edge.count - 1)];
}

// The friend she practices with goes back and forth across the screen in circles. way is
// 1 to the right and 2 to the left, wanted is the part of the circle, and along counts
// down to the next part.
void Glider::moveFriend() {
	enum { kRightwards = 1455, kLeftwards = 1498, kParts = 8, kPartTime = 30 };
	static const int kAcross[kParts] = { 0, 4, 6, 4, 0, 4, 6, 4 }, kUp[kParts] = { -4, -2, 0, 2, 4, 2, 0, -2 };
	Flyer &me = _flyers[kRival];
	if (me.frameDue < _time) {
		_vm._lines.say(kSayGliderFriend);
		me.frameDue = _time + 4000 + _vm._random.getRandomNumber(4999);
	}
	if (me.wanted < 0 || (me.way == 1 ? me.x >= kEntering : me.x <= kLeaving)) {
		me.way = me.wanted < 0 ? 1 + _vm._random.getRandomNumber(1) : 3 - me.way;
		me.x = me.way == 1 ? kLeaving : kEntering;
		me.y = 240;
		me.show(me.way == 1 ? kRightwards : kLeftwards);
		me.wanted = 0;
	}
	me.x += me.way == 1 ? kAcross[me.wanted] : -kAcross[me.wanted];
	me.y += kUp[me.wanted];
	if (!me.along) {
		if (_vm.chance(50) || (me.y < 0 && kUp[me.wanted] < 0) || (me.y > 480 && kUp[me.wanted] > 0))
			me.along = 5;
	} else {
		me.step();
		if (!--me.along)
			me.wanted = (me.wanted + 1) % kParts;
	}
	measure(me);
	me.due = _time + kPartTime;
}

// way is the animation. p0 is how fast, and p1 whether it flies away from her.
void Glider::moveBird(Flyer &me) {
	enum { kBirdLeft = 855, kAwayLeft = 773, kBirdRight = 1051, kAwayRight = 926 };
	auto rest = [&]() {
		me.draw = kHidden;
		me.way = 0;
		me.due = _time + 2000 + _vm._random.getRandomNumber(3999);
	};
	if (me.way) {
		me.step();
	} else {
		me.y = 100 + _vm._random.getRandomNumber(279);
		const bool left = _vm.chance(2);
		me.p[1] = !_vm.chance(3);
		me.x = left ? kEntering : kLeaving;
		const int size = _vm._random.getRandomNumber(3);
		if (!size) {
			// A near one is rare
			if (!_vm.chance(4)) {
				rest();
				return;
			}
			me.p[1] = 0;
			me.z = -10;
			me.scale = 256;
			me.p[0] = 6;
		} else if (size < 3) {
			me.z = 50;
			me.scale = me.p[1] ? 200 : 150;
			me.p[0] = me.p[1] ? 3 : 4;
		} else {
			me.z = 150;
			me.scale = me.p[1] ? 150 : 75;
			me.p[0] = me.p[1] ? 2 : 3;
		}
		me.way = left ? (me.p[1] ? kAwayLeft : kBirdLeft) : me.p[1] ? kAwayRight : kBirdRight;
		me.show(me.way);
		me.draw = kOnScreen;
	}
	me.x += me.way == kBirdLeft || me.way == kAwayLeft ? -me.p[0] : me.p[0];
	if (me.p[1])
		me.scale--;
	me.due = _time + kFrameTime;
	if (me.x > kEntering || me.x < kLeaving || me.scale < 10)
		rest();
}

void Glider::newCloud(Flyer &me) {
	static const int kPictures[] = { 1194, 1197, 1201, 1204, 1208, 1211 };
	me.show(kPictures[_vm._random.getRandomNumber(ARRAYSIZE(kPictures) - 1)]);
	measure(me);
	me.x = (int)_vm._random.getRandomNumber(me.width * 2 + 639) - me.width;
	me.y = -(me.height / 2);
	me.draw = kOnScreen;
}

void Glider::showCloud(Flyer &me) {
	me.scale = (200 - me.z) * 256 / 300;
	me.alpha = MIN(255, me.z + 100);
}

// It comes nearer until she's through it. If it goes through her, it lifts her.
void Glider::moveCloud(Flyer &me) {
	enum { kFarthest = 200, kNearest = -99, kFaintest = 11, kLift = 100 };
	if (me.draw == kHidden) {
		newCloud(me);
		me.z = kFarthest;
	} else {
		me.z--;
		me.y++;
		if (me.z < kNearest || me.alpha < kFaintest || (_way > 5 && me.x > 640 + me.width / 2) || (_way > 1 && _way < 5 && me.x < -(me.width / 2))) {
			me.draw = kHidden;
			me.due = _time + 1 + _vm._random.getRandomNumber(2999);
			return;
		}
		if (!me.z) {
			const Flyer &player = _flyers[kPlayer];
			const int w = me.width * me.scale / 1024 + player.width / 2, h = me.height * me.scale / 1024 + player.height / 2;
			if (ABS(me.x - player.x) < w && ABS(me.y - player.y) < h)
				_lift += kLift;
		}
	}
	showCloud(me);
	me.due = _time + kFrameTime;
}

// way is how far it goes each time. The harder the chase, the more it blows her away.
void Glider::moveGust() {
	enum { kLeftwards = 1284, kRightwards = 1215, kReach = 50, kSlow = 5, kFast = 8 };
	Flyer &me = _flyers[kGust];
	const Flyer &player = _flyers[kPlayer], &rival = _flyers[kRival];
	me.draw = kOnScreen;
	me.due = _time + kMoveTime;
	me.step();
	measure(me);
	if (me.x <= 640 + me.width / 2 && me.x >= -(me.width / 2)) {
		me.x += me.way;
		if (ABS(me.x - player.x) < kReach && ABS(me.y - player.y) < kReach)
			_push += me.way;
		return;
	}
	const bool right = _level == 0 ? player.x < rival.x : _level == 1 ? _vm.chance(2) : rival.x < player.x;
	me.way = (_level < 2 ? kSlow : kFast) * (right ? 1 : -1);
	me.show(right ? kRightwards : kLeftwards);
	me.x = right ? -(me.width / 2) : 640 + me.width / 2;
	if (_level < 3) {
		const int lowest = MIN(480, 1385 - player.height / 2 - _view.bottom);
		me.y = lowest - _vm._random.getRandomNumber(MAX(1, lowest) - 1);
	} else {
		me.y = player.y;
	}
}

void Glider::draw() {
	Graphics::Surface &screen = _vm._screen;
	const uint16 *picture = (const uint16 *)&_picture[0];
	int columns[kScreenWidth];
	for (int x = 0; x < kScreenWidth; x++)
		columns[x] = _view.left + x * _view.width() / kScreenWidth;
	for (int y = 0; y < kScreenHeight; y++) {
		const uint16 *from = picture + (_view.top + y * _view.height() / kScreenHeight) * kWidth;
		uint16 *to = (uint16 *)screen.getBasePtr(0, y);
		for (int x = 0; x < kScreenWidth; x++)
			to[x] = from[columns[x]];
	}
	Common::Array<Actor *> sprites;
	sprites.push_back(&_pointer);
	for (Flyer &a : _flyers) {
		if (a.draw != kHidden)
			sprites.push_back(&a);
	}
	drawSprites(sprites);
}

// Keeps them in the middle of the screen, and dives to catch up
void Glider::chase() {
	enum { kNear = 40 };
	const Flyer &player = _flyers[kPlayer], &rival = _flyers[kRival];
	const int dx = rival.x - player.x, dy = rival.y - player.y;
	_mouseX = dx < -kNear ? 100 : dx > kNear ? 540 : 320;
	_mouseY = dy < -kNear ? 80 : dy > kNear ? 400 : 240;
}

Common::String Glider::describe() const {
	const Flyer &player = _flyers[kPlayer], &rival = _flyers[kRival];
	return Common::String::format("%d at %d %d way %d along %d dive %d lift %d gusted %d | rival %d %d way %d along %d distance %d scale %d | view %d %d %d %d",
		_time, player.x, player.y, player.way, player.along, _diving, _lift, _gusted, rival.x, rival.y, rival.way, rival.along, _distance, rival.scale,
		_view.left, _view.top, _view.right, _view.bottom);
}

} // End of namespace DetectiveBarbie
