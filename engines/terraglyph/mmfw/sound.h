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

#ifndef TERRAGLYPH_MMFW_SOUND_H
#define TERRAGLYPH_MMFW_SOUND_H

#include "common/array.h"
#include "common/str.h"

namespace Audio {
class SeekableAudioStream;
}

namespace Terraglyph {

class MmfwArchive;

/**
 * The sounds of a Gen 2 MMFW Sounds archive (.MMA). The archive's type block
 * gives each member's rate, channels, codec and decoded size; a member's
 * bytes are its lip sync, if it has any, then the sound. Every sound is
 * 16-bit, stored raw, as DPCM or compressed (mmfw_codec.h). See
 * docs/formats/mmfw-sounds.md in the TerraGlyph repository.
 */
class MmfwSounds {
public:
	enum Codec {
		kCodecRaw = 0,
		kCodecDpcm = 1,
		kCodecCompressed = 2
	};

	struct Info {
		byte flags;         // rate, sample size, channels, streaming, lip sync
		byte codec;         // Codec, or 3, which no sound uses
		uint32 lipSyncSize; // bytes of lip sync before the sound
		uint32 decodedSize; // of the sound, in bytes

		uint getRate() const { return (flags & 3) == 0 ? 11025 : (flags & 3) == 1 ? 22050 : 44100; }
		uint getChannels() const { return (flags & 8) ? 2 : 1; }
		/** Samples a channel. */
		uint32 getLength() const { return decodedSize / (2 * getChannels()); }
	};

	/** @p archive must stay open as long as this is used. */
	explicit MmfwSounds(const MmfwArchive &archive) : _archive(archive) {}

	/**
	 * Read and check the type block. Returns false, after a warning naming
	 * the fault, if the archive doesn't hold sounds or the block is
	 * malformed.
	 */
	bool open();

	const MmfwArchive &getArchive() const { return _archive; }
	uint getCount() const { return _infos.size(); }
	const Info &getInfo(uint index) const { return _infos[index]; }

	/**
	 * Decode a sound into @p samples, its channels alternating. Returns
	 * false, after a warning naming the fault, if the sound is malformed.
	 */
	bool decode(uint index, Common::Array<int16> &samples) const;

	/**
	 * Decode a sound into a stream of its own, which the caller deletes, or
	 * return nullptr after a warning.
	 */
	Audio::SeekableAudioStream *createAudioStream(uint index) const;

	/**
	 * A sound's lip-sync bytes, one for each 40 ms (0x4116D0, WP-157): empty
	 * if it has none. Returns false if the member can't be read.
	 */
	bool readLipSync(uint index, Common::Array<byte> &bytes) const;
	/** A sound's length in ms, from its type block */
	uint32 getLengthMs(uint index) const;

	/**
	 * Decode every sound and log its MD5 on the audio channel at level 3, as
	 * tools/Get-MmfwSound.ps1 writes it. Returns the number that failed.
	 */
	uint checkSounds() const;

private:
	// Returns what is wrong, or an empty string.
	Common::String readSound(uint index, Common::Array<int16> &samples) const;

	const MmfwArchive &_archive;
	Common::Array<Info> _infos;
};

/**
 * MD5 of the samples as signed 16-bit little-endian: the bytes
 * tools/Get-MmfwSound.ps1 hashes.
 */
Common::String hashSamples(const Common::Array<int16> &samples);

} // End of namespace Terraglyph

#endif // TERRAGLYPH_MMFW_SOUND_H
