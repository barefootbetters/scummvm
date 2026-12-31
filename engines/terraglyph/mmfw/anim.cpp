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

#include "common/algorithm.h"
#include "common/debug.h"
#include "common/md5.h"
#include "common/memstream.h"
#include "common/system.h"
#include "common/textconsole.h"

#include "terraglyph/formats/mmfw_archive.h"
#include "terraglyph/mmfw/anim.h"
#include "terraglyph/mmfw/input.h"
#include "terraglyph/mmfw/sound.h"
#include "terraglyph/terraglyph.h"

namespace Terraglyph {

namespace {

/** A picture or sound field as the probe writes it, or "" if it lands nowhere. */
Common::String resourceText(const Common::Array<const MmfwArchive *> &archives, MmfwScripts::Resource r, bool picture) {
	if (r.isNone())
		return "none";
	const MmfwArchive *a = MmfwScripts::findResource(archives, r, picture);
	return a ? Common::String::format("%s %u", a->getFileName().c_str(), r.getMember()) : Common::String();
}

} // End of anonymous namespace

bool MmfwAnimation::load(const MmfwScripts &sc, uint index, const Common::Array<const MmfwArchive *> &archives) {
	_object = index;
	_name = index < sc.getCount() ? sc.getObject(index).name : Common::String();
	_headerFault.clear();
	_faults.clear();
	_text.clear();
	_labels.clear();
	_sprites = _channels = 0;
	if (!sc.getAnimationSteps(index, _steps)) {
		_headerFault = "not an Animation of 10-byte steps";
		return false;
	}
	const uint n = _steps.size();
	if (n < 4) {
		_headerFault = Common::String::format("%u steps, fewer than the 4 of the header", n);
		return false;
	}
	// The header (0x406570): ops 0, 1, 2 and 3.
	for (uint k = 0; k < 4; k++) {
		if (_steps[k].op != k) {
			_headerFault = Common::String::format("step %u is op %u, not the header's op %u", k, _steps[k].op, k);
			return false;
		}
	}
	_sprites = _steps[1].v[0];
	_channels = _steps[2].v[0];
	if (_sprites < 0 || _sprites > 255 || _channels < 0 || _channels > 16) {
		_headerFault = Common::String::format("the header's %d sprites and %d channels are out of range", _sprites, _channels);
		return false;
	}
	for (uint k = 4; k < n; k++) {
		const MmfwScripts::AnimationStep &s = _steps[k];
		if (s.op == kOpFrame && s.v[0] != 0 && Common::find(_labels.begin(), _labels.end(), s.v[0]) == _labels.end())
			_labels.push_back(s.v[0]);
	}

	_faults.resize(n);
	_text.resize(n);
	for (uint k = 0; k < n; k++) {
		const MmfwScripts::AnimationStep &s = _steps[k];
		Common::String &fault = _faults[k];
		if (s.op == kOpPicture || s.op == kOpSound) {
			MmfwScripts::Resource r;
			r.value = s.u;
			const Common::String text = resourceText(archives, r, s.op == kOpPicture);
			_text[k] = Common::String::format("%u %s", s.op, text.empty() ? Common::String::format("0x%08X", s.u).c_str() : text.c_str());
			if (text.empty() && k >= 4)
				fault = Common::String::format("%s 0x%08X is in no open %s archive, or past its last member", s.op == kOpPicture ? "picture" : "sound",
				                               s.u, s.op == kOpPicture ? "pictures" : "sounds");
		} else if (s.op == kOpKey) {
			_text[k] = Common::String::format("%u %d", s.op, (int32)s.u);
		} else {
			_text[k] = Common::String::format("%u %d %d %d %d", s.op, s.v[0], s.v[1], s.v[2], s.v[3]);
		}
		if (k < 4 || !fault.empty())
			continue;
		if (s.op < kOpFrame || s.op > kOpLast)
			fault = Common::String::format("op %u, which the runner doesn't have (5-15)", s.op);
		else if (s.op == kOpFrame && s.v[3] < 0 && -s.v[3] - 1 >= _channels)
			fault = Common::String::format("a frame repeated until channel %d stops, but there are %d channels", -s.v[3] - 1, _channels);
		else if (s.op == kOpSprite && (s.v[0] < 0 || s.v[0] >= _sprites))
			fault = Common::String::format("sprite %d, but there are %d", s.v[0], _sprites);
		else if ((s.op == kOpChannel || s.op == kOpGotoIfIdle) && (s.v[0] < 0 || s.v[0] >= _channels))
			fault = Common::String::format("channel %d, but there are %d", s.v[0], _channels);
	}
	const int16 end = kEndLabel;
	if (Common::find(_labels.begin(), _labels.end(), end) == _labels.end())
		_headerFault = "no frame has the end label 32767";
	return true;
}

Common::String MmfwAnimation::getFault() const {
	if (!_headerFault.empty())
		return _headerFault;
	for (uint k = 0; k < _faults.size(); k++) {
		if (!_faults[k].empty())
			return Common::String::format("step %u: %s", k, _faults[k].c_str());
	}
	return Common::String();
}

Common::String MmfwAnimation::getMd5() const {
	Common::String all;
	for (uint k = 0; k < _text.size(); k++) {
		if (k)
			all += '\n';
		all += _text[k];
	}
	Common::MemoryReadStream s((const byte *)all.c_str(), all.size());
	return Common::computeStreamMD5AsString(s);
}

Common::String MmfwAnimation::describe() const {
	Common::String labels;
	for (uint i = 0; i < _labels.size(); i++)
		labels += Common::String::format("%s%d", i ? "|" : "", _labels[i]);
	return Common::String::format("%u %s steps %u sprites %d channels %d labels %s md5 %s", _object, _name.c_str(), _steps.size(), _sprites,
	                              _channels, labels.c_str(), getMd5().c_str());
}

uint MmfwAnimation::findLabel(int16 label) const {
	if (label == -1)
		return _steps.size();
	for (uint k = 0; k < _steps.size(); k++) {
		if (_steps[k].op == kOpFrame && _steps[k].v[0] == label)
			return k;
	}
	return _steps.size();
}

uint checkAnimations(const MmfwScripts &sc, const Common::Array<const MmfwArchive *> &archives) {
	const char *fn = sc.getArchive().getFileName().c_str();
	uint count = 0, failed = 0;
	for (uint i = 0; i < sc.getCount(); i++) {
		if (sc.getTypeName(sc.getObject(i).type) != "Animation")
			continue;
		count++;
		MmfwAnimation a;
		a.load(sc, i, archives);
		const Common::String fault = a.getFault();
		if (!fault.empty()) {
			debugC(3, kDebugResource, "animation %s %u %s FAIL: %s", fn, i, sc.getObject(i).name.c_str(), fault.c_str());
			failed++;
			continue;
		}
		debugC(3, kDebugResource, "animation %s %s", fn, a.describe().c_str());
	}
	debugC(3, kDebugResource, "animation check %s: %u animations, %u failed", fn, count, failed);
	return failed;
}

MmfwAnimPlayer::~MmfwAnimPlayer() {
	stopSounds();
}

bool MmfwAnimPlayer::load(const MmfwScripts &sc, uint index, TerraglyphEngine &engine, int16 layer) {
	stopSounds();
	_engine = &engine;
	_loaded = false;
	_baseLayer = layer;
	const char *fn = sc.getArchive().getFileName().c_str();
	if (!_anim.load(sc, index, engine.getResourceArchives())) {
		warning("MMFW %s: animation %u %s can't run: %s", fn, index, _anim.getName().c_str(), _anim.getFault().c_str());
		return false;
	}
	// Each sprite at layer i + 1, hidden (0x406900); each channel idle.
	_sprites.clear();
	_sprites.resize(_anim.getSprites());
	for (uint i = 0; i < _sprites.size(); i++)
		_sprites[i].layer = layer + i + 1;
	_handles.clear();
	_handles.resize(_anim.getChannels());
	_channelSounds.clear();
	_channelSounds.resize(_anim.getChannels());
	for (uint32 &sound : _channelSounds)
		sound = 0xFFFFFFFF;
	_warned.clear();
	_warned.resize(_anim.getStepCount());
	for (uint k = 0; k < _anim.getStepCount(); k++) {
		if (!_anim.getStepFault(k).empty()) {
			warning("MMFW %s: animation %s, step %u: %s; the step is skipped", fn, _anim.getName().c_str(), k, _anim.getStepFault(k).c_str());
			_warned[k] = true;
		}
	}
	_pictures.clear();
	_sounds.clear();
	_keys.clear();
	_fired.clear();
	_counter = 4;
	_sprite = _channel = -1;
	_time = kHold;
	_due = _ended = _hideFirst = false;
	_label = 0;
	_frameStep = 0;
	clearRepeat();
	_loaded = true;
	return true;
}

void MmfwAnimPlayer::gotoLabel(int16 label) {
	if (!_loaded)
		return;
	_counter = _anim.findLabel(label);
	clearRepeat();
	_ended = false;
	_due = true;
}

void MmfwAnimPlayer::playLabel(int16 label, bool showUntilFrame) {
	if (!_loaded)
		return;
	_hideFirst = showUntilFrame;
	if (!showUntilFrame)
		hideSprites();
	stopSounds();
	gotoLabel(label);
}

void MmfwAnimPlayer::hideSprites() {
	for (Sprite &sp : _sprites)
		sp.visible = false;
}

void MmfwAnimPlayer::registerKey(int32 key) {
	if (Common::find(_keys.begin(), _keys.end(), key) == _keys.end())
		_keys.push_back(key);
}

int32 MmfwAnimPlayer::takeFiredKey() {
	if (_fired.empty())
		return -1;
	const int32 key = _fired.front();
	_fired.remove_at(0);
	return key;
}

void MmfwAnimPlayer::clearRepeat() {
	_repeat = false;
	_repeatStart = 0;
	_repeatAfter = _repeatDone = _repeatCount = 0;
}

bool MmfwAnimPlayer::isChannelBusy(int channel) const {
	return channel >= 0 && channel < (int)_handles.size() && g_system->getMixer()->isSoundHandleActive(_handles[channel]);
}

void MmfwAnimPlayer::stopSounds() {
	for (uint i = 0; i < _handles.size(); i++)
		stopChannel(i);
}

void MmfwAnimPlayer::stopChannel(uint channel) {
	g_system->getMixer()->stopHandle(_handles[channel]);
	_channelSounds[channel] = 0xFFFFFFFF;
}

void MmfwAnimPlayer::warnStep(uint k, const Common::String &what) {
	if (_warned[k])
		return;
	_warned[k] = true;
	warning("MMFW: animation %s, step %u: %s", _anim.getName().c_str(), k, what.c_str());
}

bool MmfwAnimPlayer::runFrame() {
	_due = false;
	if (_hideFirst)
		hideSprites();
	_hideFirst = false;
	const uint n = _anim.getStepCount();
	if (!_loaded || _counter >= n) {
		_ended = true;
		return false;
	}
	// The frame's steps, up to the next frame (0x406CB0).
	_sprite = _channel = -1;
	do {
		execute(_counter);
		if (_counter >= n)
			break;
	} while (_anim.getStep(_counter).op != MmfwAnimation::kOpFrame);

	// A repeat, every `after` frames (0x407470).
	if (_repeat && ++_repeatDone >= _repeatAfter) {
		bool done;
		if (_repeatCount < 1)
			done = !isChannelBusy(-_repeatCount - 1);
		else
			done = --_repeatCount == 0;
		if (done) {
			clearRepeat();
		} else {
			_counter = _repeatStart;
			_repeatDone = 0;
		}
	}
	return true;
}

bool MmfwAnimPlayer::update(uint32 now) {
	if (!_loaded || _ended)
		return false;
	if (!_due && (_time == kHold || (int32)(now - _nextAt) < 0))
		return false;
	if (!runFrame())
		return false;
	if (_time != kHold)
		_nextAt = now + _time;
	return true;
}

void MmfwAnimPlayer::execute(uint k) {
	const MmfwScripts::AnimationStep &s = _anim.getStep(k);
	_counter = k + 1;
	if (k < 4 || !_anim.getStepFault(k).empty())
		return;

	switch (s.op) {
	case MmfwAnimation::kOpFrame:
		// A time of 0 or less holds the frame (0x407100).
		_time = s.v[1] < 1 ? kHold : s.v[1];
		_frameStep = k;
		if (s.v[0] != 0)
			_label = s.v[0];
		if (s.v[3] != 0 && !_repeat) {
			_repeat = true;
			_repeatStart = k;
			_repeatAfter = s.v[2];
			_repeatDone = 0;
			_repeatCount = s.v[3];
		}
		break;
	case MmfwAnimation::kOpSprite: {
		// Layer -1 hides it; another layer shows it, over the player's.
		Sprite &sp = _sprites[s.v[0]];
		if (s.v[1] == -1)
			sp.visible = false;
		sp.at = Common::Point(s.v[2], s.v[3]);
		if (s.v[1] >= 0) {
			sp.visible = true;
			sp.layer = _baseLayer + s.v[1];
		}
		_sprite = s.v[0];
		break;
	}
	case MmfwAnimation::kOpPicture: {
		if (_sprite < 0) {
			warnStep(k, "a picture with no sprite selected; skipped");
			break;
		}
		Sprite &sp = _sprites[_sprite];
		if (sp.picture.value == s.u)
			break;
		MmfwScripts::Resource r;
		r.value = s.u;
		sp.picture = r;
		sp.surface.reset();
		if (r.isNone())
			break;
		if (!_pictures.contains(s.u)) {
			Sprite decoded;
			const Common::String wrong = decodeScenePicture(*_engine, r, decoded.surface, decoded.blend);
			if (!wrong.empty()) {
				warnStep(k, wrong + "; the sprite shows nothing");
				break;
			}
			_pictures[s.u] = decoded;
		}
		sp.surface = _pictures[s.u].surface;
		sp.blend = _pictures[s.u].blend;
		break;
	}
	case MmfwAnimation::kOpChannel: {
		// Stopped first, unless `keep` is set and it is idle (0x407240).
		const int c = s.v[0];
		if (!(s.v[1] != 0 && !isChannelBusy(c)))
			stopChannel(c);
		_channel = c;
		break;
	}
	case MmfwAnimation::kOpSound: {
		if (_channel < 0) {
			warnStep(k, "a sound with no channel selected; skipped");
			break;
		}
		MmfwScripts::Resource r;
		r.value = s.u;
		if (r.isNone())
			break;
		const MmfwArchive *a = MmfwScripts::findResource(_engine->getResourceArchives(), r, false);
		const MmfwSounds *sounds = a ? _engine->getSounds(a) : nullptr;
		_channelSounds[_channel] = s.u;
		if (_silent) {
			debugC(2, kDebugAudio, "animation %s, step %u: sound %s on channel %d", _anim.getName().c_str(), k,
			       _engine->describeResource(s.u, false).c_str(), _channel);
			if (_keepSounds)
				_sounds.push_back(s.u);
			break;
		}
		if (!sounds || !_engine->playSound(*sounds, r.getMember(), _handles[_channel]))
			warnStep(k, Common::String::format("sound 0x%08X can't be played", s.u));
		else if (_keepSounds)
			_sounds.push_back(s.u);
		break;
	}
	case MmfwAnimation::kOpKey: {
		const int32 key = (int32)s.u;
		const bool registered = Common::find(_keys.begin(), _keys.end(), key) != _keys.end();
		debugC(2, kDebugScript, "animation %s, step %u: key %d, %s", _anim.getName().c_str(), k, key, registered ? "fired" : "no callback");
		if (registered)
			_fired.push_back(key);
		break;
	}
	case MmfwAnimation::kOpGoto:
		// The counter isn't advanced; any repeat ends (0x4073A0, 0x406C00).
		_counter = _anim.findLabel(s.v[0]);
		clearRepeat();
		break;
	default:
		// Ops 12-15: mapped from the code, run by no animation on hand (D2).
		warnStep(k, Common::String::format("op %u isn't run yet (WP-153 D2); skipped", s.op));
		break;
	}
}

Common::Array<uint32> MmfwAnimPlayer::takeSounds() {
	Common::Array<uint32> played;
	played.swap(_sounds);
	return played;
}

Common::String MmfwAnimPlayer::describeSprites() const {
	Common::String out;
	for (uint i = 0; i < _sprites.size(); i++) {
		const Sprite &sp = _sprites[i];
		if (!sp.visible)
			continue;
		if (!out.empty())
			out += ", ";
		out += Common::String::format("sprite %u %s at (%d, %d) layer %d", i,
		                              sp.picture.isNone() ? "no picture" : _engine->describeResource(sp.picture.value, true).c_str(), sp.at.x,
		                              sp.at.y, sp.layer);
	}
	return out.empty() ? Common::String("no sprite shown") : out;
}

} // End of namespace Terraglyph
