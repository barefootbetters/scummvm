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
#include "common/stream.h"
#include "common/system.h"
#include "common/textconsole.h"

#include "terraglyph/detection.h"
#include "terraglyph/formats/lzo1x.h"
#include "terraglyph/formats/mmfw_archive.h"
#include "terraglyph/mmfw/codec.h"
#include "terraglyph/mmfw/film.h"
#include "terraglyph/mmfw/picture.h"
#include "terraglyph/mmfw/sound.h"

namespace Terraglyph {

// The type block, as Jinx's Scooby.exe reads it (0x408C50), big-endian, for
// N members, each field an array:
//   u16       version, 9
//   u8  x N   flags
//   u8  x N   palette
//   i16 x 4N  top, left, bottom, right
//   u32 x N   the most bytes one picture chunk needs
//   u8  x 4N  tracks
//   u16 x N   how late, in ms, before the game stops the sounds
//   u32 x N   the game's read buffer
//   u16 x N   the data rate it sizes that buffer by, in kbit/s
//   u16       number of shared palettes, then 1024 bytes each
static const uint16 kBlockVersion = 9;
static const uint32 kPaletteSize = 1024;
static const uint kMaxTracks = 4;

static const uint16 kChunkMagic = 0xF789;
static const uint32 kScreenSize = 4 * MmfwFilms::kWidth * MmfwFilms::kHeight;

// Ours: a malformed size mustn't ask for gigabytes. The largest chunk on hand
// is 1.2 MB, and needs 6 MB.
static const uint32 kMaxChunk = 16 * 1024 * 1024;

// The chunks (the jump table at 0x40B1AC). Types 0, 1, 4, 5 and 9 have
// handlers too, but no film has them.
enum ChunkType {
	kChunkSound = 2,     // u32 size, u32 track, i32 frame or -1, the sound (0x40BBB0)
	kChunkSoundEnd = 3,  // u32 track (0x40BE90)
	kChunkFrameDue = 6,  // u32 ms (0x40C250)
	kChunkEnd = 7,       // (0x40C310)
	kChunkWait = 8,      // u32 ms: what is shown stays, and more is read (0x40C360)
	kChunkFirst = 10,    // u32 packed, u32 unpacked, LZO1X (0x40B2C0)
	kChunkChange = 11    // the same, with ten rectangles before the LZO1X (0x40B850)
};
static const uint32 kSoundHeader = 12, kFirstHeader = 8, kChangeHeader = 88;

bool MmfwFilms::open() {
	_infos.clear();
	const char *fn = _archive.getFileName().c_str();
	if (_archive.getTag() != "Films") {
		warning("MMFW %s: a %s archive, not a Films one", fn, _archive.getTag().c_str());
		return false;
	}

	const uint32 count = _archive.getMemberCount();
	const uint32 fixedSize = 2 + 26 * count + 2;
	Common::Array<byte> block;
	if (!_archive.readTypeBlock(block)) {
		warning("MMFW %s: cannot read the type block", fn);
		return false;
	}
	if (block.size() < fixedSize) {
		warning("MMFW %s: the type block is %u bytes, too few for %u films", fn, block.size(), count);
		return false;
	}
	const uint16 version = READ_BE_UINT16(&block[0]);
	if (version != kBlockVersion) {
		warning("MMFW %s: the type block's version is %u, not %u", fn, version, kBlockVersion);
		return false;
	}
	const uint32 palettes = READ_BE_UINT16(&block[fixedSize - 2]);
	if (block.size() != fixedSize + kPaletteSize * palettes) {
		warning("MMFW %s: the type block is %u bytes, not the %u that %u films and %u palettes take", fn, block.size(),
		        fixedSize + kPaletteSize * palettes, count, palettes);
		return false;
	}

	_infos.resize(count);
	const uint32 flags = 2, palette = flags + count, rects = palette + count, scratch = rects + 8 * count, tracks = scratch + 4 * count;
	for (uint32 i = 0; i < count; i++) {
		Info &info = _infos[i];
		info.flags = block[flags + i];
		info.palette = block[palette + i];
		info.top = READ_BE_INT16(&block[rects + 8 * i]);
		info.left = READ_BE_INT16(&block[rects + 8 * i + 2]);
		info.bottom = READ_BE_INT16(&block[rects + 8 * i + 4]);
		info.right = READ_BE_INT16(&block[rects + 8 * i + 6]);
		info.scratch = READ_BE_UINT32(&block[scratch + 4 * i]);
		// The game counts them up to the first that isn't there (0x408B10).
		for (uint k = 0; k < kMaxTracks && (block[tracks + 4 * i + k] & 0x40); k++)
			info.tracks.push_back(block[tracks + 4 * i + k]);
	}

	return true;
}

namespace {

/**
 * A film read from end to end: its unpacked pictures as a stream, so that
 * they are hashed without being held, and its sounds kept.
 */
class FilmFacts : public Common::ReadStream, private MmfwFilmReader::Sink {
public:
	FilmFacts(MmfwFilmReader &reader, uint tracks) : _reader(reader), _samples(tracks) {}

