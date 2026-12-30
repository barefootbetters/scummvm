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

#ifndef DETECTIVEBARBIE_SOUND_H
#define DETECTIVEBARBIE_SOUND_H

#include "audio/mixer.h"
#include "detectivebarbie/formats.h"

namespace DetectiveBarbie {

/** Plays the game's .wpk and .wav files. */
class Sound {
public:
	~Sound() { stopAll(); }

	void playMusic(const char *name);
	/** Returns how long it lasts in milliseconds. */
	int playEffect(const char *name, int volume = 0);
	/** Goes on until it's stopped. Volumes are in hundredths of a decibel, from 0 down. */
	void playLoop(int slot, const char *name, int volume);
	void stopLoop(int slot);
	/** What's heard in a place all the time, with the music. */
	void playAmbience(const char *name);
	/** Starts someone talking, and returns how long it lasts in milliseconds. */
	int playSpeech(const char *name);
	/** The same for a .wpk that's already loaded. */
	int playSpeech(const Bytes &wpk);
	/** One of the scrapbook's sounds (.wv5), as speech or as an effect. */
	void playScrapbook(const char *name, bool effect = false);
	void stopSpeech();
	bool isTalking() const;
	void pauseMusic(bool pause);
	void stopAll();

private:
	int play(Audio::Mixer::SoundType type, Audio::SoundHandle &handle, const char *name, bool loop, int volume = 0);
	int start(Audio::Mixer::SoundType type, Audio::SoundHandle &handle, Common::SeekableReadStream *file, const char *name, bool loop, int volume = 0);

	Audio::SoundHandle _music, _ambience, _speech;
	Audio::SoundHandle _effects[4], _loops[3];
	uint _nextEffect = 0;
};

} // End of namespace DetectiveBarbie

#endif
