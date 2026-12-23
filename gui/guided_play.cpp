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

#include "gui/guided_play.h"

#include "backends/keymapper/action.h"
#include "backends/keymapper/keymap.h"
#include "backends/keymapper/keymapper.h"

#include "common/archive.h"
#include "common/config-manager.h"
#include "common/debug.h"
#include "common/events.h"
#include "common/fs.h"
#include "common/md5.h"
#include "common/ptr.h"
#include "common/stream.h"
#include "common/system.h"
#include "common/textconsole.h"
#include "common/translation.h"

#include "engines/engine.h"

#include "graphics/cursorman.h"
#include "graphics/font.h"
#include "graphics/side_panel.h"

#include "gui/gui-manager.h"

#ifdef USE_PNG
#include "image/png.h"
#endif

namespace GUI {

//
// The panel
//

// Measurements on a panel of 416x960, as at 1080p
static const int kDesignHeight = 960;
static const int kPadding = 20;
static const int kTabHeight = 56;
static const int kTabGap = 6;
static const int kMaxHeaderHeight = 200;
static const int kBodySize = 30;
static const int kSmallSize = 26;
static const int kScrollLines = 3;

GuidedPanel::GuidedPanel(const GuideTheme &theme)
	: _theme(theme), _section(0), _browsing(false), _dirty(true), _firstLine(0), _lastFirstLine(0) {
}

void GuidedPanel::setSections(const Common::Array<Section> &sections) {
	_sections = sections;
	_section = 0;
	_firstLine = 0;
	_dirty = true;
}

void GuidedPanel::setBrowsing(bool browsing) {
	_browsing = browsing;
	_dirty = true;
}

void GuidedPanel::setFooter(const Common::U32String &text) {
	if (_footer != text) {
		_footer = text;
		_dirty = true;
	}
}

bool GuidedPanel::changeSection(int direction) {
	const int section = (int)_section + direction;
	if (section < 0 || section >= (int)_sections.size())
		return false;
	_section = section;
	_firstLine = 0;
	_dirty = true;
	return true;
}

bool GuidedPanel::scroll(int direction) {
	const uint line = (uint)CLIP<int>((int)_firstLine + direction * kScrollLines, 0, _lastFirstLine);
	if (line == _firstLine)
		return false;
	_firstLine = line;
	_dirty = true;
	return true;
}

void GuidedPanel::update() {
	Graphics::SidePanelHost *host = Graphics::SidePanelHost::current();
	if (!host)
		return;

	const Common::Rect rect = host->getSidePanelRect();
	if (rect.isEmpty() || (!_dirty && _picture.w == rect.width() && _picture.h == rect.height()))
		return;

	draw(rect.width(), rect.height());
	host->setSidePanelPicture(_picture.rawSurface());
	_dirty = false;
}

static uint32 toPixel(const Graphics::ManagedSurface &surface, const GuideTheme::Color &color) {
	return surface.format.ARGBToColor(255, color.r, color.g, color.b);
}

void GuidedPanel::wrapSection(int width) {
	_lines.clear();
	if (_section >= _sections.size())
		return;

	const float scale = _picture.h / (float)kDesignHeight;
	const Graphics::Font *font = g_gui.theme()->getFontAtSize(ThemeEngine::kFontStyleBold, (int)(kBodySize * scale + 0.5f));
	const Common::Array<Entry> &entries = _sections[_section].entries;
	for (uint i = 0; i < entries.size(); i++) {
		for (int part = 0; part < 2; part++) {
			const Common::U32String &text = part == 0 ? entries[i].heading : entries[i].text;
			if (text.empty())
				continue;
			Common::Array<Common::U32String> wrapped;
			font->wordWrapText(text, width, wrapped);
			for (uint j = 0; j < wrapped.size(); j++) {
				Line line;
				line.text = wrapped[j];
				line.heading = part == 0;
				line.gap = j == 0 && i > 0 && (part == 0 || entries[i].heading.empty());
				_lines.push_back(line);
			}
		}
	}
}

void GuidedPanel::draw(int width, int height) {
	const float scale = height / (float)kDesignHeight;
	const int padding = (int)(kPadding * scale);
	const int arc = (int)(12 * scale);
	ThemeEngine *theme = g_gui.theme();
	const Graphics::Font *body = theme->getFontAtSize(ThemeEngine::kFontStyleBold, (int)(kBodySize * scale + 0.5f));
	const Graphics::Font *small = theme->getFontAtSize(ThemeEngine::kFontStyleBold, (int)(kSmallSize * scale + 0.5f));

	if (_picture.w != width || _picture.h != height || !_picture.format.bytesPerPixel)
		_picture.create(width, height, Graphics::PixelFormat::createFormatRGBA32());

	const uint32 focus = toPixel(_picture, _theme.focus);
	_picture.clear(0);

	// The frame shows whose the arrows are
	const int frame = MAX(1, (int)((_browsing ? 6 : 2) * scale));
	Common::Rect area(width, height);
	_picture.drawRoundRect(area, arc, _browsing ? focus : toPixel(_picture, _theme.border), true);
	area.grow(-frame);
	_picture.drawRoundRect(area, arc, toPixel(_picture, _theme.panel), true);

	area = Common::Rect(padding, padding, width - padding, height - padding);

	// The theme's picture
	if (!_header.empty() && _header.w > 0) {
		int headerWidth = area.width();
		int headerHeight = _header.h * headerWidth / _header.w;
		const int most = (int)(kMaxHeaderHeight * scale);
		if (headerHeight > most) {
			headerWidth = headerWidth * most / headerHeight;
			headerHeight = most;
		}
		const int left = area.left + (area.width() - headerWidth) / 2;
		_picture.blitFrom(_header, Common::Rect(_header.w, _header.h),
			Common::Rect(left, area.top, left + headerWidth, area.top + headerHeight));
		area.top += headerHeight + padding / 2;
	}

	// The tabs
	const int gap = (int)(kTabGap * scale);
	const int tabHeight = (int)(kTabHeight * scale);
	const int tabs = _sections.size();
	for (int i = 0; i < tabs; i++) {
		const int tabWidth = (area.width() - gap * (tabs - 1)) / tabs;
		const Common::Rect tab(Common::Point(area.left + i * (tabWidth + gap), area.top), tabWidth, tabHeight);
		const bool chosen = i == (int)_section;
		const GuideTheme::Color &background = chosen ? (_browsing ? _theme.focus : _theme.tab) : _theme.panel;
		const GuideTheme::Color &text = chosen ? (_browsing ? _theme.focusText : _theme.tabText) : _theme.heading;
		if (chosen)
			_picture.drawRoundRect(tab, arc, toPixel(_picture, background), true);
		small->drawString(&_picture, _sections[i].title, tab.left, tab.top + (tab.height() - small->getFontHeight()) / 2,
			tab.width(), toPixel(_picture, text), Graphics::kTextAlignCenter, 0, true);
	}
	area.top += tabHeight + gap;
	_picture.fillRect(Common::Rect(area.left, area.top, area.right, area.top + MAX(1, (int)(2 * scale))), toPixel(_picture, _theme.border));
	area.top += padding;

	// The line at the bottom
	if (!_footer.empty()) {
		Common::Array<Common::U32String> lines;
		small->wordWrapText(_footer, area.width(), lines);
		area.bottom -= lines.size() * small->getFontHeight();
		for (uint i = 0; i < lines.size(); i++) {
			small->drawString(&_picture, lines[i], area.left, area.bottom + i * small->getFontHeight(), area.width(),
				toPixel(_picture, _theme.heading), Graphics::kTextAlignCenter);
		}
		area.bottom -= padding / 2;
	}

	// The section. Room is always left for a scroll bar, so that the text
	// doesn't wrap differently once there is one.
	const int barWidth = MAX(2, (int)(6 * scale));
	const int textWidth = area.width() - barWidth - gap;
	wrapSection(textWidth);

	const int lineHeight = body->getFontHeight() + (int)(4 * scale);
	const int entryGap = (int)(18 * scale);

	// The last line to scroll to is the first from which the rest fits
	int below = 0;
	_lastFirstLine = _lines.size();
	while (_lastFirstLine > 0) {
		const Line &line = _lines[_lastFirstLine - 1];
		below += lineHeight + (line.gap ? entryGap : 0);
		if (below > area.height())
			break;
		_lastFirstLine--;
	}
	_firstLine = MIN(_firstLine, _lastFirstLine);

	int y = area.top;
	for (uint i = _firstLine; i < _lines.size(); i++) {
		const Line &line = _lines[i];
		if (line.gap && i > _firstLine)
			y += entryGap;
		if (y + lineHeight > area.bottom)
			break;
		body->drawString(&_picture, line.text, area.left, y, textWidth, toPixel(_picture, line.heading ? _theme.heading : _theme.text));
		y += lineHeight;
	}

	if (_lastFirstLine > 0) {
		const int left = area.right - barWidth;
		const int barHeight = MAX<int>(area.height() * (_lines.size() - _lastFirstLine) / _lines.size(), barWidth * 4);
		const int top = area.top + (area.height() - barHeight) * _firstLine / _lastFirstLine;
		_picture.fillRect(Common::Rect(left, area.top, area.right, area.bottom), toPixel(_picture, _theme.tab));
		_picture.fillRect(Common::Rect(left, top, area.right, top + barHeight), toPixel(_picture, _theme.heading));
	}
}

void GuidedPanel::showNote(const GuideTheme &theme, const Common::U32String &text, uint32 milliseconds) {
	Graphics::SidePanelHost *host = Graphics::SidePanelHost::current();
	if (!host)
		return;

	const float scale = host->getSidePanelRect().height() / (float)kDesignHeight;
	const Graphics::Font *font = g_gui.theme()->getFontAtSize(ThemeEngine::kFontStyleBold, (int)(kBodySize * scale + 0.5f));
	const int padding = (int)(kPadding * scale);

	Graphics::ManagedSurface note(font->getStringWidth(text) + 4 * padding, font->getFontHeight() + padding, Graphics::PixelFormat::createFormatRGBA32());
	note.clear(0);
	Common::Rect plate(note.w, note.h);
	note.drawRoundRect(plate, padding / 2, toPixel(note, theme.border), true);
	plate.grow(-MAX(1, (int)(2 * scale)));
	note.drawRoundRect(plate, padding / 2, toPixel(note, theme.panel), true);
	font->drawString(&note, text, 0, padding / 2, note.w, toPixel(note, theme.text), Graphics::kTextAlignCenter);
	host->setSidePanelNote(&note.rawSurface(), milliseconds);
}

//
// The guide of the running game
//

namespace {

const char *const kKeymapName = "guided-play";
const char *const kViewKey = "guided_play";
const char *const kNotesKey = "guided_play_notes";

/** Apart from the graphics backends' and the virtual mouse's own numbers. */
const Common::CustomEventType kToggleAction = 11000;

/** The note about the button shows this many times for each game. */
const int kNotes = 3;
const uint32 kNoteDelay = 3000;
const uint32 kNoteTime = 7000;

/**
 * Open one of the app's guide files. They sit in a folder of their own, and
 * are only ever asked for with it, so they can't be taken for a game's files.
 */
Common::SeekableReadStream *openGuideFile(const Common::String &name) {
	Common::SeekableReadStream *stream = SearchMan.createReadStreamForMember(Common::Path(name, '/'));
	if (!stream && ConfMan.hasKey("extrapath")) {
		// A desktop build has the app's files in the extra path, which
		// SearchMan doesn't look into the folders of
		Common::FSNode node(ConfMan.getPath("extrapath").join(name, '/'));
		if (node.exists() && !node.isDirectory())
			stream = node.createReadStream();
	}
	return stream;
}

bool readGuideFile(const Common::String &name, Common::String &contents) {
	Common::ScopedPtr<Common::SeekableReadStream> stream(openGuideFile(name));
	if (!stream)
		return false;
	// One byte more is enough for the reader to call it too big
	const uint32 size = MIN<int64>(stream->size(), GuideSidecar::kMaxSize + 1);
	Common::Array<char> data(size);
	if (stream->read(data.data(), size) != size)
		return false;
	contents = size ? Common::String(data.data(), size) : Common::String();
	return true;
}

/** Whether the running game is the version a guide was written for. */
bool matchesGame(const GuideSidecar &sidecar, Common::String &error) {
	if (sidecar.engine != ConfMan.get("engineid") || sidecar.gameId != ConfMan.get("gameid")) {
		error = "it is for another game";
		return false;
	}

	Common::ScopedPtr<Common::SeekableReadStream> stream(SearchMan.createReadStreamForMember(Common::Path(sidecar.file, '/')));
	if (!stream) {
		error = "the game has no file " + sidecar.file;
		return false;
	}
	if (stream->size() != sidecar.fileSize || !Common::computeStreamMD5AsString(*stream, 5000).equalsIgnoreCase(sidecar.fileMD5)) {
		error = "it is for another version of the game";
		return false;
	}
	return true;
}

class Guide : public Common::EventObserver {
public:
	Guide(const GuideSidecar &sidecar, const GuideTheme &theme, const Common::Array<GuidedPanel::Section> &sections);
	~Guide() override;