	MmfwFilmReader::Result getResult() const { return _result; }
	const Common::String &getSounds() const { return _sounds; }
	const Common::Array<Common::Array<int16> > &getSamples() const { return _samples; }

	bool eos() const override { return _eos; }
	uint32 read(void *data, uint32 size) override {
		byte *to = (byte *)data;
		uint32 done = 0;
		while (done < size) {
			if (_at == _pending.size()) {
				_pending.resize(0);
				_at = 0;
				if (_result != MmfwFilmReader::kTime) {
					_eos = true;
					break;
				}
				_result = _reader.read(*this);
				continue;
			}
			const uint32 n = MIN<uint32>(size - done, _pending.size() - _at);
			memcpy(to + done, &_pending[_at], n);
			_at += n;
			done += n;
		}
		return done;
	}

private:
	void onPicture(const byte *data, uint32 size) override {
		if (size == 0)
			return;
		const uint32 at = _pending.size();
		_pending.resize(at + size);
		memcpy(&_pending[at], data, size);
	}
	void onSoundStart(uint track) override {
		_sounds += Common::String::format("%s%u@%u", _sounds.empty() ? "" : " ", track, _reader.getFrame());
	}
	void onSound(uint track, const Common::Array<int16> &samples) override { _samples[track].push_back(samples); }

