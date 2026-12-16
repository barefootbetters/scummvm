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

#ifndef TERRAGLYPH_MMFW_FILM_H
#define TERRAGLYPH_MMFW_FILM_H

#include "audio/mixer.h"
#include "common/array.h"
#include "common/ptr.h"
#include "common/str.h"
#include "common/stream.h"
#include "graphics/managed_surface.h"

#include "terraglyph/mmfw_script.h"

namespace Audio {
class QueuingAudioStream;
}

namespace Terraglyph {

class MmfwArchive;
class TerraglyphEngine;

/**
 * The films of a Gen 2 MMFW Films archive (.MMF, WP-161). The archive's type
 * block gives each film's alpha, tracks and the most one picture chunk
 * needs; a film is a list of chunks (MmfwFilmReader). See
 * docs/formats/mmfw-films.md in the TerraGlyph repository.
 */
class MmfwFilms {
public:
	static const int kWidth = 640;
	static const int kHeight = 480;

	struct Info {
		byte flags;               // 0x01 8-bit, which no film is; 0x06 the alpha's kind, as a picture's
		byte palette;             // 0: none
		int16 top, left, bottom, right;
		uint32 scratch;           // bytes: the most one picture chunk needs, packed and unpacked
		Common::Array<byte> tracks; // a byte each: 0x03 rate, 0x04 16-bit, 0x08 stereo, 0x10 DPCM, 0x40 there

		uint getRate(uint track) const { return 11025 << (tracks[track] & 3); }
		uint getChannels(uint track) const { return (tracks[track] & 8) ? 2 : 1; }
		bool isDpcm(uint track) const { return (tracks[track] & 0x10) != 0; }
	};

	/** What a film holds, as tools/Get-MmfwFilm.ps1 gives it */
	struct Facts {
		uint frames = 0;
		uint32 length = 0;        // ms
		Common::String tracks;
		Common::String sounds;    // each as "<track>@<the frame it starts on>"
		Common::String pictures;  // MD5 of every picture chunk's unpacked bytes
		Common::String last;      // MD5 of the last frame
		Common::String audio;     // MD5 of each track's samples
		Common::String fault;     // what is wrong, or ""
	};

	/** @p archive must stay open as long as this is used. */
	explicit MmfwFilms(const MmfwArchive &archive) : _archive(archive) {}

	/**
	 * Read and check the type block. Returns false, after a warning naming
	 * the fault, if the archive doesn't hold films or the block is malformed.
	 */
	bool open();

	const MmfwArchive &getArchive() const { return _archive; }
	uint getCount() const { return _infos.size(); }
	const Info &getInfo(uint index) const { return _infos[index]; }

	/** Decode a film from end to end */
	Facts readFacts(uint index) const;

	/**
	 * Decode every film and log each on the resource channel at level 3, as
	 * tools/Get-MmfwFilm.ps1 writes it. Returns the number that failed, each
	 * after a warning.
	 */
	uint checkFilms() const;

private:
	const MmfwArchive &_archive;
	Common::Array<Info> _infos;
};

/**
 * A film's chunks, read one at a time from its archive, as Jinx's player
 * reads them (0x40AFB0). The film is never held whole.
 */
class MmfwFilmReader {
public:
	/** What the chunks give besides the picture */
	class Sink {
	public:
		virtual ~Sink() {}
		/** A picture chunk's unpacked bytes */
		virtual void onPicture(const byte *data, uint32 size) {}
		/** A sound starts on @p track, at the frame being read */
		virtual void onSoundStart(uint track) {}
		/** More of @p track's sound, its channels alternating */
		virtual void onSound(uint track, const Common::Array<int16> &samples) {}
		/** @p track's sound has no more */
		virtual void onSoundEnd(uint track) {}
	};

	enum Result {
		kTime,  // shown until getDue()
		kEnd,
		kFault  // getFault()
	};

	/** Returns false, with getFault() saying why, if the film can't be read */
	bool open(const MmfwFilms &films, uint index);

