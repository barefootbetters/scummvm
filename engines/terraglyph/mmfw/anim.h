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

#ifndef TERRAGLYPH_MMFW_ANIM_H
#define TERRAGLYPH_MMFW_ANIM_H

#include "audio/mixer.h"
#include "common/array.h"
#include "common/hashmap.h"
#include "common/ptr.h"
#include "common/rect.h"
#include "common/str.h"
#include "graphics/managed_surface.h"

#include "terraglyph/mmfw/script.h"

namespace Terraglyph {

class MmfwArchive;
class TerraglyphEngine;

/**
 * An Animation's steps, read and checked as Jinx's player reads them
 * (0x405F10, its header 0x406570) and its runner runs them (0x406DA0,
 * WP-153). Steps 0-3 are the header: op 1's first value is the number of
 * sprites and op 2's the number of sound channels. Then each op is one of
 * 5-15, a frame starting at each op 5. See docs/formats/mmfw-scripts.md in
 * the TerraGlyph repository.
 */
class MmfwAnimation {
public:
	enum Op {
		kOpFrame = 5,       // label, time, after, count (0x407100)
		kOpSprite = 6,      // sprite, layer, x, y (0x407150)
		kOpPicture = 7,     // the selected sprite's picture (0x407210)
		kOpChannel = 8,     // channel, keep, flag (0x407240)
		kOpSound = 9,       // play on the selected channel (0x407290)
		kOpKey = 10,        // fire the callback under a key (0x4072E0)
		kOpGoto = 11,       // go to a label (0x4073A0)
		kOpGotoIfIdle = 12, // channel, label (0x4073B0)
		kOpFlag = 13,       // 0x407380
		kOpLast = 15        // 14 and 15 do nothing in Jinx's runner
	};

	/** The label every animation's last frames carry. */
	static const int16 kEndLabel = 32767;

	/**
	 * Read object @p index's steps and check each one against
	 * @p archives. Returns false, with getFault() saying why, if it isn't an
	 * Animation or its header can't be read; a step that fails is kept with
	 * its fault (getStepFault()).
	 */
	bool load(const MmfwScripts &scripts, uint index, const Common::Array<const MmfwArchive *> &archives);

	uint getObject() const { return _object; }
	const Common::String &getName() const { return _name; }
	uint getStepCount() const { return _steps.size(); }
	const MmfwScripts::AnimationStep &getStep(uint k) const { return _steps[k]; }
	/** What is wrong with step @p k, or "" */
	const Common::String &getStepFault(uint k) const { return _faults[k]; }
	/** The first fault, the header's or a step's, as "step <k>: <fault>"; "" if every step passes */
	Common::String getFault() const;
	int getSprites() const { return _sprites; }
	int getChannels() const { return _channels; }
	/** The labels of the frames, in step order, each once */
	const Common::Array<int16> &getLabels() const { return _labels; }

	/** Step @p k as tools/Get-MmfwScript.ps1 writes it */
	const Common::String &describeStep(uint k) const { return _text[k]; }
	/** MD5 of every step's text joined by newlines, as the probe hashes it */
	Common::String getMd5() const;
	/** The line the probe's animations CSV gives for this animation */
	Common::String describe() const;

	/**
	 * Where going to @p label lands (0x406C00): the first frame that carries
	 * it, or the step count, the end, if none does or it is -1.
	 */
	uint findLabel(int16 label) const;

private:
	uint _object = 0;
	Common::String _name;
	Common::String _headerFault;
	int _sprites = 0, _channels = 0;
	Common::Array<MmfwScripts::AnimationStep> _steps;
	Common::Array<Common::String> _faults;
	Common::Array<Common::String> _text;
	Common::Array<int16> _labels;
};

/**
 * Check every Animation in @p scripts and log each at resource level 3, as
 * the probe's animations CSV gives it. Returns how many failed.
 */
uint checkAnimations(const MmfwScripts &scripts, const Common::Array<const MmfwArchive *> &archives);

/**
 * An Animation run as Jinx's runner runs it (0x4066B0, WP-153 D2): ops
 * 5-11, with ops 12-15 warned of and skipped. A frame runs its steps up to
 * the next op 5, then waits the frame's time, in ms (Inferred); a time of 0
 * or less holds the frame until the next label. Each sprite is drawn by the
 * scene at the player's layer plus the sprite's own.
 */
class MmfwAnimPlayer {
public:
	struct Sprite {
		bool visible = false;
		int16 layer = 0;    // the scene's layer: the player's plus the step's
		Common::Point at;
		MmfwScripts::Resource picture = { 0xFFFFFFFF };
		Common::SharedPtr<Graphics::ManagedSurface> surface;
		bool blend = false;
	};

