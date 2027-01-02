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

#include "gui/holiday_look.h"

#include "audio/audiostream.h"
#include "audio/decoders/vorbis.h"
#include "audio/decoders/wave.h"

#include "common/config-manager.h"
#include "common/fs.h"
#include "common/memstream.h"
#include "common/mutex.h"
#include "common/stream.h"
#include "common/system.h"
#include "common/text-to-speech.h"

#include "engines/engine.h"

#include "graphics/backdrop.h"
#include "graphics/managed_surface.h"

#include "gui/gui-manager.h"

#ifdef USE_PNG
#include "image/png.h"
#endif

namespace GUI {

namespace {

const uint32 kSpriteInterval = 33;
/** How clear a sprite may be behind the text above and below the library. */
const float kSpriteOpacityBehindText = 0.25f;
/** Over how much of the screen's height a sprite gets that faint. */
const float kBandFade = 0.05f;
const int kSampleScale = 20;
/** The GUI's loop stands still this long only while the app is in the background. */
const uint32 kAwayTime = 3000;
/** Of what it's recorded at: it's there to be quiet. */
const int kMusicVolume = Audio::Mixer::kMaxChannelVolume / 2;
const int kDuckedMusicVolume = kMusicVolume / 5;
const int kMusicFadeTime = 1200;
const int kMusicDuckTime = 300;

/**
 * How much of their light the pictures beside a game keep, however bright
 * they are, so that the eye stays on the game.
 */
const float kSideArtLight = 0.55f;

/** Blend a color into a pixel that may be see-through itself. */
uint32 blendPixel(const Graphics::PixelFormat &format, uint32 pixel, const HolidayColor &color, uint alpha) {
	uint8 a, r, g, b;
	format.colorToARGB(pixel, a, r, g, b);
	if (format.aBits() == 0)
		a = 255;
	// All of these are in parts of 255 * 255
	const uint over = alpha * 255, under = a * (255 - alpha);
	const uint sum = over + under;
	if (sum == 0)
		return 0;
	return format.ARGBToColor((sum + 127) / 255, (color.r * over + r * under) / sum, (color.g * over + g * under) / sum, (color.b * over + b * under) / sum);
}

/** Blends into a surface. Runs of the same pixel, as in a panel, are worked out once. */
class Painter {
public:
	Painter(Graphics::ManagedSurface &surface) : _surface(surface), _lastPixel(0), _lastAlpha(0), _lastResult(0), _any(false) {}

	void blend(int x, int y, const HolidayColor &color, uint alpha) {
		if (alpha == 0)
			return;
		void *at = _surface.getBasePtr(x, y);
		const bool wide = _surface.format.bytesPerPixel == 4;
		const uint32 pixel = wide ? *(const uint32 *)at : *(const uint16 *)at;
		if (!_any || pixel != _lastPixel || alpha != _lastAlpha || !(color == _lastColor)) {
			_lastPixel = pixel;
			_lastAlpha = alpha;
			_lastColor = color;
			_lastResult = blendPixel(_surface.format, pixel, color, alpha);
			_any = true;
		}
		if (wide)
			*(uint32 *)at = _lastResult;
		else
			*(uint16 *)at = (uint16)_lastResult;
	}

	void fill(Common::Rect area, const HolidayColor &color, uint alpha) {
		area.clip(Common::Rect(_surface.w, _surface.h));
		for (int y = area.top; y < area.bottom; ++y) {
			for (int x = area.left; x < area.right; ++x)
				blend(x, y, color, alpha);
		}
	}

