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

#include "gui/holiday_preview.h"

#include "common/config-manager.h"
#include "common/system.h"
#include "common/translation.h"

#include "graphics/managed_surface.h"

#include "gui/birthday_dialog.h"
#include "gui/gui-manager.h"
#include "gui/holiday_look.h"
#include "gui/ThemeEval.h"
#include "gui/widget.h"
#include "gui/widgets/grid.h"

namespace GUI {

enum {
	kPreviousHolidayCmd = 'HPRV',
	kNextHolidayCmd = 'HNXT',
	kOtherStyleCmd = 'HOTH'
};

static const uint kSampleCount = 4;

/** A tile as the library has them, with a game's cover. It can't be picked. */
class SampleTileWidget : public Widget {
public:
	SampleTileWidget(GuiObject *boss, bool selected, const Common::U32String &title, const Common::String &target = Common::String(), const Common::String &game = Common::String())
		: Widget(boss, 0, 0, 1, 1, false), _selected(selected), _title(title) {
		setFlags(WIDGET_ENABLED | WIDGET_CLEARBG);
		if (!target.empty())
			_picture = loadSurfaceFromFile("icons/targets/" + target + ".png");
		if (!_picture && !game.empty())
			_picture = loadSurfaceFromFile("icons/" + game + ".png");
	}

	static int margin() { return g_gui.xmlEval()->getVar("Globals.Grid.ThumbnailMargin", 0); }
	/** How far the mark of a selected tile reaches around it. */
	static int reach() { return MAX<int>(kLineHeight / 3, 4); }
	/** A square cover, a band to play it, and a title. */
	static int heightFor(int width) { return width + bandHeight() + kLineHeight; }
	static int widthFor(int height) { return height - bandHeight() - kLineHeight; }

protected:
	void drawWidget() override {
		ThemeEngine *theme = g_gui.theme();
		const Common::Rect card(_x, _y, _x + _w, _y + _h - kLineHeight);
		const Common::Rect cover(_x + margin(), _y + margin(), _x + _w - margin(), _y + _w - margin());
		if (_selected)
			theme->drawWidgetBackground(Common::Rect(_x - reach(), _y - reach(), _x + _w + reach(), _y + _h + reach()), ThemeEngine::kGridItemHighlight);
		theme->drawWidgetBackground(card, ThemeEngine::kThumbnailBackground);
		theme->drawTileFrame(card, margin());

		if (_picture && cover.width() > 0 && cover.height() > 0) {
			if (!_scaled || _scaledFor != cover.width()) {
				_scaled = scaleGfx(_picture, cover.width(), cover.height(), true);
				_scaledFor = cover.width();
			}
			theme->drawManagedSurface(Common::Point(cover.left + (cover.width() - _scaled->w) / 2, cover.top + (cover.height() - _scaled->h) / 2), *_scaled, Graphics::ALPHA_FULL);
		}

		const ThemeEngine::TextInversionState inversion = _selected ? ThemeEngine::kTextInversionFocus : ThemeEngine::kTextInversionNone;
		const int bandTop = cover.bottom + (card.bottom - margin() - cover.bottom - kLineHeight) / 2;
		theme->drawText(Common::Rect(cover.left, bandTop, cover.right, bandTop + kLineHeight), _("Play"), ThemeEngine::kStateEnabled,
			Graphics::kTextAlignCenter, inversion, 0, true, ThemeEngine::kFontStyleBold,
			_selected ? ThemeEngine::kFontColorGridItem : ThemeEngine::kFontColorNormal, false);
		theme->drawText(Common::Rect(_x, card.bottom, _x + _w, card.bottom + kLineHeight), _title, ThemeEngine::kStateEnabled,
			Graphics::kTextAlignCenter, inversion, 0, true, ThemeEngine::kFontStyleBold, ThemeEngine::kFontColorGridItem, false);
	}

private:
	static int bandHeight() { return 2 * kLineHeight; }