	void setHeader(const Graphics::Surface &picture) { _panel.setHeader(picture); }

	/** Draw the panel ahead of time, so that it slides in without a hitch. */
	void prepare() { _panel.update(); }

	void poll();
	bool isOpen() const { return _open; }
	void requestToggle() { _toggleRequested = true; }
	void requestBrowse() { _browseRequested = true; }

	bool notifyEvent(const Common::Event &event) override;

private:
	void setOpen(bool open);
	void browse();
	bool handleBrowsing(const Common::Event &event);
	void updateFooter();
	void showNote();

	// For the parts that follow the game, once an engine reports its room
	GuideSidecar _sidecar;
	GuideTheme _theme;
	GuidedPanel _panel;
	Graphics::SidePanelHost *_host;
	Common::String _domain;
	bool _open;
	bool _browsing;
	bool _toggleRequested;
	bool _browseRequested;
	bool _noteDue;
	uint32 _startTime;
};

Guide *s_guide = nullptr;

Guide::Guide(const GuideSidecar &sidecar, const GuideTheme &theme, const Common::Array<GuidedPanel::Section> &sections)
	: _sidecar(sidecar), _theme(theme), _panel(theme), _host(Graphics::SidePanelHost::current()),
	  _domain(ConfMan.getActiveDomainName()), _open(false), _browsing(false),
	  _toggleRequested(false), _browseRequested(false), _noteDue(false), _startTime(g_system->getMillis(true)) {
	_panel.setSections(sections);
	updateFooter();

	// The keymap is only there for a game with a guide, so that these
	// buttons mean what they always did in any other
	Common::Keymap *keymap = new Common::Keymap(Common::Keymap::kKeymapTypeGlobal, kKeymapName, _("Guided Play"));
	Common::Action *action = new Common::Action("GUIDEDVIEW", _("Switch between Guided and Immersive Play"));
	action->setCustomBackendActionEvent(kToggleAction);
	action->addDefaultInputMapping("AUDIOFASTFORWARD");
	action->addDefaultInputMapping("JOY_LEFT_TRIGGER");
	action->addDefaultInputMapping("C+F6");
	keymap->addAction(action);
	g_system->getEventManager()->getKeymapper()->addGlobalKeymap(keymap);
	g_system->getEventManager()->getEventDispatcher()->registerObserver(this, 5, false);

	if (ConfMan.hasKey(kViewKey, _domain) && ConfMan.getBool(kViewKey, _domain)) {
		_open = true;
		_panel.update();
		_host->setSidePanelOpen(true, false);
	} else {
		_noteDue = !ConfMan.hasKey(kNotesKey, _domain) || ConfMan.getInt(kNotesKey, _domain) < kNotes;
	}
}

Guide::~Guide() {
	g_system->getEventManager()->getEventDispatcher()->unregisterObserver(this);
	g_system->getEventManager()->getKeymapper()->removeKeymap(kKeymapName);

	Graphics::SidePanelHost *host = Graphics::SidePanelHost::current();
	if (host) {
		host->setSidePanelNote(nullptr, 0);
		host->setSidePanelOpen(false, false);
	}
}

bool Guide::notifyEvent(const Common::Event &event) {
	if (event.customType != kToggleAction)
		return false;
	if (event.type != Common::EVENT_CUSTOM_BACKEND_ACTION_START && event.type != Common::EVENT_CUSTOM_BACKEND_ACTION_END)
		return false;

	// A menu keeps the screen as it is until it closes
	if (event.type == Common::EVENT_CUSTOM_BACKEND_ACTION_START && !g_gui.isActive())
		_toggleRequested = true;
	return true;
}

void Guide::poll() {
	// Not while a menu is up, or while the engine is paused for another reason
	if (_browsing || !g_engine || g_engine->isPaused() || g_gui.isActive())
		return;

	Graphics::SidePanelHost *host = Graphics::SidePanelHost::current();
	if (!host)
		return;
	if (host != _host) {
		// The game's options can replace the graphics backend
		_host = host;
		_panel.invalidate();
		_panel.update();
		_host->setSidePanelOpen(_open, false);
	}

	if (_toggleRequested) {
		_toggleRequested = false;
		setOpen(!_open);
	}

	if (_open)
		_panel.update();

	if (_noteDue && g_system->getMillis(true) - _startTime >= kNoteDelay) {
		_noteDue = false;
		showNote();
	}

	if (_browseRequested) {
		_browseRequested = false;
		if (_open)
			browse();
	}
}

void Guide::setOpen(bool open) {
	_open = open;
	_noteDue = false;
	_host->setSidePanelNote(nullptr, 0);
	if (open)
		_panel.update();
	_host->setSidePanelOpen(open, true);
	g_gui.playUiSound(open ? GuiManager::kUiSoundDrawerOpen : GuiManager::kUiSoundDrawerClose);

	ConfMan.setBool(kViewKey, open, _domain);
	ConfMan.flushToDisk();
}

void Guide::showNote() {
	GuidedPanel::showNote(_theme, _("Hold BACK, then choose Guided Play for help"), kNoteTime);
	ConfMan.setInt(kNotesKey, (ConfMan.hasKey(kNotesKey, _domain) ? ConfMan.getInt(kNotesKey, _domain) : 0) + 1, _domain);
	ConfMan.flushToDisk();
}

void Guide::updateFooter() {
	_panel.setFooter(_browsing ? _("BACK returns to the game") : _("Hold BACK to look closer"));
}

void Guide::browse() {
	Common::EventManager *eventMan = g_system->getEventManager();
	Common::Keymapper *keymapper = eventMan->getKeymapper();

	// The game waits, so that nothing happens to someone who is reading
	PauseToken pause = g_engine->pauseEngine();
	const bool cursorWasVisible = CursorMan.showMouse(false);
	keymapper->setEnabledKeymapType(Common::Keymap::kKeymapTypeGui);

	_browsing = true;
	_panel.setBrowsing(true);
	updateFooter();
	g_gui.playUiSound(GuiManager::kUiSoundTick);

	bool done = false;
	while (!done && !_toggleRequested && !eventMan->shouldQuit() && !eventMan->shouldReturnToLauncher()) {
		Common::Event event;
		while (!done && eventMan->pollEvent(event))
			done = handleBrowsing(event);
		_panel.update();
		g_system->updateScreen();
		g_system->delayMillis(10);
	}

	_browsing = false;
	_panel.setBrowsing(false);
	updateFooter();
	_panel.update();

	keymapper->setEnabledKeymapType(Common::Keymap::kKeymapTypeGame);
	CursorMan.showMouse(cursorWasVisible);
}

bool Guide::handleBrowsing(const Common::Event &event) {
	bool moved = false;
	switch (event.type) {
	case Common::EVENT_KEYUP:
		// Only now, so that the game doesn't get the button's release
		return event.kbd.keycode == Common::KEYCODE_ESCAPE;

	case Common::EVENT_KEYDOWN:
		switch (event.kbd.keycode) {
		case Common::KEYCODE_LEFT:
			moved = _panel.changeSection(-1);
			break;
		case Common::KEYCODE_RIGHT:
			moved = _panel.changeSection(1);
			break;
		case Common::KEYCODE_UP:
			moved = _panel.scroll(-1);
			break;
		case Common::KEYCODE_DOWN:
			moved = _panel.scroll(1);
			break;
		case Common::KEYCODE_ESCAPE:
			if (!event.kbdRepeat)
				g_gui.playUiSound(GuiManager::kUiSoundTick);
			return false;
		default:
			return false;
		}
		if (moved)
			g_gui.playUiSound(GuiManager::kUiSoundTick);
		else if (!event.kbdRepeat)
			g_gui.playUiSound(GuiManager::kUiSoundBonk);
		return false;

	case Common::EVENT_MAINMENU:
		// The menu doesn't open over a paused game. Leaving is the way there
		return true;

	default:
		return false;
	}
}

/** One tab for each kind of help the guide has. */
Common::Array<GuidedPanel::Section> makeSections(const GuideSidecar &sidecar) {
	Common::Array<GuidedPanel::Section> sections;

	// Until an engine can say which room the player is in, every room's
	// entries show. A tip only shows its first step, the nudge.
	GuidedPanel::Section section;
	section.title = _("Tips");
	for (uint i = 0; i < sidecar.tips.size(); i++) {
		GuidedPanel::Entry entry;
		entry.heading = sidecar.getRoomName(sidecar.tips[i].room);
		entry.text = sidecar.tips[i].steps[0];
		section.entries.push_back(entry);
	}
	if (!section.entries.empty())
		sections.push_back(section);

	section = GuidedPanel::Section();
	section.title = _("Map");
	for (uint i = 0; i < sidecar.mapAreas.size(); i++) {
		GuidedPanel::Entry entry;
		entry.text = sidecar.getRoomName(sidecar.mapAreas[i].room);
		section.entries.push_back(entry);
	}
	if (!section.entries.empty())
		sections.push_back(section);

	section = GuidedPanel::Section();
	section.title = _("Find");
	for (uint i = 0; i < sidecar.findIt.size() + sidecar.findItGameWide.size(); i++) {
		const bool inRoom = i < sidecar.findIt.size();
		const GuideObject &object = inRoom ? sidecar.findIt[i] : sidecar.findItGameWide[i - sidecar.findIt.size()];
		GuidedPanel::Entry entry;
		entry.heading = sidecar.getRoomName(object.room);
		entry.text = object.label;
		section.entries.push_back(entry);
	}
	if (!section.entries.empty())
		sections.push_back(section);

	section = GuidedPanel::Section();
	section.title = _("Facts");
	for (uint i = 0; i < sidecar.facts.size(); i++) {
		GuidedPanel::Entry entry;
		entry.heading = sidecar.getRoomName(sidecar.facts[i].room);
		entry.text = sidecar.facts[i].text;
		section.entries.push_back(entry);
	}
	if (!section.entries.empty())
		sections.push_back(section);

	return sections;
}

/** Read a series' colors. Any problem gives the launcher's. */
GuideTheme loadTheme(const Common::String &name) {
	GuideTheme theme;
	if (name == "default")
		return theme;

	const Common::String fileName = "guides/themes/" + name + ".json";
	Common::String contents, error;
	if (!readGuideFile(fileName, contents))
		warning("Guided Play: no theme %s, using the default", fileName.c_str());
	else if (!theme.parse(contents, error))
		warning("Guided Play: %s is bad, using the default theme: %s", fileName.c_str(), error.c_str());
	return theme;
}

void loadHeader(const GuideTheme &theme, Guide &guide) {
#ifdef USE_PNG
	if (theme.header.empty())
		return;
	const Common::String fileName = "guides/themes/" + theme.header;
	Common::ScopedPtr<Common::SeekableReadStream> stream(openGuideFile(fileName));
	Image::PNGDecoder decoder;
	if (stream && decoder.loadStream(*stream) && decoder.getSurface()) {
		Graphics::Surface *picture = decoder.getSurface()->convertTo(Graphics::PixelFormat::createFormatRGBA32(), decoder.getPalette().data(), decoder.getPalette().size());
		guide.setHeader(*picture);
		picture->free();
		delete picture;
	} else {
		warning("Guided Play: can't read %s", fileName.c_str());
	}
#endif
}

} // End of anonymous namespace

void GuidedPlay::startGame() {
	endGame();

	const Common::String engine = ConfMan.get("engineid"), gameId = ConfMan.get("gameid");
	if (!isPlainGuideName(engine) || !isPlainGuideName(gameId))
		return;

	const Common::String fileName = "guides/" + engine + "-" + gameId + ".json";
	Common::String contents, error;
	if (!readGuideFile(fileName, contents))
		return;

	const Graphics::SidePanelHost *host = Graphics::SidePanelHost::current();
	if (!host || host->getSidePanelRect().isEmpty()) {
		debug(1, "Guided Play: this screen has no room for %s", fileName.c_str());
		return;
	}

	GuideSidecar sidecar;
	if (!sidecar.parse(contents, error) || !matchesGame(sidecar, error)) {
		warning("Guided Play: %s isn't used: %s", fileName.c_str(), error.c_str());
		return;
	}

	const Common::Array<GuidedPanel::Section> sections = makeSections(sidecar);
	if (sections.empty()) {
		warning("Guided Play: %s isn't used: there is nothing in it to show", fileName.c_str());
		return;
	}

	const GuideTheme theme = loadTheme(sidecar.theme);
	debug(1, "Guided Play: using %s", fileName.c_str());
	s_guide = new Guide(sidecar, theme, sections);
	loadHeader(theme, *s_guide);
	s_guide->prepare();
}

void GuidedPlay::endGame() {
	delete s_guide;
	s_guide = nullptr;
}

void GuidedPlay::poll() {
	if (s_guide)
		s_guide->poll();
}

bool GuidedPlay::isOffered() {
	return s_guide != nullptr;
}

bool GuidedPlay::isOpen() {
	return s_guide && s_guide->isOpen();
}

void GuidedPlay::requestToggle() {
	if (s_guide)
		s_guide->requestToggle();
}

void GuidedPlay::requestBrowse() {
	if (s_guide)
		s_guide->requestBrowse();
}

} // End of namespace GUI