	/** Stretch a part of a picture over an area. */
	void stretch(const Graphics::Surface &picture, const Common::Rect &from, const Common::Rect &to, const Common::Rect &clip, bool mirrored = false) {
		Common::Rect area(to);
		area.clip(Common::Rect(_surface.w, _surface.h));
		area.clip(clip);
		for (int y = area.top; y < area.bottom; ++y) {
			const int fromY = from.top + (y - to.top) * from.height() / to.height();
			for (int x = area.left; x < area.right; ++x) {
				int fromX = (x - to.left) * from.width() / to.width();
				fromX = mirrored ? from.right - 1 - fromX : from.left + fromX;
				uint8 a, r, g, b;
				picture.format.colorToARGB(picture.getPixel(fromX, fromY), a, r, g, b);
				blend(x, y, HolidayColor(r, g, b), a);
			}
		}
	}

private:
	Graphics::ManagedSurface &_surface;
	uint32 _lastPixel;
	uint _lastAlpha;
	HolidayColor _lastColor;
	uint32 _lastResult;
	bool _any;
};

/** Where a picture goes so that it fills a screen without being distorted. */
Common::Rect coverScreen(const Graphics::Surface &picture, int width, int height) {
	const float scale = MAX(width / (float)picture.w, height / (float)picture.h);
	const int w = (int)(picture.w * scale + 0.5f), h = (int)(picture.h * scale + 0.5f);
	return Common::Rect((width - w) / 2, (height - h) / 2, (width - w) / 2 + w, (height - h) / 2 + h);
}

/** Read a sound into memory and decode it from there, as a WAV or Ogg file. */
Audio::SeekableAudioStream *openSound(const Common::String &name) {
	if (name.empty())
		return nullptr;
	Common::ScopedPtr<Common::SeekableReadStream> file(openHolidayFile(name));
	Common::SeekableReadStream *data = file ? file->readStream(file->size()) : nullptr;
	Audio::SeekableAudioStream *stream = nullptr;
	if (data && name.hasSuffixIgnoreCase(".ogg")) {
#ifdef USE_VORBIS
		stream = Audio::makeVorbisStream(data, DisposeAfterUse::YES);
#else
		delete data;
#endif
	} else if (data) {
		stream = Audio::makeWAVStream(data, DisposeAfterUse::YES);
	}
	if (!stream)
		warning("Holiday themes: can't play %s", name.c_str());
	return stream;
}

HolidayDate today() {
#ifndef RELEASE_BUILD
	// For tests: look at any day's theme
	const HolidayDate test = HolidayDate::parse(ConfMan.get("holiday_test_date", Common::ConfigManager::kApplicationDomain));
	if (test.isValid())
		return test;
#endif
	TimeDate now;
	g_system->getTimeAndDate(now);
	return HolidayDate(now.tm_year + 1900, now.tm_mon + 1, now.tm_mday);
}

HolidayStyle currentStyle() {
#ifndef RELEASE_BUILD
	const Common::String test = ConfMan.get("holiday_test_style", Common::ConfigManager::kApplicationDomain);
	if (test == "basic")
		return kHolidayStyleBasic;
	if (test == "secular")
		return kHolidayStyleSecular;
	if (test == "faith")
		return kHolidayStyleFaith;
#endif
	return HolidaySettings::getStyle();
}

} // End of anonymous namespace

/**
 * Loops the music, and changes its volume smoothly on the mixer's own time,
 * so that it can fade out while a game is already starting.
 */
class MenuMusicStream : public Audio::AudioStream {
public:
	MenuMusicStream(Audio::SeekableAudioStream *stream)
		: _stream(Audio::makeLoopingAudioStream(stream, 0)), _volume(0), _target(0), _step(0), _ending(false) {}

	void fadeTo(int volume, int milliseconds, bool end) {
		Common::StackLock lock(_mutex);
		_target = volume * 256;
		_ending = end;
		const int samples = MAX(getRate() * (isStereo() ? 2 : 1) / 1000 * milliseconds, 1);
		_step = MAX(Audio::Mixer::kMaxChannelVolume * 256 / samples, 1);
	}

	int readBuffer(int16 *buffer, const int numSamples) override {
		Common::StackLock lock(_mutex);
		const int samples = _stream->readBuffer(buffer, numSamples);
		for (int i = 0; i < samples; ++i) {
			if (_volume < _target)
				_volume = MIN(_volume + _step, _target);
			else if (_volume > _target)
				_volume = MAX(_volume - _step, _target);
			buffer[i] = (int16)(buffer[i] * (_volume >> 8) / Audio::Mixer::kMaxChannelVolume);
		}
		return samples;
	}