	MmfwAnimPlayer() {}
	~MmfwAnimPlayer();

	/**
	 * Load object @p index, its sprites at @p layer and above. A step that
	 * fails is warned of, naming the animation and the step, and skipped
	 * when it is reached. Returns false, after a warning, only if the
	 * animation can't run at all.
	 */
	bool load(const MmfwScripts &scripts, uint index, TerraglyphEngine &engine, int16 layer);
	bool isLoaded() const { return _loaded; }
	const MmfwAnimation &getAnimation() const { return _anim; }

	/** Log sounds instead of playing them, as the self-test does */
	void setSilent(bool silent) { _silent = silent; }

	/** Start at @p label (0x406C00, 0x4064C0); the next frame runs at once */
	void gotoLabel(int16 label);
	/**
	 * Stop, then start at @p label (0x4064F0): the sprites are hidden and the
	 * channels stopped (0x423DB0, 0x406A30) before the next frame runs.
	 * With @p showUntilFrame the sprites are hidden only as that frame runs,
	 * for the room, which may be drawn before it.
	 */
	void playLabel(int16 label, bool showUntilFrame = false);
	/** A callback under @p key (0x406290): op 10 with the key fires it */
	void registerKey(int32 key);
	/** The next key an op 10 fired, or -1 */
	int32 takeFiredKey();

	/** Run one frame (0x406CB0). Returns false if the animation had ended. */
	bool runFrame();
	/** Run a frame if one is due at @p now. Returns true if one ran. */
	bool update(uint32 now);

	bool isHeld() const { return !_due && _time == kHold; }
	bool hasEnded() const { return _ended; }
	/** The label of the last labelled frame that ran, or 0 */
	int16 getLabel() const { return _label; }
	/** The step of the last frame that ran */
	uint getFrameStep() const { return _frameStep; }
	uint getSpriteCount() const { return _sprites.size(); }
	const Sprite &getSprite(uint index) const { return _sprites[index]; }
	/** The shown sprites, as the self-test logs them */
	Common::String describeSprites() const;
	/** Keep the sounds op 9 plays, or logs while silent, for takeSounds() (WP-163) */
	void keepSounds(bool keep) { _keepSounds = keep; }
	/** The sounds kept since the last call */
	Common::Array<uint32> takeSounds();

	void stopSounds();
	/**
	 * The sound channel @p channel was last given, or 0xFFFFFFFF once the
	 * channel is stopped. A sound that ran to its end is still given. It is
	 * kept while silent too, for the self-test.
	 */
	uint32 getChannelSound(uint channel) const { return channel < _channelSounds.size() ? _channelSounds[channel] : 0xFFFFFFFF; }

private:
	static const int32 kHold = 0x7FFFFFFF;

	void execute(uint k);
	void clearRepeat();
	void hideSprites();
	void stopChannel(uint channel);
	bool isChannelBusy(int channel) const;
	void warnStep(uint k, const Common::String &what);

	MmfwAnimation _anim;
	TerraglyphEngine *_engine = nullptr;
	bool _loaded = false;
	bool _silent = false;
	int16 _baseLayer = 0;
	Common::Array<Sprite> _sprites;
	Common::Array<Audio::SoundHandle> _handles;
	Common::Array<uint32> _channelSounds;      // for getChannelSound()
	Common::Array<bool> _warned;
	Common::HashMap<uint32, Sprite> _pictures; // decoded, by resource
	Common::Array<uint32> _sounds;             // played by op 9, for takeSounds()
	bool _keepSounds = false;

	uint _counter = 4;
	int _sprite = -1, _channel = -1;
	int32 _time = kHold;
	uint32 _nextAt = 0;
	bool _due = false, _ended = false;
	bool _hideFirst = false; // playLabel()'s sprites, still to hide
	int16 _label = 0;
	uint _frameStep = 0;
	bool _repeat = false;
	uint _repeatStart = 0;
	int _repeatAfter = 0, _repeatDone = 0, _repeatCount = 0;
	Common::Array<int32> _keys, _fired;
};

} // End of namespace Terraglyph

#endif // TERRAGLYPH_MMFW_ANIM_H
