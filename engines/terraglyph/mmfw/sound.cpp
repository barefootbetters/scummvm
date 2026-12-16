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
#include "audio/decoders/raw.h"
#include "common/debug.h"
#include "common/endian.h"
#include "common/md5.h"
#include "common/memstream.h"
#include "common/textconsole.h"

#include "terraglyph/detection.h"
#include "terraglyph/formats/mmfw_archive.h"
#include "terraglyph/mmfw/codec.h"
#include "terraglyph/mmfw/sound.h"

namespace Terraglyph {

// The type block, as Jinx's Scooby.exe reads it (0x41DF20), big-endian, for
// N members:
//   u16       version, 8
//   u8  x N   flags: 0x03 rate, 0x04 16-bit, 0x08 stereo, 0x30 streamed,
//             0xC0 lip sync
//   u8  x N   0x03 codec, 0x7C a number the game sizes its stream buffer by
//   u32 x N   count of lip-sync bytes
//   u32 x N   size once decoded
static const uint16 kBlockVersion = 8;
static const byte kFlag16Bit = 0x04;

// Ours: a malformed size mustn't ask for gigabytes. The longest sound on hand
// decodes to 6 MB.
static const uint32 kMaxDecodedSize = 64 * 1024 * 1024;

// The codec's long window is for rates up to this. The game has another for
// higher ones, which no sound uses.
static const uint kMaxCompressedRate = 24000;

bool MmfwSounds::open() {
	_infos.clear();
	const char *fn = _archive.getFileName().c_str();
	if (_archive.getTag() != "Sounds") {
		warning("MMFW %s: a %s archive, not a Sounds one", fn, _archive.getTag().c_str());
		return false;
	}

	const uint32 count = _archive.getMemberCount();
	Common::Array<byte> block;
	if (!_archive.readTypeBlock(block)) {
		warning("MMFW %s: cannot read the type block", fn);
		return false;
	}
	if (block.size() != 2 + 10 * count) {
		warning("MMFW %s: the type block is %u bytes, not the %u that %u sounds take", fn, block.size(), 2 + 10 * count, count);
		return false;
	}
	const uint16 version = READ_BE_UINT16(&block[0]);
	if (version != kBlockVersion) {
		warning("MMFW %s: the type block's version is %u, not %u", fn, version, kBlockVersion);
		return false;
	}

	_infos.resize(count);
	const uint32 flags = 2, codec = flags + count, lipSync = codec + count, sizes = lipSync + 4 * count;
	for (uint32 i = 0; i < count; i++) {
		Info &info = _infos[i];
		info.flags = block[flags + i];
		info.codec = block[codec + i] & 3;
		info.lipSyncSize = READ_BE_UINT32(&block[lipSync + 4 * i]);
		info.decodedSize = READ_BE_UINT32(&block[sizes + 4 * i]);
	}

	debugC(1, kDebugAudio, "MMFW %s: %u sounds", fn, count);
	return true;
}

Common::String MmfwSounds::readSound(uint index, Common::Array<int16> &samples) const {
	const Info &info = _infos[index];
	Common::SeekableReadStream *stream = _archive.createReadStreamAt(index);
	if (!stream)
		return "cannot open the archive";
	Common::Array<byte> member(stream->size());
	const bool ok = member.empty() || stream->read(&member[0], member.size()) == member.size();
	delete stream;
	if (!ok)
		return "cannot read the member";

	if (!(info.flags & kFlag16Bit))
		return "the sound is 8-bit";
	if (info.lipSyncSize > member.size())
		return Common::String::format("the lip sync is %u bytes, but the member has %u", info.lipSyncSize, member.size());
	const uint32 size = member.size() - info.lipSyncSize;
	if (size == 0 || info.decodedSize == 0 || info.decodedSize % (2 * info.getChannels()) != 0 || info.decodedSize > kMaxDecodedSize)
		return Common::String::format("%u bytes cannot decode to %u", size, info.decodedSize);
	const byte *data = &member[info.lipSyncSize];
	const uint32 count = info.decodedSize / 2;

	switch (info.codec) {
	case kCodecRaw:
		if (size != 2 * count)
			return Common::String::format("the sound is %u bytes, not %u", size, 2 * count);
		samples.resize(count);
		for (uint32 i = 0; i < count; i++)
			samples[i] = READ_BE_INT16(data + 2 * i);
		return Common::String();
	case kCodecDpcm:
		if (size != count)
			return Common::String::format("the sound is %u bytes, not %u", size, count);
		samples.resize(count);
		decodeDpcm(data, count, info.getChannels(), &samples[0]);
		return Common::String();
	case kCodecCompressed:
		if (info.getRate() > kMaxCompressedRate)
			return Common::String::format("compressed sound at %u Hz is not known", info.getRate());
		return decodeCompressed(data, size, info.getChannels(), count, samples);
	default:
		return Common::String::format("codec %u is not known", info.codec);
	}
}

bool MmfwSounds::decode(uint index, Common::Array<int16> &samples) const {
	const Common::String fault = readSound(index, samples);
	if (fault.empty())
		return true;
	samples.clear();
	warning("MMFW %s: sound %u (%s): %s", _archive.getFileName().c_str(), index, _archive.getMemberAt(index).name.c_str(), fault.c_str());
	return false;
}

Audio::SeekableAudioStream *MmfwSounds::createAudioStream(uint index) const {
	Common::Array<int16> samples;
	if (!decode(index, samples))
		return nullptr;

	// The raw stream frees its buffer with free().
	const uint32 size = 2 * samples.size();
	byte *buffer = (byte *)malloc(size);
	if (!buffer)
		return nullptr;
	memcpy(buffer, &samples[0], size);
	byte flags = Audio::FLAG_16BITS;
#ifdef SCUMM_LITTLE_ENDIAN
	flags |= Audio::FLAG_LITTLE_ENDIAN;
#endif
	const Info &info = _infos[index];
	if (info.getChannels() == 2)
		flags |= Audio::FLAG_STEREO;
	return Audio::makeRawStream(buffer, size, info.getRate(), flags, DisposeAfterUse::YES);
}

bool MmfwSounds::readLipSync(uint index, Common::Array<byte> &bytes) const {
	bytes.clear();
	if (index >= _infos.size())
		return false;
	const uint32 count = _infos[index].lipSyncSize;
	if (count == 0)
		return true;
	Common::SeekableReadStream *stream = _archive.createReadStreamAt(index);
	if (!stream)
		return false;
	bool ok = (uint32)stream->size() >= count;
	if (ok) {
		bytes.resize(count);
		ok = stream->read(&bytes[0], count) == count;
	}
	delete stream;
	if (!ok)
		bytes.clear();
	return ok;
}

uint32 MmfwSounds::getLengthMs(uint index) const {
	if (index >= _infos.size() || _infos[index].getRate() == 0)
		return 0;
	return (uint32)((uint64)_infos[index].getLength() * 1000 / _infos[index].getRate());
}

uint MmfwSounds::checkSounds() const {
	static const char *const kCodecNames[] = { "raw", "DPCM", "compressed", "unknown" };
	const char *fn = _archive.getFileName().c_str();
	Common::Array<int16> samples;
	uint failed = 0;
	for (uint i = 0; i < _infos.size(); i++) {
		const Info &info = _infos[i];
		const bool ok = decode(i, samples);
		debugC(3, kDebugAudio, "sound %s %u %s rate %u channels %u %s samples %u lip sync %u %s", fn, i, _archive.getMemberAt(i).name.c_str(),
		       info.getRate(), info.getChannels(), kCodecNames[info.codec], info.getLength(), info.lipSyncSize, ok ? hashSamples(samples).c_str() : "FAIL");
		if (!ok)
			failed++;
	}
	debugC(3, kDebugAudio, "sound check %s: %u sounds, %u failed", fn, _infos.size(), failed);
	return failed;
}

Common::String hashSamples(const Common::Array<int16> &samples) {
	Common::Array<byte> bytes(2 * samples.size());
	for (uint i = 0; i < samples.size(); i++)
		WRITE_LE_INT16(&bytes[2 * i], samples[i]);
	Common::MemoryReadStream stream(bytes.data(), bytes.size());
	return Common::computeStreamMD5AsString(stream);
}

} // End of namespace Terraglyph