	bool isStereo() const override { return _stream->isStereo(); }
	int getRate() const override { return _stream->getRate(); }
	bool endOfData() const override { return (_ending && _volume == 0) || _stream->endOfData(); }

private:
	Common::ScopedPtr<Audio::AudioStream> _stream;
	Common::Mutex _mutex;
	int _volume, _target, _step; ///< In 256ths of the mixer's steps
	bool _ending;
};

Common::SeekableReadStream *openHolidayFile(const Common::String &name) {
	const Common::Path path(Common::String("holiday/") + name, '/');
	Common::SeekableReadStream *stream = SearchMan.createReadStreamForMember(path);
	if (!stream && ConfMan.hasKey("extrapath")) {
		// As with the guides, a desktop build has them in the extra path
		Common::FSNode node(ConfMan.getPath("extrapath").join(path));
		if (node.exists() && !node.isDirectory())
			stream = node.createReadStream();
	}
	return stream;
}

bool loadHolidayThemes(HolidayThemes &themes) {
	Common::ScopedPtr<Common::SeekableReadStream> stream(openHolidayFile("themes.json"));
	if (!stream)
		return false;
	Common::String error;
	if (themes.parse(stream->readString(0, stream->size()), error))
		return true;
	warning("Holiday themes: themes.json is bad: %s", error.c_str());
	return false;
}

HolidayLook *HolidayLook::_besideGame = nullptr;

HolidayLook::HolidayLook()
	: _entered(false), _previewStyle(kHolidayStyleFaith), _host(nullptr), _libraryShown(false), _bandTop(0), _bandBottom(1),
	  _filmLeft(0), _filmRight(0), _filmSize(0),
	  _lastCheck(0), _lastSprites(0), _spritesStart(0), _lastMusic(0), _sideArtHost(nullptr),
	  _arrived(false), _newDay(false), _day(0), _lastTick(0), _birthdayJingleDay(0), _jinglePlayed(false), _music(nullptr) {
	_offered = loadHolidayThemes(_themes);
	// Without the file's text, as the log must not have names in it
	if (_offered && !_birthdays.load(BirthdayList::getFile()))
		warning("Holiday themes: can't read the family's birthdays");
}

HolidayLook::~HolidayLook() {
	endGame();
	clearBackdrop();
	g_system->getMixer()->stopHandle(_musicHandle);
	delete _music;
}

const HolidayVariant *HolidayLook::pickVariant(Common::String &key) const {
	key.clear();
	const bool previewing = !_previewId.empty();
	const HolidayStyle style = previewing ? _previewStyle : currentStyle();
	if (style == kHolidayStyleBasic)
		return nullptr;
	const HolidayTheme *theme = nullptr;
	if (previewing) {
		for (const HolidayTheme &candidate : _themes.getThemes()) {
			if (candidate.id == _previewId)
				theme = &candidate;
		}
	} else {
		theme = _themes.findTheme(today());
	}
	if (!theme || (!previewing && !HolidaySettings::isThemeOn(theme->id)))
		return nullptr;
	key = theme->id + (style == kHolidayStyleFaith ? "/faith" : "/secular");
	return style == kHolidayStyleFaith ? &theme->faith : &theme->secular;
}

HolidayLook::Picture HolidayLook::loadPicture(const Common::String &name, const Common::String &basicName) const {
#ifdef USE_PNG
	const Common::String names[] = { name, basicName };
	for (const Common::String &file : names) {
		if (file.empty())
			continue;
		Common::ScopedPtr<Common::SeekableReadStream> stream(openHolidayFile(file));
		Image::PNGDecoder decoder;
		if (stream && decoder.loadStream(*stream) && decoder.getSurface()) {
			return Picture(decoder.getSurface()->convertTo(Graphics::PixelFormat::createFormatRGBA32(),
				decoder.getPalette().data(), decoder.getPalette().size()), Graphics::SurfaceDeleter());
		}
		warning("Holiday themes: can't read %s", file.c_str());
	}
#endif
	return Picture();
}

void HolidayLook::refresh() {
	if (!_offered)
		return;
	_lastCheck = g_system->getMillis(true);

	const int day = today().dayNumber();
	_newDay |= _day != 0 && day != _day;
	_day = day;

	Common::String key;
	const HolidayVariant *variant = pickVariant(key);
	if (key == _key)
		return;
	debug(1, "Holiday themes: %s", key.empty() ? "Basic" : key.c_str());
	_key = key;
	_look = variant ? *variant : HolidayVariant();

	clearBackdrop();
	_scaled.reset();
	_frameScaled.reset();
	_sample.reset();
	_effectPictures.clear();
	_filmPictures.clear();
	_filmSize = 0;
	const HolidayVariant &basic = _themes.getBasic();
	_background = loadPicture(_look.background, basic.background);
	_frame = loadPicture(_look.frame, basic.frame);
	_corner = loadPicture(_look.corner, basic.corner);
	if (_background) {
		_sample = Picture(_background->scale(MAX(_background->w / kSampleScale, 1), MAX(_background->h / kSampleScale, 1), true), Graphics::SurfaceDeleter());
		for (const HolidayEffect &effect : _look.effects)
			_effectPictures.push_back(loadPicture(effect.image, Common::String()));
		// A strip closes up over a picture that can't be read
		for (const Common::String &image : _look.film.images) {
			if (Picture picture = loadPicture(image, Common::String()))
				_filmPictures.push_back(picture);
		}
	}

	dressTheme();
	g_gui.scheduleFullRedraw();
	updateMusic();
}

void HolidayLook::preview(const Common::String &id, HolidayStyle style) {
	_previewId = id;
	_previewStyle = style;
	refresh();
}

void HolidayLook::stopPreview() {
	_previewId.clear();
	refresh();
}

HolidayDate HolidayLook::getDate() const {
	return today();
}

void HolidayLook::dressTheme() {
	if (!_offered || !g_gui.theme())
		return;
	g_gui.theme()->setHolidayColors(_themes.getBasic().colors, _look.colors);
	// A game keeps its own screen behind the GUI
	g_gui.theme()->setDecorator(_background && !g_engine ? this : nullptr);
}

void HolidayLook::enter() {
	if (!_offered)
		return;
	_entered = true;
	refresh();
	dressTheme();
	_lastTick = g_system->getMillis(true);
	if (!g_engine) {
		_arrived = true;
		playJingle();
	}
	updateMusic();
}

void HolidayLook::leave() {
	_entered = false;
	clearBackdrop();
	updateMusic();
}

void HolidayLook::tick() {
	if (!_offered || !_entered)
		return;
	const uint32 now = g_system->getMillis(true);
	if (now - _lastTick >= kAwayTime)
		_arrived = true;
	_lastTick = now;
	if (now - _lastCheck >= 1000)
		refresh();
	if (now - _lastMusic >= 200)
		updateMusic();
	if (_host && now - _lastSprites >= kSpriteInterval)
		moveSprites(now);
}

// Pictures

bool HolidayLook::showsBehindOverlay() const {
	return Graphics::BackdropHost::current() && g_system->hasFeature(OSystem::kFeatureOverlaySupportsAlpha);
}

void HolidayLook::sendBackdrop() {
	_host = Graphics::BackdropHost::current();
	Common::Array<const Graphics::Surface *> pictures;
	// An effect whose picture is missing keeps its place, with nothing to see
	static const byte kClear[4] = { 0, 0, 0, 0 };
	Graphics::Surface nothing;
	nothing.init(1, 1, 4, const_cast<byte *>(kClear), Graphics::PixelFormat::createFormatRGBA32());
	for (const Picture &picture : _effectPictures)
		pictures.push_back(picture ? picture.get() : &nothing);
	for (const Picture &picture : _filmPictures)
		pictures.push_back(picture.get());
	_host->setBackdrop(_background.get(), pictures);
	_spritesStart = _lastSprites = g_system->getMillis(true);
}

void HolidayLook::clearBackdrop() {
	// A backend that was replaced took the backdrop with it
	if (_host && _host == Graphics::BackdropHost::current())
		_host->setBackdrop(nullptr, Common::Array<const Graphics::Surface *>());
	_host = nullptr;
}

void HolidayLook::moveSprites(uint32 now) {
	if (_look.effects.empty() && _filmPictures.empty())
		return;
	_lastSprites = now;
	Common::Array<Graphics::BackdropSprite> sprites;
	if (_libraryShown) {
		for (uint i = 0; i < _look.effects.size(); ++i) {
			if (!_effectPictures[i])
				continue;
			for (int j = 0; j < _look.effects[i].count; ++j) {
				const HolidayEffect::Sprite from = _look.effects[i].getSprite(j, now - _spritesStart);
				// Faint as soon as any of it is behind text
				const float inside = MIN(from.y - _bandTop, _bandBottom - from.y) - from.size / 2;
				const float limit = kSpriteOpacityBehindText + (1 - kSpriteOpacityBehindText) * CLIP<float>(inside / kBandFade, 0, 1);
				Graphics::BackdropSprite sprite;
				sprite.picture = i;
				sprite.x = from.x;
				sprite.y = from.y;
				sprite.size = from.size;
				sprite.opacity = MIN(from.opacity, limit);
				sprites.push_back(sprite);
			}
		}

		if (_filmSize > 0) {
			const HolidayFilm &film = _look.film;
			const float height = (_bandBottom - _bandTop) / film.shown;
			for (int i = 0; i < 2 * (film.shown + 1); ++i) {
				const bool right = i > film.shown;
				float offset;
				Graphics::BackdropSprite sprite;
				sprite.picture = _look.effects.size() + film.getPicture(right, i % (film.shown + 1), now - _spritesStart, _filmPictures.size(), offset);
				sprite.x = right ? _filmRight : _filmLeft;
				sprite.y = right ? _bandBottom - (offset + 0.5f) * height : _bandTop + (offset + 0.5f) * height;
				sprite.size = _filmSize;
				sprite.opacity = 1;
				sprite.top = _bandTop;
				sprite.bottom = _bandBottom;
				sprites.push_back(sprite);
			}
		}
	}
	_host->setBackdropSprites(sprites);
}

static int filmGap(int libraryHeight) {
	return libraryHeight / 32;
}

int HolidayLook::filmMargin(int libraryHeight) const {
	if (!_offered || _filmPictures.empty() || !showsBehindOverlay())
		return 0;
	const Graphics::Surface &picture = *_filmPictures[0];
	return libraryHeight * picture.w / (_look.film.shown * picture.h) + filmGap(libraryHeight);
}

HolidayColor HolidayLook::textColor(TextColor id) const {
	const TextColorData *color = g_gui.theme()->getTextColorData(id);
	return color ? HolidayColor(color->r, color->g, color->b) : HolidayColor(255, 255, 255);
}

HolidayColor HolidayLook::getColor(const char *role) const {
	if (_look.colors.contains(role))
		return _look.colors.getVal(role);
	return _themes.getBasic().colors.getValOrDefault(role, HolidayColor());
}

float HolidayLook::washFor(const Common::Rect &area, int width, int height, bool sprites, bool logo) const {
	const Common::Rect place = coverScreen(*_sample, width, height);
	HolidayColor darkest(255, 255, 255), brightest(0, 0, 0);
	float low = 22, high = 0;
	for (int y = 0; y < _sample->h; ++y) {
		const int top = place.top + y * place.height() / _sample->h, bottom = place.top + (y + 1) * place.height() / _sample->h;
		if (bottom <= area.top || top >= area.bottom)
			continue;
		for (int x = 0; x < _sample->w; ++x) {
			HolidayColor color;
			_sample->format.colorToRGB(_sample->getPixel(x, y), color.r, color.g, color.b);
			const float light = contrastOf(color, HolidayColor(0, 0, 0));
			if (light < low) {
				low = light;
				darkest = color;
			}
			if (light > high) {
				high = light;
				brightest = color;
			}
		}
	}
	if (sprites) {
		darkest = blendColors(darkest, HolidayColor(0, 0, 0), kSpriteOpacityBehindText);
		brightest = blendColors(brightest, HolidayColor(255, 255, 255), kSpriteOpacityBehindText);
	}
	const HolidayColor wash = getColor("background");
	const float opacity = solidEnough(wash, textColor(kTextColorNormal), darkest, brightest, 0);
	// Large lettering such as a logo's needs less contrast than text
	if (logo && _themes.getBasic().colors.contains("logo"))
		return solidEnough(wash, _themes.getBasic().colors.getVal("logo"), darkest, brightest, opacity, 3);
	return opacity;
}

void HolidayLook::drawMain(Graphics::ManagedSurface &surface, const Common::Rect &area, bool library) {
	if (showsBehindOverlay()) {
		if (_host != Graphics::BackdropHost::current())
			sendBackdrop();
		surface.fillRect(area, 0);
	} else {
		if (!_scaled || _scaled->w != surface.w || _scaled->h != surface.h || _scaled->format != surface.format) {
			const Common::Rect place = coverScreen(*_background, surface.w, surface.h);
			Common::ScopedPtr<Graphics::Surface, Graphics::SurfaceDeleter> whole(_background->scale(place.width(), place.height(), true));
			const Graphics::Surface visible = whole->getSubArea(Common::Rect(-place.left, -place.top, -place.left + surface.w, -place.top + surface.h));
			_scaled = Picture(visible.convertTo(surface.format), Graphics::SurfaceDeleter());
		}
		surface.simpleBlitFrom(*_scaled, area, Common::Point(area.left, area.top));
	}

	_libraryShown = library;
	// Text can be anywhere on the other screens; the library says where its own is
	if (!library)
		Painter(surface).fill(area, getColor("background"), (uint)(washFor(area, surface.w, surface.h, false) * 255 + 0.5f));
}

void HolidayLook::drawPanel(Graphics::ManagedSurface &surface, const Common::Rect &panel) {
	Painter painter(surface);
	const bool sprites = !_look.effects.empty() && showsBehindOverlay();

	// The header and the footer hold text right on the picture
	const HolidayColor wash = getColor("background");
	const Common::Rect header(0, 0, surface.w, panel.top), footer(0, panel.bottom, surface.w, surface.h);
	const uint headerAlpha = (uint)(washFor(header, surface.w, surface.h, sprites, true) * 255 + 0.5f);
	const uint footerAlpha = (uint)(washFor(footer, surface.w, surface.h, sprites) * 255 + 0.5f);
	painter.fill(header, wash, headerAlpha);
	painter.fill(footer, wash, footerAlpha);
	_bandTop = panel.top / (float)surface.h;
	_bandBottom = panel.bottom / (float)surface.h;
	// The strips go in the room that the library left for them
	const int margin = filmMargin(panel.height()), strip = margin - filmGap(panel.height());
	_filmSize = 0;
	if (margin > 0 && panel.left >= margin && surface.w - panel.right >= margin) {
		// Exact, so that the pictures meet
		_filmSize = panel.height() * _filmPictures[0]->w / (float)(_look.film.shown * _filmPictures[0]->h * surface.h);
		_filmLeft = (panel.left - margin + strip / 2.0f) / surface.w;
		_filmRight = (panel.right + margin - strip / 2.0f) / surface.w;
	}
	// Beside the panel they end softly
	const int fade = MIN<int>(surface.h / 10, panel.height() / 2);
	for (int i = 0; i < fade; ++i) {
		const int upper = panel.top + i, lower = panel.bottom - 1 - i;
		painter.fill(Common::Rect(0, upper, panel.left, upper + 1), wash, headerAlpha * (fade - i) / fade);
		painter.fill(Common::Rect(panel.right, upper, surface.w, upper + 1), wash, headerAlpha * (fade - i) / fade);
		painter.fill(Common::Rect(0, lower, panel.left, lower + 1), wash, footerAlpha * (fade - i) / fade);
		painter.fill(Common::Rect(panel.right, lower, surface.w, lower + 1), wash, footerAlpha * (fade - i) / fade);
	}

	const HolidayColor color = getColor("panel");
	const uint alpha = (uint)(solidEnough(color, textColor(kTextColorGridItem), HolidayColor(0, 0, 0), HolidayColor(255, 255, 255), _themes.getPanelOpacity()) * 255 + 0.5f);
	const int radius = MAX(surface.h / 90, 2);
	for (int y = panel.top; y < panel.bottom; ++y) {
		// How far the rounded corners cut into this line, in 1/16 pixels
		const int fromEnd = MIN(y - panel.top, panel.bottom - 1 - y);
		int cut = 0;
		if (fromEnd < radius) {
			const float rise = radius - fromEnd - 0.5f;
			cut = (int)((radius - sqrtf(radius * radius - rise * rise)) * 16);
		}
		const int whole = (cut + 15) / 16;
		const uint edge = whole ? alpha * (whole * 16 - cut) / 16 : 0;
		if (edge) {
			painter.fill(Common::Rect(panel.left + whole - 1, y, panel.left + whole, y + 1), color, edge);
			painter.fill(Common::Rect(panel.right - whole, y, panel.right - whole + 1, y + 1), color, edge);
		}
		painter.fill(Common::Rect(panel.left + whole, y, panel.right - whole, y + 1), color, alpha);
	}

	if (_corner) {
		// Over the panel's upper corners, and under the covers
		const int h = surface.h / 9, w = h * _corner->w / _corner->h;
		const int out = h / 6;
		const Common::Rect whole(_corner->w, _corner->h), screen(surface.w, surface.h);
		painter.stretch(*_corner, whole, Common::Rect(panel.left - out, panel.top - out, panel.left - out + w, panel.top - out + h), screen);
		painter.stretch(*_corner, whole, Common::Rect(panel.right + out - w, panel.top - out, panel.right + out, panel.top - out + h), screen, true);
	}
}

void HolidayLook::drawTileFrame(Graphics::ManagedSurface &surface, const Common::Rect &card, int thickness, const Common::Rect &clip) {
	if (!_frame || thickness <= 0 || card.width() <= 2 * thickness || card.height() <= 2 * thickness)
		return;
	// The picture's outer thirds, at the frame's size: its corners, and sides that repeat
	if (!_frameScaled || _frameScaled->w != 3 * thickness)
		_frameScaled = Picture(_frame->scale(3 * thickness, 3 * thickness, true), Graphics::SurfaceDeleter());
	const int right = card.right - thickness, bottom = card.bottom - thickness;
	Painter painter(surface);
	auto draw = [&](int column, int row, int x, int y, const Common::Rect &area) {
		Common::Rect visible(area);
		visible.clip(clip);
		if (visible.isEmpty())
			return;
		painter.stretch(*_frameScaled, Common::Rect(column * thickness, row * thickness, (column + 1) * thickness, (row + 1) * thickness),
			Common::Rect(x, y, x + thickness, y + thickness), visible);
	};
	for (int x = card.left + thickness; x < right; x += thickness) {
		draw(1, 0, x, card.top, Common::Rect(x, card.top, MIN(x + thickness, right), card.top + thickness));
		draw(1, 2, x, bottom, Common::Rect(x, bottom, MIN(x + thickness, right), card.bottom));
	}
	for (int y = card.top + thickness; y < bottom; y += thickness) {
		draw(0, 1, card.left, y, Common::Rect(card.left, y, card.left + thickness, MIN(y + thickness, bottom)));
		draw(2, 1, right, y, Common::Rect(right, y, card.right, MIN(y + thickness, bottom)));
	}
	draw(0, 0, card.left, card.top, card);
	draw(2, 0, right, card.top, card);
	draw(0, 2, card.left, bottom, card);
	draw(2, 2, right, bottom, card);
}

// Beside a game

void HolidayLook::startGame() {
	endGame();
	if (!_offered || !Graphics::BackdropHost::current() || !HolidaySettings::getSideArt())
		return;
	Common::String key;
	const HolidayVariant *variant = pickVariant(key);
	if (!variant)
		return;

	const Common::String names[] = { variant->sideArtLeft, variant->sideArtRight };
	for (int i = 0; i < 2; ++i) {
		_sideArt[i] = loadPicture(names[i]);
		if (!_sideArt[i])
			continue;
		Graphics::Surface &picture = *_sideArt[i];
		for (int y = 0; y < picture.h; ++y) {
			uint32 *pixel = (uint32 *)picture.getBasePtr(0, y);
			for (int x = 0; x < picture.w; ++x, ++pixel) {
				uint8 a, r, g, b;
				picture.format.colorToARGB(*pixel, a, r, g, b);
				// What is see-through is as black as the space is without art
				const float light = kSideArtLight * a / 255;
				*pixel = picture.format.RGBToColor((uint8)(r * light), (uint8)(g * light), (uint8)(b * light));
			}
		}
	}
	if (_sideArt[0] || _sideArt[1]) {
		_besideGame = this;
		sendSideArt();
	}
}

void HolidayLook::endGame() {
	if (_besideGame != this)
		return;
	_besideGame = nullptr;
	// A backend that was replaced took them with it
	if (_sideArtHost && _sideArtHost == Graphics::BackdropHost::current())
		_sideArtHost->setSideArt(nullptr, nullptr);
	_sideArtHost = nullptr;
	_sideArt[0].reset();
	_sideArt[1].reset();
}

void HolidayLook::sendSideArt() {
	_sideArtHost = Graphics::BackdropHost::current();
	if (_sideArtHost)
		_sideArtHost->setSideArt(_sideArt[0].get(), _sideArt[1].get());
}

void HolidayLook::pollGame() {
	if (_besideGame && _besideGame->_sideArtHost != Graphics::BackdropHost::current())
		_besideGame->sendSideArt();
}

// Sound

void HolidayLook::playJingle() {
	if (_jinglePlayed)
		return;
	_jinglePlayed = true;
	if (!ConfMan.getBool("gui_sounds") || !g_system->getMixer()->isReady())
		return;
	Audio::SeekableAudioStream *stream = nullptr;
	if (!birthdayNames().empty()) {
		stream = openSound(_themes.getBirthday().jingle);
		_birthdayJingleDay = _day;
	}
	if (!stream)
		stream = openSound(_look.jingle);
	if (!stream)
		stream = openSound(_themes.getBasic().jingle);
	if (stream)
		g_system->getMixer()->playStream(Audio::Mixer::kSFXSoundType, &_jingleHandle, stream);
}

// Birthdays

Common::Array<Common::U32String> HolidayLook::birthdayNames() const {
	if (!_offered || !HolidaySettings::getBirthdays())
		return Common::Array<Common::U32String>();
	return _birthdays.namesOn(today());
}

bool HolidayLook::takeBirthdayGreeting() {
	if (!_arrived)
		return false;
	// A birthday added later waits for the next time
	_arrived = _newDay = false;
	const HolidayDate date = today();
	if (birthdayNames().empty() || (_birthdays.greeted.isValid() && _birthdays.greeted.dayNumber() == date.dayNumber()))
		return false;
	_birthdays.greeted = date;
	if (!_birthdays.save(BirthdayList::getFile()))
		warning("Holiday themes: can't save the family's birthdays");
	return true;
}

void HolidayLook::playBirthdayJingle() {
	if (_birthdayJingleDay == _day || !ConfMan.getBool("gui_sounds") || !g_system->getMixer()->isReady())
		return;
	_birthdayJingleDay = _day;
	Audio::Mixer *mixer = g_system->getMixer();
	mixer->stopHandle(_jingleHandle);
	if (Audio::SeekableAudioStream *stream = openSound(_themes.getBirthday().jingle))
		mixer->playStream(Audio::Mixer::kSFXSoundType, &_jingleHandle, stream);
}

void HolidayLook::noteInput() {
	// An app left open overnight greets when someone is there, not at midnight
	if (_newDay)
		_arrived = true;
}

void HolidayLook::updateMusic() {
	_lastMusic = g_system->getMillis(true);
	Audio::Mixer *mixer = g_system->getMixer();
	const Common::String &name = _look.music.empty() ? _themes.getBasic().music : _look.music;
	const bool wanted = _entered && !g_engine && !name.empty() && ConfMan.getBool("gui_sounds") && mixer->isReady();

	if (_music && (!wanted || name != _musicName)) {
		if (mixer->isSoundHandleActive(_musicHandle)) {
			_music->fadeTo(0, kMusicFadeTime, true);
			return;
		}
		delete _music;
		_music = nullptr;
	}
	if (!wanted)
		return;

	if (_music && !mixer->isSoundHandleActive(_musicHandle)) {
		// A game that started stopped it, or it faded out
		delete _music;
		_music = nullptr;
	}
	if (!_music) {
		// One that can't be played isn't tried again until the theme changes
		if (_musicName == name + "!")
			return;
		Audio::SeekableAudioStream *stream = openSound(name);
		if (!stream) {
			_musicName = name + "!";
			return;
		}
		_musicName = name;
		_music = new MenuMusicStream(stream);
		mixer->playStream(Audio::Mixer::kPlainSoundType, &_musicHandle, _music, -1, Audio::Mixer::kMaxChannelVolume, 0, DisposeAfterUse::NO);
	}

	bool duck = mixer->isSoundHandleActive(_jingleHandle);
#ifdef USE_TTS
	Common::TextToSpeechManager *speech = g_system->getTextToSpeechManager();
	duck |= speech && speech->isSpeaking();
#endif
	_music->fadeTo(duck ? kDuckedMusicVolume : kMusicVolume, kMusicDuckTime, false);
}

} // End of namespace GUI
