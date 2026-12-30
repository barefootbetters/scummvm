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

#include "audio/audiostream.h"
#include "audio/decoders/wave.h"
#include "common/file.h"
#include "common/memstream.h"
#include "common/system.h"
#include "common/textconsole.h"
#include "detectivebarbie/formats.h"
#include "detectivebarbie/sound.h"

namespace DetectiveBarbie {

int Sound::play(Audio::Mixer::SoundType type, Audio::SoundHandle &handle, const char *name, bool loop, int volume) {
	Common::SeekableReadStream *file;
	if (Common::String(name).hasSuffixIgnoreCase(".wpk")) {
		Bytes packed;
		loadFile(name, packed);
		file = unpackWpk(packed);
	} else {
		Common::File *f = new Common::File();
		if (!f->open(name))
			error("Can't open %s", name);
		file = f;
	}
	return start(type, handle, file, name, loop, volume);
}

int Sound::start(Audio::Mixer::SoundType type, Audio::SoundHandle &handle, Common::SeekableReadStream *file, const char *name, bool loop, int volume) {
	g_system->getMixer()->stopHandle(handle);
	Audio::SeekableAudioStream *wav = file ? Audio::makeWAVStream(file, DisposeAfterUse::YES) : nullptr;
	if (!wav) {
		warning("%s isn't a sound", name);
		return 0;
	}
	const int length = wav->getLength().msecs();
	Audio::AudioStream *stream = wav;
	if (loop)
		stream = Audio::makeLoopingAudioStream(wav, 0);
	g_system->getMixer()->playStream(type, &handle, stream, -1, (byte)(Audio::Mixer::kMaxChannelVolume * pow(10.0, volume / 2000.0)));
	return length;
}

void Sound::playMusic(const char *name) {
	play(Audio::Mixer::kMusicSoundType, _music, name, true);
}

int Sound::playEffect(const char *name, int volume) {
	const int length = play(Audio::Mixer::kSFXSoundType, _effects[_nextEffect], name, false, volume);
	_nextEffect = (_nextEffect + 1) % ARRAYSIZE(_effects);
	return length;
}

void Sound::playLoop(int slot, const char *name, int volume) {
	play(Audio::Mixer::kSFXSoundType, _loops[slot], name, true, volume);
}

void Sound::stopLoop(int slot) {
	g_system->getMixer()->stopHandle(_loops[slot]);
}

void Sound::playAmbience(const char *name) {
	play(Audio::Mixer::kSFXSoundType, _ambience, name, true);
}

int Sound::playSpeech(const char *name) {
	return play(Audio::Mixer::kSpeechSoundType, _speech, name, false);
}

int Sound::playSpeech(const Bytes &wpk) {
	return start(Audio::Mixer::kSpeechSoundType, _speech, unpackWpk(wpk), "A name", false);
}

// They're packed like the others, but with another header
void Sound::playScrapbook(const char *name, bool effect) {
	enum { kRate = 96, kSize = 100, kPacked = 136, kSteps = 140, kStepsSize = 16, kWavHeader = 44 };
	Bytes in, wpk;
	loadFile(Common::Path(Common::String::format("%s.wv5", name)), in);
	if (in.size() < kSteps + kStepsSize)
		return;
	const uint32 rate = READ_LE_UINT32(&in[kRate]), size = READ_LE_UINT32(&in[kSize]);
	const uint32 packed = in.size() - kSteps - kStepsSize;
	wpk.resize(kStepsSize + 4 + kWavHeader + 4 + packed);
	memcpy(&wpk[0], &in[kSteps], kStepsSize);
	byte *wav = &wpk[kStepsSize + 4];
	WRITE_LE_UINT32(wav - 4, kWavHeader);
	memcpy(wav, "RIFF\0\0\0\0WAVEfmt \x10\0\0\0\1\0\1\0", 24);
	WRITE_LE_UINT32(wav + 4, size + kWavHeader - 8);
	WRITE_LE_UINT32(wav + 24, rate);
	WRITE_LE_UINT32(wav + 28, rate);
	WRITE_LE_UINT16(wav + 32, 1);
	WRITE_LE_UINT16(wav + 34, 8);
	memcpy(wav + 36, "data", 4);
	WRITE_LE_UINT32(wav + 40, size);
	WRITE_LE_UINT32(wav + kWavHeader, packed);
	memcpy(wav + kWavHeader + 4, &in[kSteps + kStepsSize], packed);
	if (effect) {
		start(Audio::Mixer::kSFXSoundType, _effects[_nextEffect], unpackWpk(wpk), name, false);
		_nextEffect = (_nextEffect + 1) % ARRAYSIZE(_effects);
	} else {
		start(Audio::Mixer::kSpeechSoundType, _speech, unpackWpk(wpk), name, false);
	}
}

void Sound::pauseMusic(bool pause) {
	g_system->getMixer()->pauseHandle(_music, pause);
	g_system->getMixer()->pauseHandle(_ambience, pause);
}

void Sound::stopSpeech() {
	g_system->getMixer()->stopHandle(_speech);
}

bool Sound::isTalking() const {
	return g_system->getMixer()->isSoundHandleActive(_speech);
}

void Sound::stopAll() {
	g_system->getMixer()->stopHandle(_music);
	g_system->getMixer()->stopHandle(_ambience);
	g_system->getMixer()->stopHandle(_speech);
	for (auto &effect : _effects)
		g_system->getMixer()->stopHandle(effect);
	for (auto &loop : _loops)
		g_system->getMixer()->stopHandle(loop);
}

} // End of namespace DetectiveBarbie