	/** Run the chunks up to the next time, or the end (0x40AEC0) */
	Result read(Sink &sink);

	/** The frame being shown, from 0 (+0x460) */
	uint getFrame() const { return _frame; }
	/** The frames read so far */
	uint getFrames() const { return _frames; }
	/** When what is shown gives way, in ms from the film's start (+0x468) */
	uint32 getDue() const { return _due; }
	const Common::String &getFault() const { return _fault; }
	/** The picture, RGBA32 */
	const Graphics::ManagedSurface &getScreen() const { return _screen; }
	/** Whether any pixel so far has been see-through */
	bool isSeeThrough() const { return _seeThrough; }

private:
	Common::String readChunk(Sink &sink, Result &result, bool &done);
	Common::String readSound(Sink &sink);
	Common::String unpack(uint32 header, bool change);
	Common::String drawFirst();
	Common::String drawChange();
	void putPixel(uint32 at, const byte *argb);

	const MmfwFilms::Info *_info = nullptr;
	Common::ScopedPtr<Common::SeekableReadStream> _stream;
	Graphics::ManagedSurface _screen;
	Common::Array<byte> _chunk, _unpacked;
	Common::Array<int16> _samples;
	Common::Array<bool> _playing;                 // by track: its sound has more to come
	Common::Array<int16> _last;                   // two a track: the last samples, which DPCM steps from
	Common::String _fault;
	uint _frame = 0, _frames = 0;
	uint32 _due = 0;
	bool _frameDone = false; // +0x464: the next read is the next frame's
	bool _started = false, _ended = false, _seeThrough = false;
};

/**
 * A film played as Jinx plays it (0x40AD70): what is due is decoded, however
 * much that is, so every frame is drawn. Each track has the volume Jinx gives
 * it (0x440F30): the first two the dialog's, the third the effects', the rest
 * the music's.
 *
 * The sounds run 0.4 to 1.6 s ahead of the picture. When Jinx is over 1.5 s
 * late, they have run dry, and it stops them until the film ends. Here the
 * film waits for them instead: it goes on from where its sound stopped.
 */
class MmfwFilmPlayer : private MmfwFilmReader::Sink {
public:
	MmfwFilmPlayer() {}
	~MmfwFilmPlayer() override;

	/**
	 * Start film @p index at @p now. Returns false, after a warning naming
	 * it, if it can't be read. @p silent plays no sound.
	 */
	bool start(const MmfwFilms &films, uint index, bool silent, uint32 now);

	/** Run what is due at @p now. Returns true if the picture changed or the film ended. */
	bool update(uint32 now);
	/** It ended, or stopped at a fault, after a warning */
	bool hasEnded() const { return _ended; }
	void stopSounds();

	/** "<archive> <member> <name>" */
	const Common::String &getName() const { return _name; }
	const MmfwFilmReader &getReader() const { return _reader; }
	/** How long it has waited for its sounds, in ms */
	uint32 getWaited() const { return _waited; }

private:
	struct Track {
		Audio::SoundHandle handle;
		Audio::QueuingAudioStream *stream = nullptr; // the mixer's, while its sound has more to come
		bool playing = false; // its sound has more to come, silent or not
		uint32 startedAt = 0; // film time
		uint32 samples = 0;   // a channel, queued since
	};

	void onSoundStart(uint track) override;
	void onSound(uint track, const Common::Array<int16> &samples) override;
	void onSoundEnd(uint track) override;
	void run();

	const MmfwFilms::Info *_info = nullptr;
	MmfwFilmReader _reader;
	Common::String _name;
	Common::Array<Track> _tracks;
	Common::Array<Audio::SoundHandle> _ending; // sounds with no more to come, still playing
	uint32 _start = 0, _waited = 0;
	bool _silent = false, _ended = false;
};

} // End of namespace Terraglyph

#endif // TERRAGLYPH_MMFW_FILM_H
