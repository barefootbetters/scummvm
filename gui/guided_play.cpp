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
#include "common/savefile.h"
#include "common/stream.h"
#include "common/system.h"
#include "common/textconsole.h"
#include "common/translation.h"

#include "engines/engine.h"

#include "graphics/cursorman.h"
#include "graphics/font.h"
#include "graphics/side_panel.h"

#include "gui/guide_tips.h"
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
static const int kMapNameSize = 22;
static const int kScrollLines = 3;
static const int kEntryGap = 18;
static const int kPartGap = 12;

GuidedPanel::GuidedPanel(const GuideTheme &theme)
	: _theme(theme), _section(0), _browsing(false), _dirty(true), _firstLine(0), _lastFirstLine(0),
	  _endLine(0), _lineHeight(0), _selected(0), _showSelected(false) {
}

void GuidedPanel::setSections(const Common::Array<Section> &sections) {
	_sections = sections;
	if (_section >= _sections.size()) {
		_section = 0;
		resetPosition();
	} else if (!isMap() && _selected >= _sections[_section].entries.size()) {
		_selected = 0;
	}
	_dirty = true;
}

void GuidedPanel::setMap(const Common::Point &size, const Common::Array<GuideMapView::Area> &areas) {
	_map.setMap(size, areas);
	_dirty = true;
}

void GuidedPanel::resetPosition() {
	_firstLine = 0;
	_selected = isMap() ? MAX(0, _map.getHere()) : 0;
	_showSelected = false;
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
	resetPosition();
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

bool GuidedPanel::move(int direction) {
	if (isMap()) {
		const int area = (int)_selected + direction;
		if (area < 0 || area >= (int)_map.getAreas().size())
			return false;
		_selected = area;
		_dirty = true;
		return true;
	}

	if (_section >= _sections.size() || !_sections[_section].selectable)
		return scroll(direction);

	// Read all of an entry before going on to the next
	uint first, end;
	getSelectedLines(first, end);
	if (direction > 0 ? end > _endLine : first < _firstLine)
		return scroll(direction);

	const int selected = (int)_selected + direction;
	if (selected < 0 || selected >= (int)_sections[_section].entries.size())
		return scroll(direction);

	_selected = selected;
	showSelected();
	return true;
}

int GuidedPanel::getLinesHeight(uint first, uint end) const {
	const float scale = _picture.h / (float)kDesignHeight;
	int height = 0;
	for (uint i = first; i < end; i++)
		height += _lineHeight + (i > first ? (int)(_lines[i].gap * scale) : 0);
	return height;
}

void GuidedPanel::getSelectedLines(uint &first, uint &end) const {
	first = 0;
	while (first < _lines.size() && _lines[first].entry != _selected)
		first++;
	end = first;
	while (end < _lines.size() && _lines[end].entry == _selected)
		end++;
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
		const Entry &entry = entries[i];
		const uint parts = entry.texts.size() + 2;
		bool started = false;
		for (uint part = 0; part < parts; part++) {
			const Line::Kind kind = part == 0 ? Line::kHeading : part == parts - 1 ? Line::kPrompt : Line::kText;
			const Common::U32String &text = kind == Line::kHeading ? entry.heading : kind == Line::kPrompt ? entry.prompt : entry.texts[part - 1];
			if (text.empty())
				continue;

			Common::Array<Common::U32String> wrapped;
			font->wordWrapText(text, width, wrapped);
			for (uint j = 0; j < wrapped.size(); j++) {
				Line line;
				line.text = wrapped[j];
				line.kind = kind;
				line.entry = i;
				line.gap = 0;
				if (j == 0 && !started)
					line.gap = i > 0 ? kEntryGap : 0;
				else if (j == 0 && (part > 1 || kind == Line::kPrompt))
					line.gap = kPartGap;
				_lines.push_back(line);
				started = true;
			}
		}
	}
}

bool GuidedPanel::animate() {
	if (!isMap() || !_map.isOpening() || _dirty) {
		_map.stop();
		return false;
	}

	const bool gone = _map.animate(_picture, _theme);
	Graphics::SidePanelHost *host = Graphics::SidePanelHost::current();
	if (host)
		host->setSidePanelPicture(_picture.rawSurface());
	return gone;
}

