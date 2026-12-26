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

#include "gui/guide_goals.h"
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
static const int kMarkSize = 34;
static const int kMarkGap = 12;
static const int kStopwatchHeight = 56;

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

const GuidedPanel::Entry *GuidedPanel::getSelectedEntry() const {
	if (_section >= _sections.size() || isMap() || !_sections[_section].selectable || _selected >= _sections[_section].entries.size())
		return nullptr;
	return &_sections[_section].entries[_selected];
}

void GuidedPanel::setStopwatch(const Common::U32String &time) {
	if (_stopwatch == time)
		return;
	const bool redraw = _dirty || _stopwatch.empty() || time.empty() || _stopwatchRect.isEmpty();
	_stopwatch = time;
	if (redraw) {
		_dirty = true;
		return;
	}

	// Only the time changed, and drawing all of the panel each second would
	// cost the game a frame
	const float scale = _picture.h / (float)kDesignHeight;
	drawGuideStopwatch(_picture, _stopwatchRect, _stopwatch, _theme, (int)(kBodySize * scale + 0.5f));
	Graphics::SidePanelHost *host = Graphics::SidePanelHost::current();
	if (host)
		host->setSidePanelPicture(_picture.rawSurface());
}

void GuidedPanel::showBubble(const Common::U32String &heading, const Common::U32String &text) {
	_bubble.show(heading, text);
	_dirty = true;
}