	bool _selected;
	Common::U32String _title;
	Common::SharedPtr<Graphics::ManagedSurface> _picture, _scaled;
	int _scaledFor = 0;
};

HolidayPreviewDialog::HolidayPreviewDialog(const HolidayThemes &themes, HolidayStyle style)
	: Dialog(0, 0, g_system->getOverlayWidth(), g_system->getOverlayHeight()), _themes(themes), _style(style), _index(0) {
	_backgroundType = ThemeEngine::kDialogBackgroundLibrary;

	// Start with today's
	const HolidayTheme *now = _themes.findTheme(g_gui.holidayLook().getDate());
	for (uint i = 0; i < _themes.getThemes().size(); ++i) {
		if (&_themes.getThemes()[i] == now)
			_index = i;
	}

	// Placed by reflowLayout, as themes have no layout for them
	_backButton = new ButtonWidget(this, 0, 0, 1, 1, _("Back"), Common::U32String(), kCloseCmd);
	_name = new StaticTextWidget(this, 0, 0, 1, 1, Common::U32String(), Graphics::kTextAlignCenter, Common::U32String(), ThemeEngine::kFontStyleBold);
	_dates = new StaticTextWidget(this, 0, 0, 1, 1, Common::U32String(), Graphics::kTextAlignCenter);
	// I18N: Buttons that lead to the holiday before and the one after
	_previousButton = new ButtonWidget(this, 0, 0, 1, 1, _("Previous"), Common::U32String(), kPreviousHolidayCmd);
	_styleButton = new ButtonWidget(this, 0, 0, 1, 1, Common::U32String(), Common::U32String(), kOtherStyleCmd);
	_nextButton = new ButtonWidget(this, 0, 0, 1, 1, _("Next"), Common::U32String(), kNextHolidayCmd);

	// Made last, so that it's drawn first: a look may shade the whole top and bottom
	// of the screen along with it
	_panel = new ContainerWidget(this, 0, 0, 1, 1);
	_panel->setBackgroundType(ThemeEngine::kGridBackground);
	// The player's own games
	for (const auto &domain : ConfMan.getGameDomains()) {
		if (_tiles.size() == kSampleCount)
			break;
		const Common::String engine = domain._value.getValOrDefault("engineid"), game = domain._value.getValOrDefault("gameid");
		if (engine.empty() || game.empty())
			continue;
		_tiles.push_back(new SampleTileWidget(_panel, _tiles.empty(), Common::U32String(domain._value.getValOrDefault("description")), domain._key, engine + "-" + game));
	}
	while (_tiles.size() < kSampleCount)
		// I18N: The title of a tile that stands for any game
		_tiles.push_back(new SampleTileWidget(_panel, _tiles.empty(), _("A game")));
}

void HolidayPreviewDialog::open() {
	showTheme();
	Dialog::open();
	setFocusWidget(_nextButton, true);
}

void HolidayPreviewDialog::close() {
	g_gui.holidayLook().stopPreview();
	Dialog::close();
}

void HolidayPreviewDialog::showTheme() {
	const HolidayTheme &theme = _themes.getThemes()[_index];
	const bool faith = _style == kHolidayStyleFaith;
	g_gui.holidayLook().preview(theme.id, _style);

	HolidayDate first, last;
	theme.getNextDates(g_gui.holidayLook().getDate(), first, last);
	_name->setLabel(faith ? theme.faith.name : theme.secular.name);
	// I18N: A holiday style and the dates it shows: "Traditional/Faith Holidays, 28 February to 4 April". %S are the style and the months' names
	_dates->setLabel(Common::U32String::format(_("%S, %d %S to %d %S"), (faith ? _("Traditional/Faith Holidays") : _("Commercial/Secular Holidays")).c_str(),
		first.day, monthName(first.month).c_str(), last.day, monthName(last.month).c_str()));
	// I18N: Buttons that show the same holiday in the other style
	_styleButton->setLabel(faith ? _("See Commercial/Secular") : _("See Traditional/Faith"));

	// A look with strips beside the library leaves it less room
	reflowLayout();
	g_gui.scheduleTopDialogRedraw();
}

void HolidayPreviewDialog::reflowLayout() {
	_x = _y = 0;
	int16 screenW, screenH;
	const Common::Rect safe = g_system->getSafeOverlayArea(&screenW, &screenH);
	const Common::Rect area(MAX<int>(safe.left, screenW / 20), MAX<int>(safe.top, screenH / 20),
		MIN<int>(safe.right, screenW - screenW / 20), MIN<int>(safe.bottom, screenH - screenH / 20));
	_w = screenW;
	_h = screenH;

	const int buttonW = g_gui.xmlEval()->getVar("Globals.Button.Width", 0);
	const int buttonH = g_gui.xmlEval()->getVar("Globals.Button.Height", 0);
	const int gap = buttonH / 2;
	const int headerH = MAX<int>(buttonH, 2 * kLineHeight);
	_backButton->setPos(area.left, area.top);
	_backButton->setSize(buttonW, buttonH);
	_name->setPos(area.left + buttonW, area.top);
	_name->setSize(area.width() - 2 * buttonW, kLineHeight);
	_dates->setPos(area.left + buttonW, area.top + kLineHeight);
	_dates->setSize(area.width() - 2 * buttonW, kLineHeight);

	const int buttonY = area.bottom - buttonH, third = (area.width() - 2 * gap) / 3;
	_previousButton->setPos(area.left, buttonY);
	_previousButton->setSize(third, buttonH);
	_styleButton->setPos(area.left + third + gap, buttonY);
	_styleButton->setSize(area.width() - 2 * (third + gap), buttonH);
	_nextButton->setPos(area.right - third, buttonY);
	_nextButton->setSize(third, buttonH);

	const int panelTop = area.top + headerH + gap, panelH = MAX(buttonY - gap - panelTop, 1);
	const int strip = g_gui.holidayLook().filmMargin(panelH);
	const Common::Rect panel(area.left + strip, panelTop, MAX<int>(area.right - strip, area.left + strip + 1), panelTop + panelH);
	_panel->setPos(panel.left, panel.top);
	_panel->setSize(panel.width(), panel.height());

	// One row, as large as both the width and the height allow
	const int space = gap + 2 * SampleTileWidget::reach();
	const int count = _tiles.size();
	const int tileW = MAX(MIN((panel.width() - (count + 1) * space) / count, SampleTileWidget::widthFor(panel.height() - 2 * space)), 1);
	const int tileH = SampleTileWidget::heightFor(tileW);
	const int between = (panel.width() - count * tileW) / (count + 1);
	for (int i = 0; i < count; ++i) {
		_tiles[i]->setPos(between + i * (tileW + between), (panel.height() - tileH) / 2);
		_tiles[i]->setSize(tileW, tileH);
	}

	Dialog::reflowLayout();
}

void HolidayPreviewDialog::handleCommand(CommandSender *sender, uint32 cmd, uint32 data) {
	const uint count = _themes.getThemes().size();
	switch (cmd) {
	case kPreviousHolidayCmd:
		_index = (_index + count - 1) % count;
		showTheme();
		break;
	case kNextHolidayCmd:
		_index = (_index + 1) % count;
		showTheme();
		break;
	case kOtherStyleCmd:
		_style = _style == kHolidayStyleFaith ? kHolidayStyleSecular : kHolidayStyleFaith;
		showTheme();
		break;
	default:
		Dialog::handleCommand(sender, cmd, data);
	}
}

} // End of namespace GUI