void GuidedPanel::drawMap(Common::Rect area, float scale) {
	const Graphics::Font *body = g_gui.theme()->getFontAtSize(ThemeEngine::kFontStyleBold, (int)(kBodySize * scale + 0.5f));
	const Graphics::Font *names = g_gui.theme()->getFontAtSize(ThemeEngine::kFontStyleBold, (int)(kMapNameSize * scale + 0.5f));
	const int lineHeight = body->getFontHeight() + (int)(4 * scale);
	const int gap = (int)(kPartGap * scale);

	// Three lines at least are left for the words below
	const Common::Point size = _map.getFit(area.width(), area.height() - gap - 3 * lineHeight);
	const Common::Rect rect(Common::Point(area.left + (area.width() - size.x) / 2, area.top), size.x, size.y);
	const int shown = _browsing ? (int)_selected : _map.getHere();
	_map.draw(_picture, rect, _theme, *names, _browsing ? shown : -1, scale);
	area.top = rect.bottom + gap;

	if (shown < 0 || shown >= (int)_map.getAreas().size())
		return;
	const GuideMapView::Area &chosen = _map.getAreas()[shown];
	Common::Array<Common::U32String> lines;
	body->wordWrapText(chosen.name.empty() ? _("Not visited yet") : chosen.name, area.width(), lines);
	const uint nameLines = lines.size();
	if (chosen.state.here)
		lines.push_back(_("You are here"));
	else if (chosen.state.locked)
		lines.push_back(_("Locked"));
	for (uint i = 0; i < lines.size() && area.top + lineHeight <= area.bottom; i++, area.top += lineHeight) {
		body->drawString(&_picture, lines[i], area.left, area.top, area.width(),
			toPixel(_picture, i < nameLines ? _theme.heading : _theme.text), Graphics::kTextAlignCenter);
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

	if (isMap()) {
		_lines.clear();
		_firstLine = _lastFirstLine = _endLine = 0;
		drawMap(area, scale);
		return;
	}

	// The section. Room is always left for a scroll bar, so that the text
	// doesn't wrap differently once there is one.
	const int barWidth = MAX(2, (int)(6 * scale));
	const int textWidth = area.width() - barWidth - gap;
	wrapSection(textWidth);

	_lineHeight = body->getFontHeight() + (int)(4 * scale);

	// The last line to scroll to is the first from which the rest fits
	_lastFirstLine = _lines.size();
	while (_lastFirstLine > 0 && getLinesHeight(_lastFirstLine - 1, _lines.size()) <= area.height())
		_lastFirstLine--;

	const bool selectable = _section < _sections.size() && _sections[_section].selectable;
	uint selectedFirst = 0, selectedEnd = 0;
	if (selectable)
		getSelectedLines(selectedFirst, selectedEnd);
	if (_showSelected && selectable) {
		while (_firstLine < selectedFirst && getLinesHeight(_firstLine, selectedEnd) > area.height())
			_firstLine++;
		_firstLine = MIN(_firstLine, selectedFirst);
	}
	_showSelected = false;
	_firstLine = MIN(_firstLine, _lastFirstLine);

	int y = area.top;
	for (_endLine = _firstLine; _endLine < _lines.size(); _endLine++) {
		const Line &line = _lines[_endLine];
		if (_endLine > _firstLine)
			y += (int)(line.gap * scale);
		if (y + _lineHeight > area.bottom)
			break;

		const bool selected = _browsing && selectable && line.entry == _selected;
		if (selected) {
			// A bar beside the entry that OK is for
			const int bar = MAX(2, (int)(5 * scale));
			_picture.fillRect(Common::Rect(area.left - padding / 2, y, area.left - padding / 2 + bar, y + _lineHeight), focus);
		}

		GuideTheme::Color color = line.kind == Line::kHeading ? _theme.heading : _theme.text;
		if (line.kind == Line::kPrompt) {
			color = selected ? _theme.focusText : _theme.tabText;
			_picture.fillRect(Common::Rect(area.left, y, area.left + textWidth, y + _lineHeight), selected ? focus : toPixel(_picture, _theme.tab));
		}
		body->drawString(&_picture, line.text, area.left, y, textWidth, toPixel(_picture, color),
			line.kind == Line::kPrompt ? Graphics::kTextAlignCenter : Graphics::kTextAlignLeft);
		y += _lineHeight;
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

/** How often to ask the game where the player is. */
const uint32 kLookInterval = 250;

/** Longer than a held button takes to start repeating. */
const uint32 kMenuPressTime = 600;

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

/** One tab for each kind of help the guide has. */
Common::Array<GuidedPanel::Section> makeSections(const GuideSidecar &sidecar, const GuideTips &tips, bool browsing) {
	Common::Array<GuidedPanel::Section> sections;

	GuidedPanel::Section section;
	section.title = _("Tips");
	section.selectable = true;
	const Common::Array<uint> &visible = tips.getVisible();
	for (uint i = 0; i < visible.size(); i++) {
		const GuideTip &tip = sidecar.tips[visible[i]];
		GuidedPanel::Entry entry;
		if (i == 0 || sidecar.tips[visible[i - 1]].room != tip.room)
			entry.heading = sidecar.getRoomName(tip.room);
		const uint shown = tips.getShownSteps(visible[i]);
		for (uint j = 0; j < shown; j++)
			entry.texts.push_back(tip.steps[j]);
		if (tips.hasMoreSteps(visible[i])) {
			// OK is only the panel's while it is being looked at
			if (!browsing)
				entry.prompt = shown == 0 ? _("A hint is waiting") : _("More help is waiting");
			else
				entry.prompt = shown == 0 ? _("OK: a little hint") : shown == 1 ? _("OK: a bigger hint") : _("OK: the answer");
		}
		section.entries.push_back(entry);
	}
	if (section.entries.empty() && !sidecar.tips.empty()) {
		// The tab stays, or the others would jump around from room to room
		GuidedPanel::Entry entry;
		entry.heading = sidecar.getRoomName(tips.getRoom());
		entry.texts.push_back(_("No tips here right now."));
		section.entries.push_back(entry);
	}
	if (!section.entries.empty())
		sections.push_back(section);

	section = GuidedPanel::Section();
	section.title = _("Map");
	section.map = true;
	if (!sidecar.mapAreas.empty())
		sections.push_back(section);

	section = GuidedPanel::Section();
	section.title = _("Find");
	for (uint i = 0; i < sidecar.findIt.size() + sidecar.findItGameWide.size(); i++) {
		const bool inRoom = i < sidecar.findIt.size();
		const GuideObject &object = inRoom ? sidecar.findIt[i] : sidecar.findItGameWide[i - sidecar.findIt.size()];
		GuidedPanel::Entry entry;
		entry.heading = sidecar.getRoomName(object.room);
		entry.texts.push_back(object.label);
		section.entries.push_back(entry);
	}
	if (!section.entries.empty())
		sections.push_back(section);

	section = GuidedPanel::Section();
	section.title = _("Facts");
	for (uint i = 0; i < sidecar.facts.size(); i++) {
		GuidedPanel::Entry entry;
		entry.heading = sidecar.getRoomName(sidecar.facts[i].room);
		entry.texts.push_back(sidecar.facts[i].text);
		section.entries.push_back(entry);
	}
	if (!section.entries.empty())
		sections.push_back(section);

	return sections;
}

#ifndef RELEASE_BUILD
/**
 * Stands in for the game in a test: a text file with the room and any flags,
 * a "name=value" on each line. It can be changed while the game runs.
 */
class TestGuideSource : public GuideSource {
public:
	explicit TestGuideSource(const Common::Path &path) {
		Common::ScopedPtr<Common::SeekableReadStream> stream(Common::FSNode(path).createReadStream());
		while (stream && !stream->eos() && !stream->err()) {
			const Common::String line = stream->readLine();
			const uint split = line.findFirstOf('=');
			if (split == Common::String::npos)
				continue;
			if (line.substr(0, split) == "room")
				_room = line.substr(split + 1);
			else
				_values[line.substr(0, split)] = atoi(line.c_str() + split + 1);
		}
	}

	Common::String getRoom() const override { return _room; }

	bool getValue(const Common::String &name, int &value) const override {
		if (!_values.contains(name))
			return false;
		value = _values[name];
		return true;
	}

private:
	Common::String _room;
	Common::HashMap<Common::String, int> _values;
};
#endif

/**
 * Ask the running game. No engine can say which room it is in yet, so there
 * is only the test's.
 */
GuideSource *createGuideSource() {
#ifndef RELEASE_BUILD
	if (ConfMan.hasKey("guided_test_file"))
		return new TestGuideSource(ConfMan.getPath("guided_test_file"));
#endif
	return nullptr;
}

/** The map's areas as the player may see them. */
Common::Array<GuideMapView::Area> makeMapAreas(const GuideSidecar &sidecar, const GuideMap &map) {
	Common::Array<GuideMapView::Area> areas;
	for (uint i = 0; i < sidecar.mapAreas.size(); i++) {
		GuideMapView::Area area;
		area.shape = sidecar.mapAreas[i].shape;
		area.state = map.getAreas()[i];
		if (area.state.visited)
			area.name = sidecar.getRoomName(sidecar.mapAreas[i].room);
		areas.push_back(area);
	}
	return areas;
}

class Guide : public Common::EventObserver {
public:
	Guide(const GuideSidecar &sidecar, const GuideTheme &theme);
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
	void pressOK();
	void askForStep();
	void followGame();
	void updatePanel();
	void animatePanel();
	void loadProgress();
	void saveProgress();
	void showNote();

	const GuideSidecar _sidecar;
	GuideTips _tips;
	GuideMap _map;
	GuideProgress _progress;
	uint32 _lastLook;
	bool _okDown;
	uint32 _browseTime;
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

Guide::Guide(const GuideSidecar &sidecar, const GuideTheme &theme)
	: _sidecar(sidecar), _tips(_sidecar), _map(_sidecar), _lastLook(0), _okDown(false), _browseTime(0), _theme(theme), _panel(theme), _host(Graphics::SidePanelHost::current()),
	  _domain(ConfMan.getActiveDomainName()), _open(false), _browsing(false),
	  _toggleRequested(false), _browseRequested(false), _noteDue(false), _startTime(g_system->getMillis(true)) {
	loadProgress();
	_map.update(nullptr, _progress);
	updatePanel();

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

	followGame();

	if (_toggleRequested) {
		_toggleRequested = false;
		setOpen(!_open);
	}

	if (_open) {
		_panel.update();
		animatePanel();
	}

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
	_panel.stopAnimation();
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

void Guide::followGame() {
	const uint32 now = g_system->getMillis(true);
	if (_lastLook && now - _lastLook < kLookInterval)
		return;
	_lastLook = now;

	const Common::String room = _tips.getRoom();
	Common::ScopedPtr<GuideSource> source(createGuideSource());
	bool changed = _tips.update(source.get());
	const bool moved = _tips.getRoom() != room;
	if (moved && !_sidecar.getRoomName(_tips.getRoom()).empty() && _progress.visit(_tips.getRoom()))
		saveProgress();
	changed |= _map.update(source.get(), _progress);

	if (changed)
		updatePanel();
	if (moved)
		_panel.resetPosition();
}

void Guide::animatePanel() {
	if (!_panel.animate())
		return;

	// Each lock comes off once, however often the game is played
	for (uint i = 0; i < _map.getAreas().size(); i++) {
		if (_map.getAreas()[i].opening)
			_progress.open(_sidecar.mapAreas[i].room);
	}
	saveProgress();
	Common::ScopedPtr<GuideSource> source(createGuideSource());
	_map.update(source.get(), _progress);
	updatePanel();
}

/** A file of its own beside the game's saves, whose names it can't be taken for. */
static Common::String getProgressFile(const Common::String &domain) {
	return "guided-play-" + domain + ".json";
}

void Guide::loadProgress() {
	Common::ScopedPtr<Common::InSaveFile> file(g_system->getSavefileManager()->openForLoading(getProgressFile(_domain)));
	if (!file)
		return;
	const uint size = MIN<int64>(file->size(), GuideSidecar::kMaxSize);
	Common::Array<char> data(size);
	if (!size || file->read(data.data(), size) != size || !_progress.parse(Common::String(data.data(), size)))
		warning("Guided Play: %s can't be read, so the rooms visited start again", getProgressFile(_domain).c_str());
}

void Guide::saveProgress() {
	Common::ScopedPtr<Common::OutSaveFile> file(g_system->getSavefileManager()->openForSaving(getProgressFile(_domain), false));
	if (file) {
		file->writeString(_progress.write());
		file->finalize();
	}
	if (!file || file->err())
		warning("Guided Play: can't save %s", getProgressFile(_domain).c_str());
}

/**
 * OK, from a remote or a controller. A held button can come as many presses,
 * and one press may only ever give away one step. That goes for the press
 * that chose this in the menu as well, if it is still down.
 */
void Guide::pressOK() {
	const bool held = _okDown || g_system->getMillis(true) - _browseTime < kMenuPressTime;
	_okDown = true;
	if (!held)
		askForStep();
}

void Guide::askForStep() {
	// The tips are the first section, and nothing in the others can be asked for
	const Common::Array<uint> &visible = _tips.getVisible();
	const bool shown = _panel.getSection() == 0 && !_sidecar.tips.empty() && _panel.getSelected() < visible.size() &&
		_tips.showNextStep(visible[_panel.getSelected()]);
	if (shown) {
		updatePanel();
		_panel.showSelected();
	}
	g_gui.playUiSound(shown ? GuiManager::kUiSoundTick : GuiManager::kUiSoundBonk);
}

void Guide::updatePanel() {
	_panel.setMap(_sidecar.mapSize, makeMapAreas(_sidecar, _map));
	_panel.setSections(makeSections(_sidecar, _tips, _browsing));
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
	_okDown = false;
	_browseTime = g_system->getMillis(true);
	_panel.setBrowsing(true);
	updatePanel();
	g_gui.playUiSound(GuiManager::kUiSoundTick);

	bool done = false;
	while (!done && !_toggleRequested && !eventMan->shouldQuit() && !eventMan->shouldReturnToLauncher()) {
		Common::Event event;
		while (!done && eventMan->pollEvent(event))
			done = handleBrowsing(event);
		_panel.update();
		animatePanel();
		g_system->updateScreen();
		g_system->delayMillis(10);
	}

	_browsing = false;
	_panel.setBrowsing(false);
	updatePanel();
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
			moved = _panel.move(-1);
			break;
		case Common::KEYCODE_DOWN:
			moved = _panel.move(1);
			break;
		case Common::KEYCODE_RETURN:
		case Common::KEYCODE_KP_ENTER:
			if (!event.kbdRepeat)
				askForStep();
			return false;
		case Common::KEYCODE_ESCAPE:
			if (!event.kbdRepeat)
				g_gui.playUiSound(GuiManager::kUiSoundTick);
			return false;
		default:
			return false;
		}
		// The next key needs to know what is in view
		_panel.update();
		if (moved)
			g_gui.playUiSound(GuiManager::kUiSoundTick);
		else if (!event.kbdRepeat)
			g_gui.playUiSound(GuiManager::kUiSoundBonk);
		return false;

	case Common::EVENT_CUSTOM_ENGINE_ACTION_START:
		// OK on a TV. Elsewhere a controller's button is a click
		if (event.customType == kActionSelect)
			pressOK();
		return false;

	case Common::EVENT_LBUTTONDOWN:
		pressOK();
		return false;

	case Common::EVENT_CUSTOM_ENGINE_ACTION_END:
	case Common::EVENT_LBUTTONUP:
		_okDown = false;
		return false;

	case Common::EVENT_MAINMENU:
		// The menu doesn't open over a paused game. Leaving is the way there
		return true;

	default:
		return false;
	}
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

	if (makeSections(sidecar, GuideTips(sidecar), false).empty()) {
		warning("Guided Play: %s isn't used: there is nothing in it to show", fileName.c_str());
		return;
	}

	const GuideTheme theme = loadTheme(sidecar.theme);
	debug(1, "Guided Play: using %s", fileName.c_str());
	s_guide = new Guide(sidecar, theme);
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