void GuidedPanel::hideBubble() {
	if (_bubble.isShown()) {
		_bubble.hide();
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

void GuidedPanel::wrapSection(int width) {
	_lines.clear();
	if (_section >= _sections.size())
		return;

	const float scale = _picture.h / (float)kDesignHeight;
	const Graphics::Font *font = g_gui.theme()->getFontAtSize(ThemeEngine::kFontStyleBold, (int)(kBodySize * scale + 0.5f));
	const Common::Array<Entry> &entries = _sections[_section].entries;
	for (uint i = 0; i < entries.size(); i++) {
		const Entry &entry = entries[i];
		const bool marked = entry.mark != Entry::kNoMark;
		const uint parts = entry.texts.size() + 2;
		bool started = false;
		for (uint part = 0; part < parts; part++) {
			const Line::Kind kind = part == 0 ? Line::kHeading : part == parts - 1 ? Line::kPrompt : Line::kText;
			const Common::U32String &text = kind == Line::kHeading ? entry.heading : kind == Line::kPrompt ? entry.prompt : entry.texts[part - 1];
			if (text.empty())
				continue;

			Common::Array<Common::U32String> wrapped;
			font->wordWrapText(text, marked ? width - (int)((kMarkSize + kMarkGap) * scale) : width, wrapped);
			for (uint j = 0; j < wrapped.size(); j++) {
				Line line;
				line.text = wrapped[j];
				line.kind = kind;
				line.entry = i;
				line.mark = started ? Entry::kNoMark : entry.mark;
				line.indented = marked;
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
	const bool opening = isMap() && _map.isOpening() && !_dirty;
	if (!opening)
		_map.stop();
	if (_dirty)
		return false;

	const bool gone = opening && _map.animate(_picture, _theme);
	const bool popping = _bubble.animate(_picture, _theme);
	Graphics::SidePanelHost *host = Graphics::SidePanelHost::current();
	if (host && (opening || popping))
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
			toGuidePixel(_picture, i < nameLines ? _theme.heading : _theme.text), Graphics::kTextAlignCenter);
	}
}

void GuidedPanel::draw(int width, int height) {
	const float scale = height / (float)kDesignHeight;
	const int padding = (int)(kPadding * scale);
	const int arc = (int)(12 * scale);
	ThemeEngine *theme = g_gui.theme();
	const Graphics::Font *small = theme->getFontAtSize(ThemeEngine::kFontStyleBold, (int)(kSmallSize * scale + 0.5f));

	if (_picture.w != width || _picture.h != height || !_picture.format.bytesPerPixel)
		_picture.create(width, height, Graphics::PixelFormat::createFormatRGBA32());

	const uint32 focus = toGuidePixel(_picture, _theme.focus);
	_picture.clear(0);

	// The frame shows whose the arrows are
	const int frame = MAX(1, (int)((_browsing ? 6 : 2) * scale));
	Common::Rect area(width, height);
	_picture.drawRoundRect(area, arc, _browsing ? focus : toGuidePixel(_picture, _theme.border), true);
	area.grow(-frame);
	_picture.drawRoundRect(area, arc, toGuidePixel(_picture, _theme.panel), true);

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
	// Each is as wide as its word, and they share what is left
	int spare = area.width() - gap * (tabs - 1), tabLeft = area.left;
	for (int i = 0; i < tabs; i++)
		spare -= small->getStringWidth(_sections[i].title);
	for (int i = 0; i < tabs; i++) {
		const int tabWidth = small->getStringWidth(_sections[i].title) + spare / tabs;
		const Common::Rect tab(Common::Point(tabLeft, area.top), tabWidth, tabHeight);
		tabLeft += tabWidth + gap;
		const bool chosen = i == (int)_section;
		const GuideTheme::Color &background = chosen ? (_browsing ? _theme.focus : _theme.tab) : _theme.panel;
		const GuideTheme::Color &text = chosen ? (_browsing ? _theme.focusText : _theme.tabText) : _theme.heading;
		if (chosen)
			_picture.drawRoundRect(tab, arc, toGuidePixel(_picture, background), true);
		small->drawString(&_picture, _sections[i].title, tab.left, tab.top + (tab.height() - small->getFontHeight()) / 2,
			tab.width(), toGuidePixel(_picture, text), Graphics::kTextAlignCenter, 0, true);
	}
	area.top += tabHeight + gap;
	_picture.fillRect(Common::Rect(area.left, area.top, area.right, area.top + MAX(1, (int)(2 * scale))), toGuidePixel(_picture, _theme.border));
	area.top += padding;

	// The line at the bottom
	if (!_footer.empty()) {
		Common::Array<Common::U32String> lines;
		small->wordWrapText(_footer, area.width(), lines);
		area.bottom -= lines.size() * small->getFontHeight();
		for (uint i = 0; i < lines.size(); i++) {
			small->drawString(&_picture, lines[i], area.left, area.bottom + i * small->getFontHeight(), area.width(),
				toGuidePixel(_picture, _theme.heading), Graphics::kTextAlignCenter);
		}
		area.bottom -= padding / 2;
	}

	const int bodySize = (int)(kBodySize * scale + 0.5f);
	_stopwatchRect = Common::Rect();
	if (!_stopwatch.empty()) {
		_stopwatchRect = Common::Rect(area.left, area.bottom - (int)(kStopwatchHeight * scale), area.right, area.bottom);
		drawGuideStopwatch(_picture, _stopwatchRect, _stopwatch, _theme, bodySize);
		area.bottom = _stopwatchRect.top - padding / 2;
	}

	// The bubble gets a place of its own, so that it never covers the text
	Common::Rect bubble;
	if (_bubble.isShown()) {
		bubble = Common::Rect(area.left, area.bottom - _bubble.getHeight(area.width(), area.height() * 2 / 3, scale, bodySize), area.right, area.bottom);
		area.bottom = bubble.top - padding / 2;
	}

	if (isMap()) {
		_lines.clear();
		_firstLine = _lastFirstLine = _endLine = 0;
		drawMap(area, scale);
	} else {
		drawSection(area, scale);
	}

	if (!bubble.isEmpty())
		_bubble.draw(_picture, bubble, _theme);
}

void GuidedPanel::drawSection(const Common::Rect &area, float scale) {
	const Graphics::Font *body = g_gui.theme()->getFontAtSize(ThemeEngine::kFontStyleBold, (int)(kBodySize * scale + 0.5f));
	const int padding = (int)(kPadding * scale), gap = (int)(kTabGap * scale);
	const int markSize = (int)(kMarkSize * scale), indent = (int)((kMarkSize + kMarkGap) * scale);
	const uint32 focus = toGuidePixel(_picture, _theme.focus);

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

		if (line.mark != Entry::kNoMark) {
			const Common::Rect mark(Common::Point(area.left, y + (_lineHeight - markSize) / 2), markSize, markSize);
			if (line.mark == Entry::kUnticked || line.mark == Entry::kTicked)
				drawGuideTickBox(_picture, mark, line.mark == Entry::kTicked, _theme);
			else
				drawGuideMedal(_picture, mark, line.mark == Entry::kMedal, _theme);
		}

		const int left = area.left + (line.indented ? indent : 0);
		GuideTheme::Color color = line.kind == Line::kHeading ? _theme.heading : _theme.text;
		if (line.kind == Line::kPrompt) {
			color = selected ? _theme.focusText : _theme.tabText;
			_picture.fillRect(Common::Rect(left, y, area.left + textWidth, y + _lineHeight), selected ? focus : toGuidePixel(_picture, _theme.tab));
		}
		body->drawString(&_picture, line.text, left, y, area.left + textWidth - left, toGuidePixel(_picture, color),
			line.kind == Line::kPrompt ? Graphics::kTextAlignCenter : Graphics::kTextAlignLeft);
		y += _lineHeight;
	}

	if (_lastFirstLine > 0) {
		const int left = area.right - barWidth;
		const int barHeight = MAX<int>(area.height() * (_lines.size() - _lastFirstLine) / _lines.size(), barWidth * 4);
		const int top = area.top + (area.height() - barHeight) * _firstLine / _lastFirstLine;
		_picture.fillRect(Common::Rect(left, area.top, area.right, area.bottom), toGuidePixel(_picture, _theme.tab));
		_picture.fillRect(Common::Rect(left, top, area.right, top + barHeight), toGuidePixel(_picture, _theme.heading));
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
	note.drawRoundRect(plate, padding / 2, toGuidePixel(note, theme.border), true);
	plate.grow(-MAX(1, (int)(2 * scale)));
	note.drawRoundRect(plate, padding / 2, toGuidePixel(note, theme.panel), true);
	font->drawString(&note, text, 0, padding / 2, note.w, toGuidePixel(note, theme.text), Graphics::kTextAlignCenter);
	host->setSidePanelNote(&note.rawSurface(), milliseconds);
}

//
// The guide of the running game
//

namespace {

const char *const kKeymapName = "guided-play";
const char *const kViewKey = "guided_play";
const char *const kNotesKey = "guided_play_notes";
const char *const kFactsKey = "guided_play_facts";
const char *const kSpeedPlayKey = "guided_play_speed";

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

/** How long a bubble stays: long enough for a child to read it. */
const uint32 kBubbleTime = 5000;
const uint32 kLetterTime = 90;
const uint32 kLongestBubbleTime = 25000;
/** With another one waiting */
const uint32 kShortBubbleTime = 4000;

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

#ifndef RELEASE_BUILD
/**
 * Stands in for the game in a test: a text file with the room and any flags,
 * a "name=value" on each line. It can be changed while the game runs. A new
 * number for newGames, loadedGames or finishedGames tells of that event.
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
			if (line.substr(0, split) == "originX")
				_origin.x = atoi(line.c_str() + split + 1);
			else if (line.substr(0, split) == "originY")
				_origin.y = atoi(line.c_str() + split + 1);
			else if (line.substr(0, split) == "room")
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

	Common::Point getViewOrigin() const override { return _origin; }

private:
	Common::String _room;
	Common::Point _origin;
	Common::HashMap<Common::String, int> _values;
};
#endif

/** Asks the running game, through the guide functions of its engine. */
class EngineGuideSource : public GuideSource {
public:
	Common::String getRoom() const override { return g_engine->getGuideRoom(); }
	bool getValue(const Common::String &name, int &value) const override { return g_engine->getGuideValue(name, value); }
	Common::Point getViewOrigin() const override { return g_engine->getGuideViewOrigin(); }
};

/** The running game, or a test's stand-in for it. */
GuideSource *createGuideSource() {
#ifndef RELEASE_BUILD
	if (ConfMan.hasKey("guided_test_file"))
		return new TestGuideSource(ConfMan.getPath("guided_test_file"));
#endif
	return g_engine ? new EngineGuideSource() : nullptr;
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
	void notifyGame(GuidedPlay::GameEvent event);

private:
	/** Something to say in a bubble */
	struct News {
		enum Kind {
			kFact,
			kFound,
			kOther
		} kind;
		Common::U32String heading;
		Common::U32String text;
	};

	/** Whether the game goes on, with nothing in front of it. */
	bool isPlaying() const;

	Common::Array<GuidedPanel::Section> makeSections() const;
	GuidedPanel::Section makeTips() const;
	GuidedPanel::Section makeObjects() const;
	GuidedPanel::Section makeFacts() const;
	GuidedPanel::Section makeGoals() const;

	bool isOn(const char *key, bool standard) const;
	void toggle(const char *key, bool standard);

	void lookAtClicks();
	void lookForFlags(const GuideSource &source);
	void find(const GuideObject &object);
	void checkBadges(const GuideFinish *finish);
	void tell(News::Kind kind, const Common::U32String &heading, const Common::U32String &text);
	void updateBubble();
	void dropBubble();

	void setOpen(bool open);
	void browse();
	bool handleBrowsing(const Common::Event &event);
	void pressOK();
	void doAction();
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
	GuideStopwatch _stopwatch;
	GuideFactFeed _facts;
	Common::Array<Common::Point> _clicks;
	Common::Array<News> _news;
	/** What the bubble says, while there is one */
	News _bubble;
	uint32 _bubbleStart;
#ifndef RELEASE_BUILD
	Common::Array<int> _testEvents;
#endif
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
	: _sidecar(sidecar), _tips(_sidecar), _map(_sidecar), _facts(_sidecar), _bubbleStart(0), _lastLook(0), _okDown(false), _browseTime(0), _theme(theme), _panel(theme), _host(Graphics::SidePanelHost::current()),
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

bool Guide::isPlaying() const {
	return !_browsing && g_engine && !g_engine->isPaused() && !g_gui.isActive();
}

bool Guide::notifyEvent(const Common::Event &event) {
	// A click only counts as looking for something while the list is there to
	// see. The game always gets it.
	if (event.type == Common::EVENT_LBUTTONDOWN && _open && _sidecar.getObjectCount() > 0 && isPlaying())
		_clicks.push_back(event.mouse);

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
	const bool playing = isPlaying();
	_stopwatch.tick(g_system->getMillis(true), playing);
	if (!playing)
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
	lookAtClicks();

	if (_toggleRequested) {
		_toggleRequested = false;
		setOpen(!_open);
	}

	if (_open) {
		updateBubble();
		_panel.setStopwatch(_stopwatch.isRunning() ? Common::U32String(formatGuideTime(_stopwatch.getTime())) : Common::U32String());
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
	if (!open)
		dropBubble();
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
	if (source)
		lookForFlags(*source);
	if (moved)
		checkBadges(nullptr);

	if (changed)
		updatePanel();
	if (moved)
		_panel.resetPosition();

#ifndef RELEASE_BUILD
	static const char *const kEvents[] = { "newGames", "loadedGames", "finishedGames" };
	for (uint i = 0; i < ARRAYSIZE(kEvents) && source; i++) {
		int count = 0;
		source->getValue(kEvents[i], count);
		if (_testEvents.size() <= i)
			_testEvents.push_back(count);
		else if (_testEvents[i] != count)
			notifyGame((GuidedPlay::GameEvent)i);
		_testEvents[i] = count;
	}
#endif
}

//
// Replay: things to find, facts, Speed Play and badges
//

bool Guide::isOn(const char *key, bool standard) const {
	return ConfMan.hasKey(key, _domain) ? ConfMan.getBool(key, _domain) : standard;
}

void Guide::toggle(const char *key, bool standard) {
	ConfMan.setBool(key, !isOn(key, standard), _domain);
	ConfMan.flushToDisk();
}

void Guide::lookAtClicks() {
	if (_clicks.empty())
		return;
	Common::Array<Common::Point> clicks;
	SWAP(clicks, _clicks);
	Common::ScopedPtr<GuideSource> source(createGuideSource());
	if (!source)
		return;

	const Common::Point origin = source->getViewOrigin();
	for (uint i = 0; i < clicks.size(); i++) {
		Common::Point point = clicks[i] + origin;
		// A remade game can have a bigger screen than the click areas are for
		if (_sidecar.screen.x && g_system->getWidth() && g_system->getHeight()) {
			point.x = point.x * _sidecar.screen.x / g_system->getWidth();
			point.y = point.y * _sidecar.screen.y / g_system->getHeight();
		}
		const Common::Array<uint> found = getGuideObjectsAt(_sidecar, source->getRoom(), point);
		for (uint j = 0; j < found.size(); j++)
			find(_sidecar.getObject(found[j]));
	}
}

void Guide::lookForFlags(const GuideSource &source) {
	for (uint i = 0; i < _sidecar.getObjectCount(); i++) {
		const GuideObject &object = _sidecar.getObject(i);
		if (!object.foundWhen.empty() && !_progress.hasFound(object.id) && matchesGuideConditions(object.foundWhen, source))
			find(object);
	}
}

void Guide::find(const GuideObject &object) {
	if (!_progress.find(object.id))
		return;
	if (_open)
		g_gui.playUiSound(GuiManager::kUiSoundTick);
	tell(News::kFound, _("Found it!"), object.label);
	checkBadges(nullptr);
	saveProgress();
	updatePanel();
}

void Guide::checkBadges(const GuideFinish *finish) {
	bool earned = false;
	for (uint i = 0; i < _sidecar.badges.size(); i++) {
		const GuideBadge &badge = _sidecar.badges[i];
		if (!_progress.hasEarned(badge.id) && isGuideBadgeEarned(badge, _sidecar, _progress, finish)) {
			_progress.earn(badge.id);
			tell(News::kOther, _("New badge!"), badge.name);
			earned = true;
		}
	}
	if (earned) {
		saveProgress();
		updatePanel();
	}
}

void Guide::notifyGame(GuidedPlay::GameEvent event) {
	const bool timed = _stopwatch.isRunning();
	switch (event) {
	case GuidedPlay::kNewGame:
		if (_progress.setUnaided(true))
			saveProgress();
		if (_sidecar.speedPlay && isOn(kSpeedPlayKey, false))
			_stopwatch.start();
		break;

	case GuidedPlay::kLoadedGame:
		// A time only counts for a game played from start to end
		_stopwatch.stop();
		if (timed)
			tell(News::kOther, _("Speed Play"), _("A saved game was opened, so the clock stopped."));
		break;

	case GuidedPlay::kFinishedGame: {
		_stopwatch.stop();
		GuideFinish finish;
		finish.unaided = _progress.isUnaided();
		finish.timed = timed;
		finish.time = _stopwatch.getTime();
		if (timed) {
			const Common::String time = formatGuideTime(finish.time);
			const bool best = _progress.addTime(finish.time);
			saveProgress();
			// This is what they played for, so it comes before anything else
			_news.clear();
			dropBubble();
			tell(News::kOther, best ? _("Best time!") : _("Finished!"), Common::U32String::format(_("Your time: %s"), time.c_str()));
		}
		checkBadges(&finish);
		break;
	}

	default:
		return;
	}
	updatePanel();
}

void Guide::tell(News::Kind kind, const Common::U32String &heading, const Common::U32String &text) {
	News news;
	news.kind = kind;
	news.heading = heading;
	news.text = text;
	// Someone who finds things quickly shouldn't have to wait for the bubbles
	for (uint i = 0; i < _news.size() && kind == News::kFound; i++) {
		if (_news[i].kind == News::kFound)
			_news.remove_at(i--);
	}
	_news.push_back(news);
}

void Guide::dropBubble() {
	_bubbleStart = 0;
	_panel.hideBubble();
}

void Guide::updateBubble() {
	const uint32 now = g_system->getMillis(true);
	const uint32 time = !_news.empty() ? kShortBubbleTime : MIN<uint32>(kBubbleTime + _bubble.text.size() * kLetterTime, kLongestBubbleTime);
	if (_bubbleStart && now - _bubbleStart >= time)
		dropBubble();

	// News takes a fact's place at once, and finding takes finding's
	News next;
	if (!_news.empty()) {
		if (_bubbleStart && _bubble.kind != News::kFact && (_bubble.kind != News::kFound || _news[0].kind != News::kFound))
			return;
		next = _news[0];
		_news.remove_at(0);
	} else {
		if (_bubbleStart || !_tips.isRoomKnown() || !isOn(kFactsKey, true))
			return;
		const int fact = _facts.getNext(now, _tips.getRoom());
		if (fact < 0)
			return;
		next.kind = News::kFact;
		next.heading = _("Did you know?");
		next.text = _sidecar.facts[fact].text;
	}

	_bubble = next;
	_bubbleStart = now ? now : 1;
	_panel.showBubble(next.heading, next.text);
}

//
// What the panel shows
//

/** One tab for each kind of help the guide has. */
Common::Array<GuidedPanel::Section> Guide::makeSections() const {
	Common::Array<GuidedPanel::Section> sections;
	if (!_sidecar.tips.empty())
		sections.push_back(makeTips());
	if (!_sidecar.mapAreas.empty()) {
		GuidedPanel::Section map;
		map.title = _("Map");
		map.map = true;
		sections.push_back(map);
	}
	if (_sidecar.getObjectCount() > 0)
		sections.push_back(makeObjects());
	if (!_sidecar.facts.empty())
		sections.push_back(makeFacts());
	if (_sidecar.speedPlay || !_sidecar.badges.empty())
		sections.push_back(makeGoals());
	return sections;
}

GuidedPanel::Section Guide::makeTips() const {
	GuidedPanel::Section section;
	section.title = _("Tips");
	section.selectable = true;
	const Common::Array<uint> &visible = _tips.getVisible();
	for (uint i = 0; i < visible.size(); i++) {
		const GuideTip &tip = _sidecar.tips[visible[i]];
		GuidedPanel::Entry entry;
		if (i == 0 || _sidecar.tips[visible[i - 1]].room != tip.room)
			entry.heading = _sidecar.getRoomName(tip.room);
		const uint shown = _tips.getShownSteps(visible[i]);
		for (uint j = 0; j < shown; j++)
			entry.texts.push_back(tip.steps[j]);
		if (_tips.hasMoreSteps(visible[i])) {
			entry.action = GuidedPanel::Entry::kAskForStep;
			entry.target = visible[i];
			// OK is only the panel's while it is being looked at
			if (!_browsing)
				entry.prompt = shown == 0 ? _("A hint is waiting") : _("More help is waiting");
			else
				entry.prompt = shown == 0 ? _("OK: a little hint") : shown == 1 ? _("OK: a bigger hint") : _("OK: the answer");
		}
		section.entries.push_back(entry);
	}
	if (section.entries.empty()) {
		// The tab stays, or the others would jump around from room to room
		GuidedPanel::Entry entry;
		entry.heading = _sidecar.getRoomName(_tips.getRoom());
		entry.texts.push_back(_("No tips here right now."));
		section.entries.push_back(entry);
	}
	return section;
}

GuidedPanel::Section Guide::makeObjects() const {
	GuidedPanel::Section section;
	section.title = _("Find");
	GuidedPanel::Entry count;
	count.texts.push_back(Common::U32String::format(_("Found %u of %u"), countGuideObjectsFound(_sidecar, _progress), _sidecar.getObjectCount()));
	section.entries.push_back(count);

	// The room's list, and then the one for the whole game. The rooms of the
	// second stay a secret, as that is what makes it a hunt.
	bool first = true;
	Common::String room;
	for (uint i = 0; i < _sidecar.getObjectCount(); i++) {
		const GuideObject &object = _sidecar.getObject(i);
		const bool gameWide = i >= _sidecar.findIt.size();
		if (i == _sidecar.findIt.size())
			first = true;
		if (!gameWide && _tips.isRoomKnown() && object.room != _tips.getRoom())
			continue;
		GuidedPanel::Entry entry;
		if (first || (!gameWide && object.room != room)) {
			GuidedPanel::Entry heading;
			heading.heading = gameWide ? _("Anywhere in the game") : _sidecar.getRoomName(object.room);
			section.entries.push_back(heading);
		}
		first = false;
		room = object.room;
		entry.mark = _progress.hasFound(object.id) ? GuidedPanel::Entry::kTicked : GuidedPanel::Entry::kUnticked;
		entry.texts.push_back(object.label);
		section.entries.push_back(entry);
	}
	if (section.entries.size() == 1) {
		GuidedPanel::Entry entry;
		entry.heading = _sidecar.getRoomName(_tips.getRoom());
		entry.texts.push_back(_("Nothing to find here."));
		section.entries.push_back(entry);
	}
	return section;
}

GuidedPanel::Section Guide::makeFacts() const {
	GuidedPanel::Section section;
	section.title = _("Facts");
	section.selectable = true;
	const bool on = isOn(kFactsKey, true);
	GuidedPanel::Entry pop;
	pop.heading = on ? _("Pop-up facts are on") : _("Pop-up facts are off");
	pop.action = GuidedPanel::Entry::kToggleFacts;
	if (_browsing)
		pop.prompt = on ? _("OK: turn them off") : _("OK: turn them on");
	section.entries.push_back(pop);

	Common::String room;
	for (uint i = 0; i < _sidecar.facts.size(); i++) {
		const GuideFact &fact = _sidecar.facts[i];
		if (_tips.isRoomKnown() && fact.room != _tips.getRoom())
			continue;
		GuidedPanel::Entry entry;
		if (section.entries.size() == 1 || fact.room != room)
			entry.heading = _sidecar.getRoomName(fact.room);
		room = fact.room;
		entry.texts.push_back(fact.text);
		section.entries.push_back(entry);
	}
	return section;
}

GuidedPanel::Section Guide::makeGoals() const {
	GuidedPanel::Section section;
	section.title = _("Goals");
	section.selectable = true;
	const Common::String target = formatGuideTime(_sidecar.targetTime);

	if (_sidecar.speedPlay) {
		const bool on = isOn(kSpeedPlayKey, false);
		GuidedPanel::Entry entry;
		entry.heading = _("Speed Play");
		entry.action = GuidedPanel::Entry::kToggleSpeedPlay;
		if (!on)
			entry.texts.push_back(_("Time yourself from a new game to the ending."));
		else if (!_stopwatch.isRunning())
			entry.texts.push_back(_("The clock starts with a new game."));
		if (_sidecar.targetTime)
			entry.texts.push_back(Common::U32String::format(_("Time to beat: %s"), target.c_str()));
		const Common::Array<uint32> &times = _progress.getBestTimes();
		if (!times.empty()) {
			Common::U32String best = _("Best times:");
			for (uint i = 0; i < times.size(); i++)
				best += Common::U32String::format("\n%u.  %s", i + 1, formatGuideTime(times[i]).c_str());
			entry.texts.push_back(best);
		}
		if (_browsing)
			entry.prompt = on ? _("OK: turn it off") : _("OK: turn it on");
		section.entries.push_back(entry);
	}

	for (uint i = 0; i < _sidecar.badges.size(); i++) {
		const GuideBadge &badge = _sidecar.badges[i];
		const bool earned = _progress.hasEarned(badge.id);
		GuidedPanel::Entry entry;
		entry.mark = earned ? GuidedPanel::Entry::kMedal : GuidedPanel::Entry::kNoMedal;
		entry.heading = badge.name;
		Common::U32String how;
		switch (badge.rule) {
		case GuideBadge::kNoHints:
			how = _("Finish a new game without a hint");
			break;
		case GuideBadge::kAllFound:
			how = _("Find everything");
			break;
		case GuideBadge::kAllRooms:
			how = _("Visit every room");
			if (!earned)
				how += Common::U32String::format(": %u/%u", countGuideRoomsVisited(_sidecar, _progress), _sidecar.rooms.size());
			break;
		case GuideBadge::kBeatTime:
			how = Common::U32String::format(_("Finish in %s or less in Speed Play"), target.c_str());
			break;
		default:
			break;
		}
		entry.texts.push_back(how);
		section.entries.push_back(entry);
	}
	return section;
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
		warning("Guided Play: %s can't be read, so what was done starts again", getProgressFile(_domain).c_str());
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
		doAction();
}

void Guide::doAction() {
	const GuidedPanel::Entry *entry = _panel.getSelectedEntry();
	bool done = false;
	switch (entry ? entry->action : GuidedPanel::Entry::kNoAction) {
	case GuidedPanel::Entry::kAskForStep:
		done = _tips.showNextStep(entry->target);
		if (done && _progress.setUnaided(false))
			saveProgress();
		break;
	case GuidedPanel::Entry::kToggleFacts:
		toggle(kFactsKey, true);
		done = true;
		break;
	case GuidedPanel::Entry::kToggleSpeedPlay:
		toggle(kSpeedPlayKey, false);
		// It can only start with a new game
		_stopwatch.stop();
		_panel.setStopwatch(Common::U32String());
		done = true;
		break;
	default:
		break;
	}
	if (done) {
		updatePanel();
		_panel.showSelected();
	}
	g_gui.playUiSound(done ? GuiManager::kUiSoundTick : GuiManager::kUiSoundBonk);
}

void Guide::updatePanel() {
	_panel.setMap(_sidecar.mapSize, makeMapAreas(_sidecar, _map));
	_panel.setSections(makeSections());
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
	dropBubble();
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
				doAction();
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

	if (sidecar.isEmpty()) {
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

void GuidedPlay::notifyGame(GameEvent event) {
	if (s_guide)
		s_guide->notifyGame(event);
}

} // End of namespace GUI
