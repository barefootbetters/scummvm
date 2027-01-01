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

// The JNI header brings in <time.h>, which common/forbidden.h would break
#define FORBIDDEN_SYMBOL_EXCEPTION_time_h

#include "common/scummsys.h"

#ifdef ANDROID_BACKEND

#include "gui/catalog.h"

#include "backends/platform/android/jni-android.h"

#include "common/config-manager.h"
#include "common/formats/json.h"
#include "common/fs.h"
#include "common/platform.h"
#include "common/ptr.h"
#include "common/system.h"
#include "common/translation.h"

#include "gui/gui-manager.h"
#include "gui/ThemeEval.h"
#include "gui/widget.h"
#include "gui/widgets/grid.h"

namespace GUI {

enum {
	kCatalogRetryCmd = 'CRTY',
	kCatalogRequestCmd = 'CREQ'
};

static Common::String catalogFolder() {
	return JNI::getScummVMBasePath() + "/catalog/";
}

static Common::String field(const Common::JSONObject &o, const char *name) {
	return o.contains(name) && o[name]->isString() ? o[name]->asString() : Common::String();
}

bool CatalogDialog::isOffered() {
	return JNI::catalogState() != JNI::kCatalogNone;
}

Common::String CatalogDialog::gameKey(const Common::String &engineId, const Common::String &gameId) {
	Common::String key = engineId + ":" + gameId;
	key.toLowercase();
	return key;
}

CatalogDialog::CatalogDialog(const Common::StringArray &library)
	: Dialog(0, 0, g_system->getOverlayWidth(), g_system->getOverlayHeight()), _library(library), _gamesShown(false), _checked(0) {
	_backgroundType = ThemeEngine::kDialogBackgroundMain;

	// Placed by reflowLayout, as themes have no layout for them
	// I18N: Closes the catalog of games and goes back to the library
	_backButton = new ButtonWidget(this, 0, 0, 1, 1, _("Back"), Common::U32String(), kCloseCmd);
	// I18N: Opens a page where the player tells us which games they'd like to see sold
	_requestButton = ConfMan.get("app_wish").empty() ? nullptr :
		new ButtonWidget(this, 0, 0, 1, 1, _("Request a Game"), Common::U32String(), kCatalogRequestCmd);
	// I18N: The title of the screen that lists the games there are
	_title = new StaticTextWidget(this, 0, 0, 1, 1, _("Catalog"), Graphics::kTextAlignCenter);
	// A tall cover leaves its tile no room to say what OK does, so the title does
	if (_requestButton)
		// I18N: The title of the catalog, where choosing a game marked Wishlist opens a page to ask for it
		_title->setLabel(_("Catalog: choose a Wishlist game to tell us you want it"));
	_message = new StaticTextWidget(this, 0, 0, 1, 1, Common::U32String(), Graphics::kTextAlignCenter);
	_retryButton = new ButtonWidget(this, 0, 0, 1, 1, _("Retry"), Common::U32String(), kCatalogRetryCmd);
	_grid = new GridWidget(this, Common::String());

	readList();
}

void CatalogDialog::open() {
	// The list can have changed since the app started
	JNI::refreshCatalog(false);
	reflowLayout();
	Dialog::open();
	showList();
}

void CatalogDialog::reflowLayout() {
	int16 screenW, screenH;
	const Common::Rect safe = g_system->getSafeOverlayArea(&screenW, &screenH);
	_x = _y = 0;
	_w = screenW;
	_h = screenH;

	// A TV can cut off the outer 5% of its picture
	const int left = MAX<int>(safe.left, screenW / 20);
	const int right = MIN<int>(safe.right, screenW - screenW / 20);
	const int top = MAX<int>(safe.top, screenH / 20);
	const int bottom = MIN<int>(safe.bottom, screenH - screenH / 20);
	const int buttonW = g_gui.xmlEval()->getVar("Globals.Button.Width", 0);
	const int buttonH = g_gui.xmlEval()->getVar("Globals.Button.Height", 0);

	_backButton->setPos(left, top);
	_backButton->setSize(buttonW, buttonH);
	if (_requestButton) {
		_requestButton->setPos(right - buttonW, top);
		_requestButton->setSize(buttonW, buttonH);
	}
	_title->setPos(left + buttonW, top + (buttonH - kLineHeight) / 2);
	_title->setSize(right - left - 2 * buttonW, kLineHeight);

	const int gridTop = top + buttonH + buttonH / 2;
	_grid->setPos(left, gridTop);
	_grid->setSize(right - left, bottom - gridTop);

	const int middle = (gridTop + bottom) / 2;
	_message->setPos(left, middle - 2 * kLineHeight);
	_message->setSize(right - left, kLineHeight);
	_retryButton->setPos((screenW - buttonW) / 2, middle);
	_retryButton->setSize(buttonW, buttonH);

	Dialog::reflowLayout();
}

void CatalogDialog::readList() {
	const int selected = _grid->getSelected();
	const Common::String selectedId = selected >= 0 && selected < (int)_ids.size() ? _ids[selected] : Common::String();
	Common::Array<GridItemInfo> tiles;
	_ids.clear();
	_playIds.clear();
	_text.clear();

	Common::FSNode node(Common::Path(catalogFolder() + "games.json", '/'));
	Common::ScopedPtr<Common::SeekableReadStream> stream(node.exists() ? node.createReadStream() : nullptr);
	if (stream)
		_text = stream->readString(0, stream->size());

	Common::ScopedPtr<Common::JSONValue> root(_text.empty() ? nullptr : Common::JSON::parse(_text.c_str()));
	if (root && root->isObject() && root->asObject().contains("games") && root->asObject()["games"]->isArray()) {
		for (const Common::JSONValue *entry : root->asObject()["games"]->asArray()) {
			if (!entry->isObject())
				continue;
			const Common::JSONObject &o = entry->asObject();
			const Common::String id = field(o, "id"), title = field(o, "title"), status = field(o, "status");
			const Common::String engineId = field(o, "engineid"), gameId = field(o, "gameid"), art = field(o, "art");
			if (id.empty() || title.empty())
				continue;

			GridItemInfo tile(tiles.size(), engineId, gameId, title, title, Common::String(),
							  Common::UNK_LANG, Common::kPlatformUnknown, true, false);
			const bool installed = o.contains("installed") && o["installed"]->isBool() && o["installed"]->asBool();
			bool owned = installed;
			if (!engineId.empty()) {
				const Common::String key = gameKey(engineId, gameId);
				for (const Common::String &game : _library)
					owned = owned || game == key;
			}
			if (owned)
				tile.kind = GridItemInfo::kKindOwned;
			else if (status == "available")
				tile.kind = GridItemInfo::kKindAvailable;
			else if (status == "wishlist")
				tile.kind = GridItemInfo::kKindWishlist;
			else
				continue;
			if (!art.empty())
				tile.setCoverFile(catalogFolder() + "art/" + art);

			tiles.push_back(tile);
			_ids.push_back(id);
			_playIds.push_back(field(o, "playid"));
		}
	}

	_grid->setEntryList(&tiles);
	// One group with no name would still have a header, so there are none
	_grid->showUngrouped();
	// The tiles have no place until they're laid out, and selecting one
	// scrolls to where it is
	if (isVisible())
		_grid->reflowLayout();
	for (uint i = 0; i < _ids.size(); ++i)
		if (_ids[i] == selectedId)
			_grid->setSelected(i);
}

void CatalogDialog::showList() {
	const bool games = !_ids.empty();
	_grid->setVisible(games);
	showMessage();
	if (games) {
		if (_grid->getSelected() < 0)
			_grid->setSelected(0);
		setFocusWidget(_grid, true);
	} else if (!_focusedWidget || !_focusedWidget->isVisible()) {
		setFocusWidget(_retryButton->isVisible() ? _retryButton : _backButton, true);
	}
	_gamesShown = games;
	g_gui.scheduleTopDialogRedraw();
}

void CatalogDialog::showMessage() {
	const JNI::CatalogState state = JNI::catalogState();
	const bool games = !_ids.empty();
	Common::U32String text;
	if (!games) {
		if (state == JNI::kCatalogFetching)
			text = _("Getting the catalog...");
		else if (state == JNI::kCatalogFailed)
			text = _("The catalog isn't available right now. Check that this TV is online, then try again.");
		else
			text = _("There are no games in the catalog yet.");
	}
	const bool retry = !games && state == JNI::kCatalogFailed;
	if (text == _message->getLabel() && retry == _retryButton->isVisible() && _message->isVisible() == !games)
		return;
	_message->setVisible(!games);
	_message->setLabel(text);
	_retryButton->setVisible(retry);
	if (retry)
		setFocusWidget(_retryButton, true);
	else if (!games)
		setFocusWidget(_backButton, true);
	g_gui.scheduleTopDialogRedraw();
}

void CatalogDialog::handleTickle() {
	Dialog::handleTickle();
	// A fetch that finishes, a cover that comes or a game that was installed
	// changes the file: look once a second, as the library does
	const uint32 now = g_system->getMillis();
	if (now - _checked < 1000)
		return;
	_checked = now;

	Common::FSNode node(Common::Path(catalogFolder() + "games.json", '/'));
	Common::ScopedPtr<Common::SeekableReadStream> stream(node.exists() ? node.createReadStream() : nullptr);
	if (stream && stream->readString(0, stream->size()) != _text) {
		// The games take the focus when they first show, but not from a
		// player who has moved to a button since. The grid takes it too,
		// when a new list moves its scroll bar
		Widget *button = _gamesShown && _focusedWidget != _grid ? _focusedWidget : nullptr;
		readList();
		showList();
		if (button && button->isVisible())
			setFocusWidget(button, true);
	} else {
		showMessage();
	}
}

void CatalogDialog::handleCommand(CommandSender *sender, uint32 cmd, uint32 data) {
	switch (cmd) {
	case kBuyCmd: {
		const int selected = _grid->getSelected();
		// Where there's no Play Store, the backend shows the page's address
		if (selected >= 0 && selected < (int)_playIds.size() && !_playIds[selected].empty())
			g_system->openUrl("market://details?id=" + _playIds[selected]);
		break;
	}
	case kWishCmd: {
		const int selected = _grid->getSelected();
		if (selected >= 0 && selected < (int)_ids.size())
			g_system->openUrl(ConfMan.get("app_wish") + "?game=" + _ids[selected]);
		break;
	}
	case kCatalogRequestCmd:
		// The page counts these answers as the TV app's, as it does with ?game=
		g_system->openUrl(ConfMan.get("app_wish") + "?from=tv");
		break;
	case kCatalogRetryCmd:
		JNI::refreshCatalog(true);
		showMessage();
		break;
	default:
		Dialog::handleCommand(sender, cmd, data);
	}
}

} // End of namespace GUI

#endif