	MmfwFilmReader &_reader;
	MmfwFilmReader::Result _result = MmfwFilmReader::kTime;
	Common::Array<byte> _pending;
	uint32 _at = 0;
	bool _eos = false;
	Common::String _sounds;
	Common::Array<Common::Array<int16> > _samples;
};

} // End of anonymous namespace

MmfwFilms::Facts MmfwFilms::readFacts(uint index) const {
	Facts facts;
	const Info &info = _infos[index];
	for (uint k = 0; k < info.tracks.size(); k++)
		facts.tracks += Common::String::format("%s%02x", k ? " " : "", info.tracks[k]);
	MmfwFilmReader reader;
	if (!reader.open(*this, index)) {
		facts.fault = reader.getFault();
		return facts;
	}
	FilmFacts film(reader, info.tracks.size());
	facts.pictures = Common::computeStreamMD5AsString(film);
	if (film.getResult() != MmfwFilmReader::kEnd) {
		facts.fault = reader.getFault();
		return facts;
	}
	facts.frames = reader.getFrames();
	facts.length = reader.getDue();
	facts.sounds = film.getSounds();
	facts.last = hashRgba(reader.getScreen().rawSurface());
	for (uint k = 0; k < info.tracks.size(); k++)
		facts.audio += (k ? " " : "") + hashSamples(film.getSamples()[k]);
	return facts;
}

uint MmfwFilms::checkFilms() const {
	const char *fn = _archive.getFileName().c_str();
	uint failed = 0;
	for (uint i = 0; i < _infos.size(); i++) {
		const char *name = _archive.getMemberAt(i).name.c_str();
		const Facts f = readFacts(i);
		if (f.fault.empty()) {
			debugC(3, kDebugResource, "film %s %u %s frames %u length %u tracks %s sounds %s pictures %s last %s audio %s", fn, i, name, f.frames,
			       f.length, f.tracks.c_str(), f.sounds.c_str(), f.pictures.c_str(), f.last.c_str(), f.audio.c_str());
		} else {
			warning("MMFW %s: film %u, %s: %s", fn, i, name, f.fault.c_str());
			debugC(3, kDebugResource, "film %s %u %s FAIL", fn, i, name);
			failed++;
		}
	}
	debugC(3, kDebugResource, "film check %s: %u films, %u failed", fn, _infos.size(), failed);
	return failed;
}

bool MmfwFilmReader::open(const MmfwFilms &films, uint index) {
	const MmfwFilms::Info &info = films.getInfo(index);
	_info = &info;
	if ((info.flags & 1) || info.palette != 0)
		_fault = "8-bit films aren't known";
	else if (info.top != 0 || info.left != 0 || info.bottom != MmfwFilms::kHeight || info.right != MmfwFilms::kWidth)
		_fault = Common::String::format("the frame is (%d, %d)-(%d, %d), not the screen", info.left, info.top, info.right, info.bottom);
	for (uint k = 0; k < info.tracks.size() && _fault.empty(); k++) {
		if (!(info.tracks[k] & 4) || (info.tracks[k] & 3) == 3)
			_fault = Common::String::format("track %u's sound, 0x%02x, isn't known", k, info.tracks[k]);
	}
	if (!_fault.empty())
		return false;
	_stream.reset(films.getArchive().createReadStreamAt(index));
	if (!_stream) {
		_fault = "cannot open the archive";
		return false;
	}
	_playing.resize(info.tracks.size(), false);
	_last.resize(2 * info.tracks.size(), 0);
	_screen.create(MmfwFilms::kWidth, MmfwFilms::kHeight, Graphics::PixelFormat::createFormatRGBA32());
	return true;
}

MmfwFilmReader::Result MmfwFilmReader::read(Sink &sink) {
	if (!_fault.empty())
		return kFault;
	if (_ended)
		return kEnd;
	if (_frameDone) {
		_frameDone = false;
		_frame++;
	}
	Result result = kTime;
	for (bool done = false; !done;) {
		const int64 at = _stream->pos();
		const Common::String fault = readChunk(sink, result, done);
		if (!fault.empty()) {
			_fault = Common::String::format("the chunk at 0x%x, frame %u: %s", (uint)at, _frame, fault.c_str());
			return kFault;
		}
	}
	return result;
}

Common::String MmfwFilmReader::readChunk(Sink &sink, Result &result, bool &done) {
	if (_stream->size() - _stream->pos() < 8)
		return "the film stops before its end";
	const uint16 magic = _stream->readUint16BE();
	const uint16 type = _stream->readUint16BE();
	const uint32 size = _stream->readUint32BE();
	if (magic != kChunkMagic)
		return Common::String::format("it starts with %04x, not %04x", magic, kChunkMagic);
	if (size > _stream->size() - _stream->pos() || size > kMaxChunk)
		return Common::String::format("type %u, %u bytes, runs past the film's end", type, size);
	uint32 least = 4;
	if (type == kChunkSound)
		least = kSoundHeader;
	else if (type == kChunkFirst)
		least = kFirstHeader;
	else if (type == kChunkChange)
		least = kChangeHeader;
	else if (type == kChunkEnd)
		least = 0;
	if (size < least)
		return Common::String::format("type %u is %u bytes, too few", type, size);
	_chunk.resize(size);
	if (size && _stream->read(&_chunk[0], size) != size)
		return "it cannot be read";

	Common::String fault;
	switch (type) {
	case kChunkSound:
		return readSound(sink);
	case kChunkSoundEnd: {
		const uint32 track = READ_BE_UINT32(&_chunk[0]);
		if (track >= _playing.size() || !_playing[track])
			return Common::String::format("track %u of %u ends but isn't playing", track, _playing.size());
		_playing[track] = false;
		sink.onSoundEnd(track);
		return Common::String();
	}
	case kChunkFrameDue:
	case kChunkWait: {
		const uint32 due = READ_BE_UINT32(&_chunk[0]);
		if (!_started || due < _due)
			return Common::String::format("the time %u ms is before %s", due, _started ? "the last" : "the first frame");
		_due = due;
		if (type == kChunkFrameDue) {
			_frames++;
			_frameDone = true;
		}
		done = true;
		return Common::String();
	}
	case kChunkEnd:
		if (_stream->pos() != _stream->size())
			return Common::String::format("%u bytes follow the film's end", (uint)(_stream->size() - _stream->pos()));
		_ended = true;
		result = kEnd;
		done = true;
		return Common::String();
	case kChunkFirst:
		fault = _started ? Common::String("a second first frame") : unpack(kFirstHeader, false);
		if (fault.empty())
			fault = drawFirst();
		break;
	case kChunkChange:
		fault = !_started ? Common::String("a change before the first frame") : unpack(kChangeHeader, true);
		if (fault.empty())
			fault = drawChange();
		break;
	default:
		return Common::String::format("type %u isn't known", type);
	}
	if (fault.empty())
		sink.onPicture(_unpacked.data(), _unpacked.size());
	return fault;
}

Common::String MmfwFilmReader::readSound(Sink &sink) {
	const uint32 count = READ_BE_UINT32(&_chunk[0]), track = READ_BE_UINT32(&_chunk[4]);
	const int32 frame = (int32)READ_BE_UINT32(&_chunk[8]);
	const uint32 room = _chunk.size() - kSoundHeader;
	if (count > room || room - count > 3)
		return Common::String::format("%u bytes of sound in %u", count, room);
	if (track >= _playing.size())
		return Common::String::format("a sound on track %u of %u", track, _playing.size());
	const bool dpcm = _info->isDpcm(track);
	const uint channels = _info->getChannels(track);
	if (count % (dpcm ? channels : 2 * channels) != 0)
		return Common::String::format("%u bytes of sound aren't whole samples", count);
	if (!_playing[track]) {
		// Every sound on hand starts on the frame its first piece is in. The
		// game would hold one for a later frame, and drop one with none.
		if (frame != (int32)_frame)
			return Common::String::format("track %u's sound starts on frame %d", track, frame);
		_playing[track] = true;
		sink.onSoundStart(track);
	}

	const byte *data = _chunk.data() + kSoundHeader;
	_samples.resize(dpcm ? count : count / 2);
	if (_samples.empty())
		return Common::String();
	if (dpcm) {
		decodeDpcm(data, count, channels, &_samples[0]);
		// decodeDpcm() starts from silence, but a track steps on from its
		// last sample, across its sounds too (0x42C570). Add that up to each
		// channel's first byte that is a sample and not a step.
		for (uint c = 0; c < channels; c++) {
			const int16 last = _last[2 * track + c];
			for (uint32 i = c; i < count && (data[i] & 0x7F) >= 0x30 && data[i] != 0xF8; i += channels)
				_samples[i] = (int16)(_samples[i] + last);
			_last[2 * track + c] = _samples[count - channels + c];
		}
	} else {
		for (uint32 i = 0; i < _samples.size(); i++)
			_samples[i] = READ_BE_INT16(data + 2 * i);
	}
	sink.onSound(track, _samples);
	return Common::String();
}

Common::String MmfwFilmReader::unpack(uint32 header, bool change) {
	const uint32 packed = READ_BE_UINT32(&_chunk[0]), unpacked = READ_BE_UINT32(&_chunk[4]);
	const uint32 room = _chunk.size() - header;
	if (packed > room || room - packed > 3)
		return Common::String::format("%u packed bytes in %u", packed, room);
	if (change ? (unpacked > _info->scratch || packed > _info->scratch - unpacked) : unpacked != kScreenSize)
		return Common::String::format("%u bytes unpack to %u", packed, unpacked);
	_unpacked.resize(unpacked);
	const char *fault = decompressLzo1x(_chunk.data() + header, packed, _unpacked.data(), unpacked);
	return fault ? Common::String(fault) : Common::String();
}

// A pixel is stored as a picture's colours are: alpha, red, green and blue,
// the alpha inverted, 0 opaque.
void MmfwFilmReader::putPixel(uint32 at, const byte *argb) {
	byte *to = (byte *)_screen.getPixels() + at;
	to[0] = argb[1];
	to[1] = argb[2];
	to[2] = argb[3];
	to[3] = 255 - argb[0];
	if (argb[0])
		_seeThrough = true;
}

Common::String MmfwFilmReader::drawFirst() {
	for (uint32 i = 0; i < kScreenSize; i += 4)
		putPixel(i, &_unpacked[i]);
	_started = true;
	return Common::String();
}

Common::String MmfwFilmReader::drawChange() {
	// Runs over the whole screen's bytes: s16 bytes to skip, then s16 n. A
	// positive n copies n bytes; a negative one fills -n with the next pixel.
	// The chunk's ten rectangles say what to redraw, which is all of it here.
	const uint32 size = _unpacked.size();
	uint32 at = 0, to = 0;
	while (at < size) {
		if (size - at < 4)
			return "the last run is cut short";
		const int skip = READ_BE_INT16(&_unpacked[at]), n = READ_BE_INT16(&_unpacked[at + 2]);
		const uint32 count = ABS(n), bytes = n < 0 ? 4 : count;
		at += 4;
		if (skip < 0 || (skip & 3) || (count & 3) || (uint32)skip > kScreenSize - to || count > kScreenSize - to - skip)
			return Common::String::format("a run of %d after %d ends off the screen or between pixels", n, skip);
		if (bytes > size - at)
			return "the last run is cut short";
		to += skip;
		for (uint32 i = 0; i < count; i += 4)
			putPixel(to + i, &_unpacked[n < 0 ? at : at + i]);
		to += count;
		at += bytes;
	}
	return Common::String();
}

MmfwFilmPlayer::~MmfwFilmPlayer() {
	stopSounds();
}

bool MmfwFilmPlayer::start(const MmfwFilms &films, uint index, bool silent, uint32 now) {
	const MmfwArchive &archive = films.getArchive();
	_info = &films.getInfo(index);
	_name = Common::String::format("%s %u %s", archive.getFileName().c_str(), index, archive.getMemberAt(index).name.c_str());
	_silent = silent;
	_start = now;
	_tracks.resize(_info->tracks.size());
	if (!_reader.open(films, index)) {
		warning("MMFW: film %s can't be played: %s", _name.c_str(), _reader.getFault().c_str());
		_ended = true;
		return false;
	}
	run();
	return !_ended;
}

void MmfwFilmPlayer::run() {
	const MmfwFilmReader::Result result = _reader.read(*this);
	if (result == MmfwFilmReader::kTime)
		return;
	_ended = true;
	if (result == MmfwFilmReader::kFault)
		warning("MMFW: film %s stops: %s", _name.c_str(), _reader.getFault().c_str());
	stopSounds(); // 0x40C310
}

bool MmfwFilmPlayer::update(uint32 now) {
	if (_ended)
		return false;
	// The first of the sounds with more to come to have played all it has.
	uint32 dry = 0xFFFFFFFF;
	for (uint k = 0; k < _tracks.size(); k++) {
		const Track &t = _tracks[k];
		if (t.playing)
			dry = MIN<uint32>(dry, t.startedAt + (uint32)((uint64)t.samples * 1000 / _info->getRate(k)));
	}
	if (dry != 0xFFFFFFFF && now - _start > dry) {
		const uint32 wait = now - _start - dry;
		debugC(1, kDebugAudio, "film %s, frame %u: %u ms late, so it waits %u ms for its sound", _name.c_str(), _reader.getFrame(),
		       now - _start - _reader.getDue(), wait);
		_start += wait;
		_waited += wait;
	}
	bool changed = false;
	while (!_ended && now - _start >= _reader.getDue()) {
		run();
		changed = true;
	}
	return changed;
}

void MmfwFilmPlayer::onSoundStart(uint track) {
	Track &t = _tracks[track];
	t.startedAt = _reader.getDue();
	t.samples = 0;
	t.playing = true;
	if (_silent)
		return;
	const Audio::Mixer::SoundType type = track < 2 ? Audio::Mixer::kSpeechSoundType : track == 2 ? Audio::Mixer::kSFXSoundType : Audio::Mixer::kMusicSoundType;
	t.stream = Audio::makeQueuingAudioStream(_info->getRate(track), _info->getChannels(track) == 2);
	g_system->getMixer()->playStream(type, &t.handle, t.stream);
	debugC(2, kDebugAudio, "film %s, frame %u: a sound on track %u", _name.c_str(), _reader.getFrame(), track);
}

void MmfwFilmPlayer::onSound(uint track, const Common::Array<int16> &samples) {
	Track &t = _tracks[track];
	t.samples += samples.size() / _info->getChannels(track);
	// The mixer deletes the stream if something else stops it.
	if (t.stream && !g_system->getMixer()->isSoundHandleActive(t.handle))
		t.stream = nullptr;
	if (!t.stream)
		return;
	const uint32 size = 2 * samples.size();
	byte *buffer = (byte *)malloc(size); // the stream frees it
	if (!buffer)
		return;
	memcpy(buffer, samples.data(), size);
	byte flags = Audio::FLAG_16BITS;
	if (_info->getChannels(track) == 2)
		flags |= Audio::FLAG_STEREO;
#ifdef SCUMM_LITTLE_ENDIAN
	flags |= Audio::FLAG_LITTLE_ENDIAN;
#endif
	t.stream->queueBuffer(buffer, size, DisposeAfterUse::YES, flags);
}

void MmfwFilmPlayer::onSoundEnd(uint track) {
	Track &t = _tracks[track];
	t.playing = false;
	if (!t.stream)
		return;
	if (g_system->getMixer()->isSoundHandleActive(t.handle)) {
		t.stream->finish();
		_ending.push_back(t.handle);
	}
	t.stream = nullptr;
}

void MmfwFilmPlayer::stopSounds() {
	Audio::Mixer *mixer = g_system->getMixer();
	for (Track &t : _tracks) {
		if (t.stream)
			mixer->stopHandle(t.handle);
		t.stream = nullptr;
	}
	for (Audio::SoundHandle &h : _ending)
		mixer->stopHandle(h);
	_ending.clear();
}

} // End of namespace Terraglyph
