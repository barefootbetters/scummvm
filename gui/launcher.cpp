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

#if defined(__ANDROID__)
// The test build's list of packages (WP-145) needs stat() and the JNI header,
// and both bring in <time.h>, which common/forbidden.h would break
#define FORBIDDEN_SYMBOL_EXCEPTION_time_h
#include <sys/stat.h>
#endif

#include "base/version.h"

#include "common/algorithm.h"
#include "common/config-manager.h"
#include "common/events.h"
#include "common/fs.h"
#include "common/hash-str.h"
#include "common/util.h"
#include "common/system.h"
#include "common/translation.h"

#include "gui/about.h"
#include "gui/diskspace.h"
#include "gui/birthday_dialog.h"
#include "gui/browser.h"
#include "gui/chooser.h"
#include "gui/dlcsdialog.h"
#include "gui/editgamedialog.h"
#include "gui/helpdialog.h"
#include "gui/launcher.h"
#include "gui/massadd.h"
#include "gui/message.h"
#include "gui/gui-manager.h"
#include "gui/holiday_look.h"
#include "gui/options.h"
#include "gui/qrcode.h"
#ifdef ENABLE_EVENTRECORDER
#include "gui/onscreendialog.h"
#include "gui/recorderdialog.h"
#include "gui/EventRecorder.h"
#endif
#include "gui/saveload.h"
#include "gui/unknown-game-dialog.h"
#include "gui/widgets/edittext.h"
#include "gui/widgets/groupedlist.h"
#include "gui/widgets/scrollcontainer.h"
#include "gui/widget.h"
#include "gui/widgets/tab.h"
#include "gui/widgets/popup.h"
#include "gui/widgets/grid.h"
#include "gui/account.h"
#include "gui/catalog.h"
#include "gui/ThemeEval.h"
#include "engines/advancedDetector.h"

#include "graphics/cursorman.h"
#include "graphics/managed_surface.h"
#include "graphics/surface.h"
#ifdef USE_CLOUD
#include "backends/cloud/cloudmanager.h"
#endif
#if defined(USE_DLC)
#include "backends/dlc/dlcmanager.h"
#endif
#ifdef ANDROID_BACKEND
#include "backends/platform/android/jni-android.h"
#include "common/formats/json.h"
#endif
#ifdef USE_HTTP
#include "backends/networking/http/connectionmanager.h"
#include "backends/networking/http/httpjsonrequest.h"
#include "common/formats/json.h"
#include "common/mutex.h"
#endif

namespace GUI {

// A packaged app built from this source can set the config key "app_name"
// (for example as a default its backend registers). The strings a player
// sees in the launcher then name the app instead of ScummVM. Without it,
// ScummVM's own (translated) strings are used.
static Common::String packagedAppName() {
	return ConfMan.get("app_name");
}

// A packaged app's version: the config key "app_version" where its packaging
// sets one (on Android, the APK's own version name), else the ScummVM version
// it's built on, up to the first character that isn't a digit or a dot
// ("2026.4.1git..." is 2026.4.1)
static Common::String packagedAppVersion() {
	const Common::String set = ConfMan.get("app_version");
	if (!set.empty())
		return set;
	Common::String version(gScummVMVersion);
	for (uint i = 0; i < version.size(); i++) {
		if (!Common::isDigit(version[i]) && version[i] != '.') {
			version = Common::String(version.c_str(), i);
			break;
		}
	}
	return version;
}

// The version line under the launcher logo. A packaged app shows its own
// version: its logo already names it, and its About dialog carries the
// ScummVM credit and version.
static Common::U32String launcherVersionLine() {
	const Common::String appName = packagedAppName();
	if (appName.empty())
		return Common::U32String(gScummVMFullVersion);
	// I18N: The version line of a packaged app built on ScummVM. %s is its version number
	return Common::U32String::format(_("Version %s"), packagedAppVersion().c_str());
}

// A string that names ScummVM: ScummVM's own when no app name is set, else
// the format string with the app's name in it.
static Common::U32String nameString(const Common::U32String &scummvmString, const Common::U32String &appFormat) {
	const Common::String appName = packagedAppName();
	if (appName.empty())
		return scummvmString;
	return Common::U32String::format(appFormat, appName.c_str());
}

// The title under a cover in the grid. ScummVM shows the game's description,
// which detection writes as its name plus "(extra/platform/language)", as in
// "Beneath a Steel Sky (v0.0372 CD/DOS)". A packaged app shows the plain name
// instead, unless the player has renamed the game: a description that isn't
// the name followed by a bracketed suffix is shown as it is.
static Common::String gridTitle(const LauncherEntry &entry) {
	if (packagedAppName().empty() || entry.title.empty())
		return entry.description;
	if (entry.description.hasPrefix(entry.title + " (") && entry.description.hasSuffix(")"))
		return entry.title;
	return entry.description;
}

enum {
	kStartCmd = 'STRT',
	kAboutCmd = 'ABOU',
	kOptionsCmd = 'OPTN',
	kAddGameCmd = 'ADDG',
	kMassAddGameCmd = 'MADD',
	kDownloadGameCmd = 'DWNG',
	kEditGameCmd = 'EDTG',
	kRemoveGameCmd = 'REMG',
	kLoadGameCmd = 'LOAD',
	kRecordGameCmd = 'RECG',
	kQuitCmd = 'QUIT',
	kSearchCmd = 'SRCH',
	kListSearchCmd = 'LSSR',
	kSearchClearCmd = 'SRCL',
	kSetGroupMethodCmd = 'GPBY',
	kHelpCmd = 'HELP',
	kOpenSiteCmd = 'SITE',
	kCheckUpdatesCmd = 'CKUP',
	kCatalogCmd = 'CTLG',
	kAccountCmd = 'ACNT',
	kPlayUserCmd = 'PLUS',

	kListSwitchCmd = 'LIST',
	kGridSwitchCmd = 'GRID',

	kCmdGlobalGraphicsOverride = 'OGFX',
	kCmdGlobalAudioOverride = 'OSFX',
	kCmdGlobalMIDIOverride = 'OMID',
	kCmdGlobalMT32Override = 'OM32',
	kCmdGlobalVolumeOverride = 'OVOL',

	kCmdChooseSoundFontCmd = 'chsf',

	kCmdExtraBrowser = 'PEXT',
	kCmdExtraPathClear = 'PEXC',
	kCmdGameBrowser = 'PGME',
	kCmdSaveBrowser = 'PSAV',
	kCmdSavePathClear = 'PSAC',
	kCmdCheckIntegrity = 'PCHI'
};

const GroupingMode groupingModes[] = {
	// I18N: Group name for the game list
	{"none",     _sc("None", "group"),         nullptr,                 kGroupByNone},
	// I18N: Group name for the game list, grouped by the first letter of the game title
	{"initial",  _sc("First letter", "group"), _sc("Initial", "group"), kGroupByFirstLetter},
	// I18N: Group name for the game list, grouped by game engine
	{"engine",   _sc("Engine", "group"),       nullptr,                 kGroupByEngine},
	// I18N: Group name for the game list, grouped by game series
	{"series",   _sc("Series", "group"),       nullptr,                 kGroupBySeries},
	// I18N: Group name for the game list, grouped by game publisher
	{"company",  _sc("Publisher", "group"),    nullptr,                 kGroupByCompany},
	// I18N: Group name for the game list, grouped by language
	{"language", _sc("Language", "group"),     nullptr,                 kGroupByLanguage},
	// I18N: Group name for the game list, grouped by game platform
	{"platform", _sc("Platform", "group"),     nullptr,                 kGroupByPlatform},
	// I18N: Group name for the game list, grouped by year
	{"year", _sc("Year", "year"),              nullptr,                 kGroupByYear},
	{nullptr, nullptr, nullptr, kGroupByNone}
};

#pragma mark -

static Common::String buildQualifiedGameName(const Common::String &engineId, const Common::String &gameId) {
	return Common::String::format("%s:%s", engineId.c_str(), gameId.c_str());
}

bool LauncherFilterMatcher(void *boss, int idx, const Common::U32String &item, const Common::U32String &token_) {
	bool invert = false;
	Common::U32String token(token_);

	while (token.size() && token[0] == '!') {
		token = token.substr(1);
		invert = !invert;
	}

	bool result = false;
	Common::String token8 = token;
	size_t pos = token8.findFirstOf(":=~");
	if (pos != token8.npos) {
		Common::String key = token8.substr(0, token8.findFirstOf(token8[pos]));
		Common::String filter = token8.substr(token8.findFirstOf(token8[pos]) + 1);

		if (key.size()) {
			if (Common::String("description").hasPrefix(key)) {
				key = "description";
			} else if (Common::String("engineid").hasPrefix(key)) {
				key = "engineid";
			} else if (Common::String("gameid").hasPrefix(key)) {
				key = "gameid";
			} else if (Common::String("language").hasPrefix(key)) {
				key = "language";
			} else if (Common::String("path").hasPrefix(key)) {
				key = "path";
			} else if (Common::String("platform").hasPrefix(key)) {
				key = "platform";
			}
		}

		LauncherDialog *launcher = (LauncherDialog *)(boss);
		Common::String data = launcher->getGameConfig(idx, key);
		data.toLowercase();

		if (token8[pos] == ':') {
			result = data.contains(filter);
		} else if (token8[pos] == '=') {
			result = data == filter;
		} else if (token8[pos] == '~') {
			result = data.matchString(filter);
		}
	} else {
		result = item.contains(token);
	}

	return invert ? !result : result;
}

LauncherDialog::LauncherDialog(const Common::String &dialogName)
	: Dialog(dialogName), _title(dialogName), _browser(nullptr),
	_loadDialog(nullptr), _searchClearButton(nullptr), _searchDesc(nullptr),
	_grpChooserDesc(nullptr), _grpChooserPopup(nullptr), _groupBy(kGroupByNone)
#ifndef DISABLE_FANCY_THEMES
	, _logo(nullptr), _searchPic(nullptr), _groupPic(nullptr)
#endif // !DISABLE_FANCY_THEMES
#ifndef DISABLE_LAUNCHERDISPLAY_GRID
	, _listButton(nullptr), _gridButton(nullptr)
#endif // !DISABLE_LAUNCHERDISPLAY_GRID
	{
	_backgroundType = GUI::ThemeEngine::kDialogBackgroundMain;

	GUI::GuiManager::instance()._launched = true;
#ifndef DISABLE_LAUNCHERDISPLAY_GRID
	addLayoutChooserButtons();
#endif // !DISABLE_LAUNCHERDISPLAY_GRID

	Common::ArchiveMemberList mdFiles;

	g_gui.lockIconsSet();
	g_gui.getIconsSet().listMatchingMembers(mdFiles, "*.xml");
	for (auto &md : mdFiles) {
		if (_metadataParser.loadStream(md->createReadStream()) == false) {
			warning("Failed to load XML file '%s'", md->getDisplayName().encode().c_str());
			_metadataParser.close();
		}
		if (_metadataParser.parse() == false) {
			warning("Failed to parse XML file '%s'", md->getDisplayName().encode().c_str());
		}
		_metadataParser.close();
	}
	g_gui.unlockIconsSet();

#if defined(USE_DLC)
	if (g_system->hasFeature(OSystem::kFeatureDLC)) {
		DLCMan.setLauncher(this);
	}
#endif
}

LauncherDialog::~LauncherDialog() {
	delete _browser;
	delete _loadDialog;
}

void LauncherDialog::build() {
	_birthdayBadge = new GraphicsWidget(this, 0, 0, 1, 1);
	_birthdayBadge->setVisible(false);
	_birthdayBadgeKey.clear();

#ifndef DISABLE_FANCY_THEMES
	if (g_gui.xmlEval()->getVar("Globals.ShowSearchPic") == 1 && g_gui.theme()->supportsImages()) {
		_grpChooserDesc = nullptr;
		_groupPic = new GraphicsWidget(this, _title + ".GroupPic", _("Select Group by"));
		_groupPic->setGfxFromTheme(ThemeEngine::kImageGroup);
	} else
#endif
		_grpChooserDesc = new StaticTextWidget(this, Common::String(_title + ".laGroupPopupDesc"), _("Group:"));

	_grpChooserPopup = new PopUpWidget(this, Common::String(_title + ".laGroupPopup"), _("Select a criteria to group the entries"), kSetGroupMethodCmd);
	Common::String grouping = ConfMan.get("grouping");
	const GroupingMode *mode = groupingModes;
	while (mode->name) {
		if (mode->lowresDescription && g_gui.useLowResGUI()) {
			_grpChooserPopup->appendEntry(_c(mode->lowresDescription, "group"), mode->id);
		} else {
			_grpChooserPopup->appendEntry(_c(mode->description, "group"), mode->id);
		}
		if (grouping == mode->name)
			_groupBy = mode->id;
		++mode;
	}
	_grpChooserPopup->setSelected(_groupBy);

#ifndef DISABLE_FANCY_THEMES
	_logo = nullptr;

	if (g_gui.xmlEval()->getVar("Globals.ShowLauncherLogo") == 1 && g_gui.theme()->supportsImages()) {
		_logo = new GraphicsWidget(this, _title + ".Logo");
		_logo->setGfxFromTheme(ThemeEngine::kImageLogo);

		new StaticTextWidget(this, _title + ".Version", launcherVersionLine());
	} else
#endif
		new StaticTextWidget(this, _title + ".Version", launcherVersionLine());

	new ButtonWidget(this, _title + ".HelpButton", Common::U32String("?"), _("Click here to see Help"), kHelpCmd);

	if (!g_system->hasFeature(OSystem::kFeatureNoQuit)) {
		// I18N: Button Quit ScummVM program. Q is the shortcut, Ctrl+Q, put it in parens for non-latin (~Q~)
		// I18N: Tooltip of the Quit button in a packaged app built on ScummVM. %s is the app's name
		new ButtonWidget(this, _title + ".QuitButton", _("~Q~uit"), nameString(_("Quit ScummVM"), _("Quit %s")), kQuitCmd);
	}

	// I18N: Button About ScummVM program. b is the shortcut, Ctrl+b, put it in parens for non-latin (~b~)
	// I18N: Tooltip of the About button in a packaged app built on ScummVM. %s is the app's name
	new ButtonWidget(this, _title + ".AboutButton", _("A~b~out"), nameString(_("About ScummVM"), _("About %s")), kAboutCmd);

	_mainHelpButton = nullptr;
	if (g_gui.xmlEval()->getVar("Globals.Launcher.ShowMainHelp") == 1)
		_mainHelpButton = new ButtonWidget(this, _title + ".MainHelpButton", _("Help"), _("General help"), kHelpCmd);

	// I18N: Button caption. O is the shortcut, Ctrl+O, put it in parens for non-latin (~O~)
	// I18N: Tooltip of the Global Options button in a packaged app built on ScummVM. %s is the app's name
	new ButtonWidget(this, _title + ".OptionsButton", _("Global ~O~ptions..."), nameString(_("Change global ScummVM options"), _("Change global %s options")), kOptionsCmd, 0, _c("Global ~O~pts...", "lowres"));

#if defined(USE_DLC)
	if (g_system->hasFeature(OSystem::kFeatureDLC)) {
		// I18N: Tooltip of the Download Games button in a packaged app built on ScummVM. %s is the app's name
		new ButtonWidget(this, _title + ".DownloadGamesButton", _("Download Games"), nameString(_("Download freeware games for ScummVM"), _("Download freeware games for %s")), kDownloadGameCmd);
	}
#endif

	// Above the lowest button rows: two more buttons (directly below the list box)
	DropdownButtonWidget *addButton =
		// I18N: Button caption. A is the shortcut, Ctrl+A, put it in parens for non-latin (~A~)
		new DropdownButtonWidget(this, _title + ".AddGameButton", _("~A~dd Game..."), _("Add games to the list"), kAddGameCmd, 0, _c("~A~dd Game...", "lowres"));
	_addButton = addButton;
	_removeDeletes = false;
	_removeButton =
		// I18N: Button caption. R is the shortcut, Ctrl+R, put it in parens for non-latin (~R~)
		new ButtonWidget(this, _title + ".RemoveGameButton", _("~R~emove Game"), _("Remove game from the list. The game data files stay intact"), kRemoveGameCmd, 0, _c("~R~emove Game", "lowres"));
	if (!g_gui.useLowResGUI()) {
		// I18N: Button caption. Mass add games
		addButton->appendEntry(_("Mass Add..."), kMassAddGameCmd);
	} else {
		// I18N: Button caption for lower resolution GUI. Mass add games
		addButton->appendEntry(_c("Mass Add...", "lowres"), kMassAddGameCmd);
	}

	// Search box
	_searchDesc = nullptr;
#ifndef DISABLE_FANCY_THEMES
	_searchPic = nullptr;
	if (g_gui.xmlEval()->getVar("Globals.ShowSearchPic") == 1 && g_gui.theme()->supportsImages()) {
		_searchPic = new GraphicsWidget(this, _title + ".SearchPic", _("Search in game list"));
		_searchPic->setGfxFromTheme(ThemeEngine::kImageSearch);
	} else
#endif
		_searchDesc = new StaticTextWidget(this, _title + ".SearchDesc", _("Search:"));

	_searchWidget = new EditTextWidget(this, _title + ".Search", _search, Common::U32String(), kSearchCmd);
	_searchClearButton = addClearButton(this, _title + ".SearchClearButton", kSearchClearCmd);



	// Create file browser dialog
	_browser = new BrowserDialog(_("Select directory with game data"), true);

	// Create Load dialog
	_loadDialog = new SaveLoadChooser(false);
}

void LauncherDialog::clean() {
	while (_firstWidget) {
		Widget *w = _firstWidget;
		removeWidget(w);
		// This is called from rebuild() which may result from handleCommand being called by
		// a child widget sendCommand call. In such a case sendCommand is still being executed
		// so we should not delete yet the child widget. Thus delay the deletion.
		g_gui.addToTrash(w, this);
	}
	delete _browser;
	delete _loadDialog;
}

void LauncherDialog::rebuild() {
	clean();
	build();
	reflowLayout();
	setDefaultFocusedWidget();
}

int LauncherDialog::run() {
	// Open up
	open();

	// Start processing events
	g_gui.runLoop();

	// Return the result code
	return getResult();
}

void LauncherDialog::open() {
	// Clear the active domain, in case we return to the dialog from a
	// failure to launch a game. Otherwise, pressing ESC will attempt to
	// re-launch the same game again.
	ConfMan.setActiveDomain("");

	CursorMan.popAllCursors();
	Dialog::open();

	updateButtons();
}

void LauncherDialog::close() {
	// Save last selection
	const int sel = getSelected();
	// A package tile that isn't installed has no domain (an empty name)
	if (sel >= 0 && !_domains[sel].empty())
		ConfMan.set("lastselectedgame", _domains[sel], Common::ConfigManager::kApplicationDomain);
	else
		ConfMan.removeKey("lastselectedgame", Common::ConfigManager::kApplicationDomain);

	ConfMan.flushToDisk();
	Dialog::close();
}

struct LauncherEntryComparator {
	bool operator()(const LauncherEntry &x, const LauncherEntry &y) const {
			return scumm_compareDictionary(x.description.c_str(), y.description.c_str()) < 0;
	}
};



void LauncherDialog::addGame() {
	// Allow user to add a new game to the list.
	// 1) show a dir selection dialog which lets the user pick the directory
	//    the game data resides in.
	// 2) try to auto detect which game is in the directory, if we cannot
	//    determine it uniquely present a list of candidates to the user
	//    to pick from
	// 3) Display the 'Edit' dialog for that item, letting the user specify
	//    an alternate description (to distinguish multiple versions of the
	//    game, e.g. 'Monkey German' and 'Monkey English') and set default
	//    options for that game
	// 4) If no game is found in the specified directory, return to the
	//    dialog.

	bool looping;
	do {
		looping = false;

		if (_browser->runModal() > 0) {
			// User made his choice...
#ifdef USE_CLOUD
			Common::Path selectedDirectory = _browser->getResult().getPath();
			Common::Path bannedDirectory = CloudMan.getDownloadLocalDirectory();
			selectedDirectory.removeTrailingSeparators();
			bannedDirectory.removeTrailingSeparators();
			if (!selectedDirectory.empty() && !bannedDirectory.empty() && selectedDirectory.equalsIgnoreCase(bannedDirectory)) {
				MessageDialog alert(_("This directory cannot be used yet, it is being downloaded into!"));
				alert.runModal();
				return;
			}
#endif
			looping = !doGameDetection(_browser->getResult().getPath());
		}
	} while (looping);
}

void LauncherDialog::massAddGame() {
	MessageDialog alert(_("Do you really want to run the mass game detector? "
						  "This could potentially add a huge number of games."), _("Yes"), _("No"));
	if (alert.runModal() == GUI::kMessageOK && _browser->runModal() > 0) {
		ADCacheMan.clear();
		MassAddDialog massAddDlg(_browser->getResult());

		massAddDlg.runModal();

		// Update the ListWidget and force a redraw

		// If new target(s) were added, update the ListWidget and move
		// the selection to to first newly detected game.
		Common::String newTarget = massAddDlg.getFirstAddedTarget();
		if (!newTarget.empty()) {
			updateListing();
			selectTarget(newTarget);
		}

		g_gui.scheduleTopDialogRedraw();
	}
}

Common::String LauncherDialog::getGameConfig(int item, Common::String key) {
	if (_domains[item].empty())
		return "";
	if (ConfMan.hasKey(key, _domains[item])) {
		return ConfMan.get(key, _domains[item]);
	}
	return "";
}

#if defined(ANDROID_BACKEND) || !defined(DISABLE_LAUNCHERDISPLAY_GRID)
// Sizes as a TV's Settings shows them: 1 GB = 1000 MB
static Common::String storageSize(uint64 bytes) {
	if (bytes >= 1000000000ULL)
		return Common::String::format("%.1f GB", bytes / 1e9);
	return Common::String::format("%d MB", (int)((bytes + 500000ULL) / 1000000ULL));
}

#endif

#ifdef ANDROID_BACKEND
// The list of packages a game code gives (WP-145; both builds since CL-010):
// the package store's own folder, written by its Java side
static Common::String packagesFolder() {
	return JNI::getScummVMBasePath() + "/packages/";
}

// The package a library entry was downloaded as: the folder its path is in,
// under packagesFolder(). Empty for any other game
static Common::String packageOf(const Common::String &target) {
	const Common::ConfigManager::Domain *domain = ConfMan.getDomain(target);
	const Common::String folder = packagesFolder();
	Common::String path;
	if (!domain || !domain->tryGetVal("path", path) || !path.hasPrefix(folder))
		return Common::String();
	path = path.substr(folder.size());
	const size_t slash = path.findFirstOf('/');
	if (slash != Common::String::npos)
		path = path.substr(0, slash);
	return path.hasPrefix(".") ? Common::String() : path;
}

// Whether available.json lists a package, so it can be downloaded again
static bool packageOffered(const Common::String &id) {
	Common::FSNode node(Common::Path(packagesFolder() + "available.json", '/'));
	Common::SeekableReadStream *stream = node.exists() ? node.createReadStream() : nullptr;
	if (!stream)
		return false;
	const Common::String text = stream->readString(0, stream->size());
	delete stream;
	Common::JSONValue *root = Common::JSON::parse(text.c_str());
	bool offered = false;
	if (root && root->isObject() && root->asObject().contains("packages") && root->asObject()["packages"]->isArray()) {
		for (const Common::JSONValue *entry : root->asObject()["packages"]->asArray()) {
			if (entry->isObject() && entry->asObject().contains("id") && entry->asObject()["id"]->isString()
				&& entry->asObject()["id"]->asString() == id)
				offered = true;
		}
	}
	delete root;
	return offered;
}

void LauncherDialog::deleteDownload(int item, const Common::String &package) {
	const Common::String size = storageSize(folderBytes(Common::Path(packagesFolder() + package, '/')));
	// I18N: %s is a downloaded game's title, then its size on the device
	Common::U32String message = Common::U32String::format(_("Delete the download of %s? This frees %s."),
		_domainTitles[item].c_str(), size.c_str());
	message += Common::U32String("\n\n");
	if (packageOffered(package))
		message += _("Your saves are kept, and you can get the game again from the library.");
	else
		message += _("Your saves are kept, but this game isn't in the list of downloads now, so you may not be able to get it again.");

	// Every entry that plays from the same files goes with them
	Common::String others;
	for (uint i = 0; i < _domains.size(); ++i)
		if ((int)i != item && !_domains[i].empty() && packageOf(_domains[i]) == package)
			others += "\n" + _domainTitles[i];
	if (!others.empty())
		// I18N: Before a list of games, one per line
		message += Common::U32String("\n\n") + _("These use the same files and are removed too:") + Common::U32String(others);

	MessageDialog alert(message, _("Delete"), _("Cancel"));
	if (alert.runModal() == GUI::kMessageOK)
		JNI::removePackages(package);
}
#endif

void LauncherDialog::updateRemoveButton() {
#ifdef ANDROID_BACKEND
	// Reads Delete Download when every game selected is a downloaded package
	const Common::Array<bool> &selected = getSelectedItems();
	bool any = false, all = true;
	for (uint i = 0; i < selected.size() && i < _domains.size(); ++i) {
		if (selected[i] && !_domains[i].empty()) {
			any = true;
			all = all && !packageOf(_domains[i]).empty();
		}
	}
	const bool downloads = any && all;
	if (downloads != _removeDeletes) {
		_removeDeletes = downloads;
		ButtonWidget *button = (ButtonWidget *)_removeButton;
		button->setLabel(downloads ? _("Delete Download") : _("~R~emove Game"));
		button->setTooltip(downloads ? _("Free the space; saves are kept") : _("Remove game from the list. The game data files stay intact"));
		button->markAsDirty();
	}
#endif
}

void LauncherDialog::removeGame(int item) {
	// A package tile that isn't installed has nothing to remove
	if (item < 0 || _domains[item].empty())
		return;

#ifdef ANDROID_BACKEND
	// Taking only the entry away would leave a download's files on the device
	const Common::String package = packageOf(_domains[item]);
	if (!package.empty()) {
		deleteDownload(item, package);
		return;
	}
#endif

	MessageDialog alert(_("Do you really want to remove this game configuration?"), _("Yes"), _("No"));

	if (alert.runModal() == GUI::kMessageOK) {
		// Get position of game item if grouping is enabled.
		// This will be used to select the next item.
		// If grouping method is None then updateListing() will
		// ignore selPos and use the current selection instead.
		int selPos = -1;
		if (_groupBy != kGroupByNone) {
			selPos = getItemPos(item);
		}

		// Remove the currently selected game from the list
		assert(item >= 0);
		ConfMan.removeGameDomain(_domains[item]);

		// Remove all the add-ons for this game
		const Common::ConfigManager::DomainMap &domains = ConfMan.getGameDomains();
		for (const auto &domain : domains) {
			if (domain._value.getValOrDefault("parent") == _domains[item]) {
				ConfMan.removeGameDomain(domain._key);
			}
		}

		// Write config to disk
		ConfMan.flushToDisk();

		// Update the ListWidget/GridWidget and force a redraw
		updateListing(selPos);
		g_gui.scheduleTopDialogRedraw();
	}
}

void LauncherDialog::removeGamesWithAddons(const Common::StringArray &domainsToRemove) {
	for (const Common::String &domain : domainsToRemove) {
		ConfMan.removeGameDomain(domain);

		// Remove all the add-ons for this game
		const Common::ConfigManager::DomainMap &domains = ConfMan.getGameDomains();
		for (const auto &addonDomain : domains) {
			if (addonDomain._value.getValOrDefault("parent") == domain) {
				ConfMan.removeGameDomain(addonDomain._key);
			}
		}
	}

	// Write config to disk
	ConfMan.flushToDisk();
}

void LauncherDialog::editGame(int item) {
	// Set game specific options. Most of these should be "optional", i.e. by
	// default set nothing and use the global ScummVM settings. E.g. the user
	// can set here an optional alternate music volume, or for specific games
	// a different music driver etc.
	// This is useful because e.g. MonkeyVGA needs AdLib music to have decent
	// music support etc.
	assert(item >= 0);

	EditGameDialog editDialog(_domains[item]);
	if (editDialog.runModal() > 0) {
		// User pressed OK, so make changes permanent

		// Write config to disk
		ConfMan.flushToDisk();

		// Update the ListWidget, reselect the edited game and force a redraw
		updateListing();
		selectTarget(editDialog.getDomain());
		g_gui.scheduleTopDialogRedraw();
	}
}

#ifdef ENABLE_EVENTRECORDER
void LauncherDialog::recordGame(int item) {
	RecorderDialog recorderDialog;
	MessageDialog alert(_("Do you want to load saved game?"),
		_("Yes"), _("No"));
	switch(recorderDialog.runModal(_domains[item])) {
	default:
		// fallthrough intended
	case RecorderDialog::kRecordDialogClose:
		break;
	case RecorderDialog::kRecordDialogPlayback:
		ConfMan.setActiveDomain(_domains[item]);
		close();
		ConfMan.set("record_mode", "playback", Common::ConfigManager::kTransientDomain);
		ConfMan.set("record_file_name", recorderDialog.getFileName(), Common::ConfigManager::kTransientDomain);
		break;
	case RecorderDialog::kRecordDialogRecord:
		ConfMan.setActiveDomain(_domains[item]);
		if (alert.runModal() == GUI::kMessageOK) {
			loadGame(item);
		}
		close();
		g_eventRec.setAuthor(recorderDialog._author);
		g_eventRec.setName(recorderDialog._name);
		g_eventRec.setNotes(recorderDialog._notes);
		ConfMan.set("record_mode", "record", Common::ConfigManager::kTransientDomain);
		break;
	}
}
#endif

void LauncherDialog::loadGame(int item) {
	Common::String target = _domains[item];
	target.toLowercase();

	EngineMan.upgradeTargetIfNecessary(target);

	// Look for the plugin
	const Plugin *enginePlugin = nullptr;
	QualifiedGameDescriptor game = EngineMan.findTarget(target);

#if defined(UNCACHED_PLUGINS) && defined(DYNAMIC_MODULES) && !defined(DETECTION_STATIC)
	// Unload all MetaEnginesDetection if we're using uncached plugins to save extra memory.
	PluginMan.unloadDetectionPlugin();
#endif

	enginePlugin = PluginMan.findEnginePlugin(game.engineId);
	if (enginePlugin) {
		assert(enginePlugin->getType() == PLUGIN_TYPE_ENGINE);
		const MetaEngine &metaEngine = enginePlugin->get<MetaEngine>();
		if (metaEngine.hasFeature(MetaEngine::kSupportsListSaves) &&
			metaEngine.hasFeature(MetaEngine::kSupportsLoadingDuringStartup)) {
			int slot = _loadDialog->runModalWithMetaEngineAndTarget(&metaEngine, target);
			if (slot >= 0) {
				ConfMan.setActiveDomain(_domains[item]);
				ConfMan.setInt("save_slot", slot, Common::ConfigManager::kTransientDomain);
				close();
			}
		} else {
			MessageDialog dialog
				(_("This game does not support loading games from the launcher."));
			dialog.runModal();
		}
	} else {
		// I18N: In a packaged app built on ScummVM. %s is the app's name
		MessageDialog dialog(nameString(_("ScummVM could not find any engine capable of running the selected game!"), _("%s could not find any engine capable of running the selected game!")));
		dialog.runModal();
	}

	PluginMan.loadDetectionPlugin(); // only for uncached manager
}

Common::Array<LauncherEntry> LauncherDialog::generateEntries(const Common::ConfigManager::DomainMap &domains, bool skipAddOns) {
	Common::Array<LauncherEntry> domainList;
	for (const auto &domain : domains) {
		// Do not list temporary targets added when starting a game from the command line
		if (domain._value.contains("id_came_from_command_line"))
			continue;

		if (skipAddOns && domain._value.contains("parent"))
			continue;

		Common::String description;
		Common::String title;

		if (!domain._value.tryGetVal("description", description)) {
			QualifiedGameDescriptor g = EngineMan.findTarget(domain._key);
			if (!g.description.empty())
				description = g.description;
		}

		Common::String engineid = domain._value.getValOrDefault("engineid");

		Common::String gameid;
		if (!domain._value.tryGetVal("gameid", gameid)) {
			gameid = domain._key;
		}

		Common::StringMap &engineMap = _engines[engineid];
		if (!engineMap.contains(gameid)) {
			const Plugin *plugin = EngineMan.findDetectionPlugin(engineid);
			if (plugin) {
				PlainGameDescriptor gd = plugin->get<MetaEngineDetection>().findGame(gameid.c_str());
				if (gd.description)
					engineMap[gameid] = gd.description;
			}
		}

		// Either game description or empty (default) string
		title = engineMap[gameid];

		// This is not reliable
		if (!title.empty() && gameid.contains("-demo"))
			title += " (Demo)";

		if (description.empty()) {
			description = Common::String::format("Unknown (target %s, gameid %s)", domain._key.c_str(), gameid.c_str());
		}

		if (title.empty())
			title = description;
		if (!description.empty())
			domainList.push_back(LauncherEntry(domain._key, engineid, gameid, description, title, &domain._value));
	}

	// Now sort the list in dictionary order
	Common::sort(domainList.begin(), domainList.end(), LauncherEntryComparator());

	return domainList;
}

void LauncherDialog::handleKeyDown(Common::KeyState state) {
	Dialog::handleKeyDown(state);
}

void LauncherDialog::handleKeyUp(Common::KeyState state) {
	Dialog::handleKeyUp(state);
	updateButtons();
}

void LauncherDialog::handleOtherEvent(const Common::Event &evt) {
	Dialog::handleOtherEvent(evt);
	if (evt.type == Common::EVENT_DROP_FILE) {
		// If the path is a file, take the parent directory for the detection
		Common::Path path = evt.path;
		Common::FSNode node(path);
		if (!node.isDirectory())
			path = node.getParent().getPath();
		doGameDetection(path);
	}
}

bool LauncherDialog::doGameDetection(const Common::Path &path) {
	// Allow user to add a new game to the list.
	// 2) try to auto detect which game is in the directory, if we cannot
	//    determine it uniquely present a list of candidates to the user
	//    to pick from
	// 3) Display the 'Edit' dialog for that item, letting the user specify
	//    an alternate description (to distinguish multiple versions of the
	//    game, e.g. 'Monkey German' and 'Monkey English') and set default
	//    options for that game
	// 4) If no game is found in the specified directory, return to the
	//    dialog.

	// User made his choice...
	Common::FSNode dir(path);
	Common::FSList files;
	if (!dir.getChildren(files, Common::FSNode::kListAll)) {
		// I18N: In a packaged app built on ScummVM. %s is the app's name
		Common::U32String msg(nameString(_("ScummVM couldn't open the specified directory!"), _("%s couldn't open the specified directory!")));
#ifdef ANDROID_BACKEND
		msg += Common::U32String("\n\n");
		// I18N: In a packaged app built on ScummVM. %s is the app's name
		msg += nameString(_("Have you given ScummVM access rights to this directory? Press the help button [?] on the top for detailed instructions"), _("Have you given %s access rights to this directory? Press the help button [?] on the top for detailed instructions"));
#endif
		MessageDialog alert(msg);
		alert.runModal();
		return true;
	}

	// ...so let's determine a list of candidates, games that
	// could be contained in the specified directory.
	DetectionResults detectionResults = EngineMan.detectGames(files);

	if (detectionResults.foundUnknownGames()) {
		Common::U32String report = detectionResults.generateUnknownGameReport(false, 80);
		g_system->logMessage(LogMessageType::kInfo, report.encode().c_str());
	}

	Common::Array<DetectedGame> candidates = detectionResults.listDetectedGames();

	int idx;
	if (candidates.empty()) {
		// No game was found in the specified directory
		// I18N: In a packaged app built on ScummVM. %s is the app's name
		Common::U32String msg(nameString(_("ScummVM could not find any game in the specified directory!"), _("%s could not find any game in the specified directory!")));
#ifdef ANDROID_BACKEND
		msg += Common::U32String("\n\n");
		// I18N: In a packaged app built on ScummVM. %s is the app's name
		msg += nameString(_("Have you given ScummVM access rights to this directory? Press the help button [?] on the top for detailed instructions"), _("Have you given %s access rights to this directory? Press the help button [?] on the top for detailed instructions"));
#endif
		MessageDialog alert(msg);
		alert.runModal();
		idx = -1;
		return false;
	} else if (candidates.size() == 1) {
		// Exact match
		idx = 0;
	} else {
		// Display the candidates to the user and let her/him pick one
		Common::U32StringArray list;
		for (idx = 0; idx < (int)candidates.size(); idx++) {
			Common::U32String description = candidates[idx].description;

			if (candidates[idx].hasUnknownFiles) {
				description += Common::U32String(" - ");
				// I18N: Unknown game variant
				description += _("Unknown variant");
			}

			list.push_back(description);
		}

		ChooserDialog dialog(_("Pick the game:"));
		dialog.setList(list);
		idx = dialog.runModal();
	}

	if (0 <= idx && idx < (int)candidates.size()) {
		const DetectedGame &result = candidates[idx];

		if (result.hasUnknownFiles) {
			UnknownGameDialog dialog(result);

			bool cancel = dialog.runModal() == -1;
			if (cancel) {
				idx = -1;
			}
		}
	}

	if (0 <= idx && idx < (int)candidates.size()) {
		const DetectedGame &result = candidates[idx];
		if (result.isAddOn) {
			Engine::errorAddingAddOnWithoutBaseGame(result.description, result.gameId);
			return true;
		}

		Common::String domain = EngineMan.createTargetForGame(result);

		// Display edit dialog for the new entry
		EditGameDialog editDialog(domain);
		if (editDialog.runModal() > 0) {
			// User pressed OK, so make changes permanent

			// Write config to disk
			ConfMan.flushToDisk();

			// Update the ListWidget, select the new item, and force a redraw
			updateListing();
			selectTarget(editDialog.getDomain());
			g_gui.scheduleTopDialogRedraw();
		} else {
			// User aborted, remove the new domain again. Write the config to
			// disk too: building the edit dialog may already have, with the new
			// domain in it (an engine's registerDefaultSettings() can flush),
			// and the game would then come back on the next start.
			ConfMan.removeGameDomain(domain);
			ConfMan.flushToDisk();
		}

	}

	return true;
}

void LauncherDialog::handleCommand(CommandSender *sender, uint32 cmd, uint32 data) {
	int item = getSelected();
	// A package tile that isn't installed (an empty domain name, WP-145) is no
	// game to start, edit, load or remove: treat it as no selection
	if (item >= 0 && item < (int)_domains.size() && _domains[item].empty())
		item = -1;
	bool isAddOn = false;
	if (item >= 0) {
		Common::ConfigManager::Domain *domain = ConfMan.getDomain(_domains[item]);
		isAddOn = domain && domain->contains("parent");
	}

	switch (cmd) {
	case kAddGameCmd:
		addGame();
		break;
	case kMassAddGameCmd:
		massAddGame();
		break;
#if defined(USE_DLC)
	case kDownloadGameCmd: {
		DLCsDialog downloader;
		downloader.runModal();
		}
		break;
#endif
	case kRemoveGameCmd:
		if (item < 0 || isAddOn) return;
		removeGame(item);
		break;
	case kEditGameCmd:
		if (item < 0 || isAddOn) return;
		editGame(item);
		break;
	case kLoadGameCmd:
		if (item < 0 || isAddOn) return;
		loadGame(item);
		break;
#ifdef ENABLE_EVENTRECORDER
	case kRecordGameCmd:
		if (item < 0) return;
		recordGame(item);
		break;
#endif
	case kOptionsCmd: {
		GlobalOptionsDialog options(this);
		options.runModal();
		}
		break;
	case kAboutCmd: {
		AboutDialog about;
		about.runModal();
		}
		break;
	case kStartCmd:
		// Start the selected game. With none, or an add-on, there's nothing
		// to start.
		if (item < 0 || isAddOn) {
			g_gui.playUiSound(GuiManager::kUiSoundBonk);
			return;
		}
		ConfMan.setActiveDomain(_domains[item]);
		close();
		break;
	case kQuitCmd:
		ConfMan.setActiveDomain("");
		setResult(-1);
		close();
		break;
	case kHelpCmd: {
		HelpDialog dlg;
		dlg.runModal();
		}
		break;
#ifndef DISABLE_LAUNCHERDISPLAY_GRID
	case kGridSwitchCmd:
		setResult(kSwitchLauncherDialog);
		ConfMan.set("gui_launcher_chooser", "grid", Common::ConfigManager::kApplicationDomain);
		close();
		break;
	case kListSwitchCmd:
		setResult(kSwitchLauncherDialog);
		ConfMan.set("gui_launcher_chooser", "list", Common::ConfigManager::kApplicationDomain);
		close();
		break;
#endif
	default:
		Dialog::handleCommand(sender, cmd, data);
	}
}

/** The part of the logo that's seen: its picture can have a clear margin. */
static Common::Rect visibleLogo(const Widget *logo) {
	const Common::Rect whole(logo->getRelX(), logo->getRelY(), logo->getRelX() + logo->getWidth(), logo->getRelY() + logo->getHeight());
	const Common::SharedPtr<Graphics::ManagedSurface> picture = g_gui.theme()->getImageSurface(ThemeEngine::kImageLogo);
	if (!picture || !picture->getPixels())
		return whole;
	int left = picture->w, right = -1;
	for (int y = 0; y < picture->h; ++y) {
		for (int x = 0; x < picture->w; ++x) {
			byte a, r, g, b;
			picture->format.colorToARGB(picture->getPixel(x, y), a, r, g, b);
			if (a) {
				left = MIN(left, x);
				right = MAX(right, x);
			}
		}
	}
	if (right < left)
		return whole;
	const int x = logo->getRelX() + (logo->getWidth() - picture->w) / 2;
	return Common::Rect(x + left, whole.top, x + right + 1, whole.bottom);
}

void LauncherDialog::handleTickle() {
	Dialog::handleTickle();
	if (g_gui.holidayLook().takeBirthdayGreeting()) {
		BirthdayGreeting greeting(g_gui.holidayLook().birthdayNames());
		greeting.runModal();
	}
	if (g_system->getMillis() - _birthdayChecked >= 250)
		updateBirthdayBadge();
}

void LauncherDialog::updateBirthdayBadge() {
	_birthdayChecked = g_system->getMillis();
	const HolidayLook &look = g_gui.holidayLook();
	const Common::String key = look.birthdayNames().empty() ? Common::String() : "on " + look.getKey();
	if (key == _birthdayBadgeKey)
		return;
	_birthdayBadgeKey = key;

	const Widget *logo = findWidget(Common::String(_title + ".Logo").c_str());
	const Widget *help = findWidget(Common::String(_title + ".HelpButton").c_str());
	Common::SharedPtr<Graphics::ManagedSurface> balloon;
	if (!key.empty() && logo && help) {
		// Right of the logo, and no wider than what else is there allows
		const Common::Rect seen = visibleLogo(logo);
		const int gap = help->getHeight() / 4;
		const int x = seen.right + gap, y = help->getRelY();
		const int h = MIN<int>(seen.bottom - y, help->getHeight() * 5 / 2);
		int right = _w;
		for (Widget *w = _firstWidget; w; w = w->next()) {
			if (w != _birthdayBadge && w != logo && w->isVisible() && w->getRelX() + w->getWidth() > x &&
					w->getRelY() < y + h && w->getRelY() + w->getHeight() > y)
				right = MIN<int>(right, w->getRelX());
		}
		balloon = drawBalloon(right - gap - x, h, look.getColor("focus"));
		_birthdayBadge->setPos(x, y);
	}
	_birthdayBadge->setVisible(balloon != nullptr);
	_birthdayBadge->clearGfx();
	if (balloon)
		_birthdayBadge->setGfx(balloon);
	g_gui.scheduleTopDialogRedraw();
}

void LauncherDialog::reflowLayout() {
	if (getType() == kLauncherDisplayGrid && !g_gui.xmlEval()->getVar("Globals.GridSupported", 0)) {
		setResult(kSwitchLauncherDialog);
		close();
		return;
	}
#ifndef DISABLE_FANCY_THEMES
	if (g_gui.xmlEval()->getVar("Globals.ShowLauncherLogo") == 1 && g_gui.theme()->supportsImages()) {
		StaticTextWidget *ver = (StaticTextWidget *)findWidget(Common::String(_title + ".Version").c_str());
		if (ver) {
			ver->setAlign(g_gui.xmlEval()->getWidgetTextHAlign(_title + ".Version"));
			ver->setLabel(launcherVersionLine());
		}

		if (!_logo)
			_logo = new GraphicsWidget(this, _title + ".Logo");
		_logo->setGfxFromTheme(ThemeEngine::kImageLogo);
	} else {
		StaticTextWidget *ver = (StaticTextWidget *)findWidget(Common::String(_title + ".Version").c_str());
		if (ver) {
			ver->setAlign(g_gui.xmlEval()->getWidgetTextHAlign(_title + ".Version"));
			ver->setLabel(launcherVersionLine());
		}

		if (_logo) {
			removeWidget(_logo);
			g_gui.addToTrash(_logo, this);
			_logo = nullptr;
		}
	}

	if (g_gui.xmlEval()->getVar("Globals.ShowSearchPic") == 1 && g_gui.theme()->supportsImages()) {
		if (!_searchPic)
			_searchPic = new GraphicsWidget(this, _title + ".SearchPic", _("Search in game list"));
		_searchPic->setGfxFromTheme(ThemeEngine::kImageSearch);

		if (_searchDesc) {
			removeWidget(_searchDesc);
			g_gui.addToTrash(_searchDesc, this);
			_searchDesc = nullptr;
		}

		if (!_groupPic)
			_groupPic = new GraphicsWidget(this, _title + ".GroupPic");
		_groupPic->setGfxFromTheme(ThemeEngine::kImageGroup);

		if (_grpChooserDesc) {
			removeWidget(_grpChooserDesc);
			g_gui.addToTrash(_grpChooserDesc, this);
			_grpChooserDesc = nullptr;
		}

	} else {
		if (!_searchDesc)
			_searchDesc = new StaticTextWidget(this, _title + ".SearchDesc", _("Search:"));

		if (_searchPic) {
			removeWidget(_searchPic);
			g_gui.addToTrash(_searchPic, this);
			_searchPic = nullptr;
		}

		if (!_grpChooserDesc)
			_grpChooserDesc = new StaticTextWidget(this, _title + ".SearchDesc", _("Group:"));

		if (_groupPic) {
			removeWidget(_groupPic);
			g_gui.addToTrash(_groupPic, this);
			_groupPic = nullptr;
		}
	}

	removeWidget(_searchClearButton);
	g_gui.addToTrash(_searchClearButton, this);
	_searchClearButton = addClearButton(this, _title + ".SearchClearButton", kSearchClearCmd);
#endif

	if (g_gui.xmlEval()->getVar("Globals.Launcher.ShowMainHelp") == 1) {
		if (!_mainHelpButton)
			_mainHelpButton = new ButtonWidget(this, _title + ".MainHelpButton", _("Help"), _("General help"), kHelpCmd);
	} else {
		if (_mainHelpButton) {
			removeWidget(_mainHelpButton);
			g_gui.addToTrash(_mainHelpButton, this);
			_mainHelpButton = nullptr;
		}
	}

#ifndef DISABLE_LAUNCHERDISPLAY_GRID
	addLayoutChooserButtons();
#endif

	Dialog::reflowLayout();
	// The badge's place depends on the others'
	_birthdayBadgeKey = "?";
}

#ifndef DISABLE_LAUNCHERDISPLAY_GRID
void LauncherDialog::updateButtons() {
}
void LauncherDialog::addLayoutChooserButtons() {
	if (_listButton) {
		removeWidget(_listButton);
		g_gui.addToTrash(_listButton, this);
		_listButton = nullptr;
	}

	if (_gridButton) {
		removeWidget(_gridButton);
		g_gui.addToTrash(_gridButton, this);
		_gridButton = nullptr;
	}

	if (!g_gui.xmlEval()->getVar("Globals.GridSupported", 0))
		return;

	_listButton = createSwitchButton(_title + ".ListSwitch", Common::U32String("L"), _("List view"), ThemeEngine::kImageList, kListSwitchCmd);
	_gridButton = createSwitchButton(_title + ".GridSwitch", Common::U32String("G"), _("Grid view"), ThemeEngine::kImageGrid, kGridSwitchCmd);
}

ButtonWidget *LauncherDialog::createSwitchButton(const Common::String &name, const Common::U32String &desc, const Common::U32String &tooltip, const char *image, uint32 cmd) {
	ButtonWidget *button;

#ifndef DISABLE_FANCY_THEMES
	if (g_gui.xmlEval()->getVar("Globals.ShowChooserPics") == 1 && g_gui.theme()->supportsImages()) {
		button = new PicButtonWidget(this, name, tooltip, cmd);
		((PicButtonWidget *)button)->setGfxFromTheme(image);
	} else
#endif
		button = new ButtonWidget(this, name, desc, tooltip, cmd);

	return button;
}
#endif // !DISABLE_LAUNCHERDISPLAY_GRID

bool LauncherDialog::checkModifier(int checkedModifier) {
	int modifiers = g_system->getEventManager()->getModifierState();
	return (modifiers & checkedModifier) != 0;
}

#pragma mark -

LauncherChooser::LauncherChooser() : _impl(nullptr) {
}

LauncherChooser::~LauncherChooser() {
	delete _impl;
	_impl = nullptr;
}

#ifndef DISABLE_LAUNCHERDISPLAY_GRID
LauncherDisplayType getRequestedLauncherType() {
	const Common::String &userConfig = ConfMan.get("gui_launcher_chooser", Common::ConfigManager::kApplicationDomain);
	// If grid needs to be disabled on certain resolutions,
	// those conditions need to be added here
	if (userConfig.equalsIgnoreCase("grid") && g_gui.xmlEval()->getVar("Globals.GridSupported", 0)) {
		return kLauncherDisplayGrid;
	} else {
		return kLauncherDisplayList;
	}
}
#endif // !DISABLE_LAUNCHERDISPLAY_GRID

#ifndef DISABLE_LAUNCHERDISPLAY_GRID
#if !defined(ANDROID_BACKEND) && defined(USE_HTTP)
// Whether a's dotted numbers come before b's ("2026.4.1" before "2026.10");
// a part that isn't a number ends the comparison
static bool versionIsOlder(const Common::String &a, const Common::String &b) {
	const char *pa = a.c_str();
	const char *pb = b.c_str();
	while (Common::isDigit(*pa) || Common::isDigit(*pb)) {
		uint32 na = 0, nb = 0;
		while (Common::isDigit(*pa))
			na = na * 10 + (*pa++ - '0');
		while (Common::isDigit(*pb))
			nb = nb * 10 + (*pb++ - '0');
		if (na != nb)
			return na < nb;
		if (*pa == '.')
			++pa;
		if (*pb == '.')
			++pb;
	}
	return false;
}

// One look at a packaged app's update file (its config key
// "app_update_url"): JSON with "version" and the "url" of the page to get it
// from. The connection manager answers on its own thread, so the answer is
// kept here for the launcher to show on the GUI's; whichever of the two lets
// go last deletes it.
class UpdateCheck {
public:
	enum State { kPending, kFound, kFailed };

	UpdateCheck() : _state(kPending), _refs(2) {}

	void start(const Common::String &url) {
		Networking::HttpJsonRequest *request = new Networking::HttpJsonRequest(
			new Common::Callback<UpdateCheck, const Networking::JsonResponse &>(this, &UpdateCheck::onJson),
			new Common::Callback<UpdateCheck, const Networking::ErrorResponse &>(this, &UpdateCheck::onError),
			url);
		ConnMan.addRequest(request);
	}

	State state() {
		Common::StackLock lock(_mutex);
		return _state;
	}
	const Common::String &latest() const { return _latest; }
	const Common::String &page() const { return _page; }

	void release() {
		bool last;
		{
			Common::StackLock lock(_mutex);
			last = --_refs == 0;
		}
		if (last)
			delete this;
	}

private:
	Common::Mutex _mutex;
	State _state;
	int _refs;
	Common::String _latest;
	Common::String _page;

	void finish(State state) {
		{
			Common::StackLock lock(_mutex);
			if (_state != kPending)
				return;
			_state = state;
		}
		release();
	}

	void onJson(const Networking::JsonResponse &response) {
		const Common::JSONValue *json = response.value;
		if (!json || !json->isObject()) {
			finish(kFailed);
			return;
		}
		const Common::JSONObject &root = json->asObject();
		if (!root.contains("version") || !root["version"]->isString()) {
			finish(kFailed);
			return;
		}
		_latest = root["version"]->asString();
		if (root.contains("url") && root["url"]->isString())
			_page = root["url"]->asString();
		debug(1, "Updates: the update file names version %s", _latest.c_str());
		finish(kFound);
	}

	void onError(const Networking::ErrorResponse &error) {
		debug(1, "Updates: no update file (HTTP %ld)", error.httpResponseCode);
		finish(kFailed);
	}
};
#elif !defined(ANDROID_BACKEND)
class UpdateCheck;
#endif

class LauncherGrid : public LauncherDialog {
public:
	LauncherGrid(const Common::String &title);
	~LauncherGrid() override;

	void handleCommand(CommandSender *sender, uint32 cmd, uint32 data) override;
	void handleKeyDown(Common::KeyState state) override;

	LauncherDisplayType getType() const override { return kLauncherDisplayGrid; }

protected:
	void updateSelectionAfterRemoval() override;
	const Common::Array<bool>& getSelectedItems() const override;
	void updateListing(int selPos = -1) override;
	int getItemPos(int item) override;
	void groupEntries(const Common::Array<LauncherEntry> &metadata);
	void updateButtons() override;
	void selectTarget(const Common::String &target) override;
	int getSelected() override;
	void build() override;
	void handleTickle() override;
	void reflowLayout() override;
#ifdef ANDROID_BACKEND
	void addGame() override;
#endif
private:
	GridWidget       *_grid;
	SliderWidget     *_gridItemSizeSlider;
	StaticTextWidget *_gridItemSizeLabel;
	// What the library's games take and what's free on the TV or computer,
	// right of the icons-per-row slider: on Android, and in a packaged app
	// elsewhere. Placed by reflowLayout, as themes have no layout for it
	StaticTextWidget *_storageLabel = nullptr;
	// Bytes in each game folder already measured, so listing again is quick
	Common::HashMap<Common::String, uint64> _folderBytes;

	void updateStorageLabel(const Common::StringArray &paths);

	// A packaged app: its website (config key "app_site") as a QR code, top
	// right, that opens the site when clicked. Placed by reflowLayout, as
	// themes have no layout for it
	PicButtonWidget *_siteCode = nullptr;
	int _siteCodeSide = 0;
	int _siteCodeDrawn = 0;

	void drawSiteCode();

	// A packaged app: today's date, small in the bottom right corner. Placed by
	// reflowLayout, as themes have no layout for it
	StaticTextWidget *_dateLabel = nullptr;
	int _dateShown = 0;
	uint32 _dateChecked = 0;
	void updateDate();

#ifdef ANDROID_BACKEND
	// Opens the catalog, in a build that has one. Placed by reflowLayout, as
	// themes have no layout for it
	ButtonWidget *_catalogButton = nullptr;
	// Links the TV to an account, in a build that has them; under the catalog's,
	// as the logo leaves no room beside it
	ButtonWidget *_accountButton = nullptr;
	void placeTopButtons(int16 right, int16 y, int16 w, int16 h);
	// A packaged app: the Google Play user, or a way to pick one. Under the help button
	ButtonWidget *_playUserButton = nullptr;
	void placePlayUser();
	void updatePlayUser();
	// The games on the home screen, for the catalog to show as owned
	Common::StringArray _libraryGames;
#endif

#ifndef ANDROID_BACKEND
	// On a computer, a Check for Updates button beside the QR code when the
	// app has "app_update_url". Android leaves updates to the store
	ButtonWidget *_updatesButton = nullptr;
	UpdateCheck *_updateCheck = nullptr;

	void checkForUpdates();
	void showUpdateResult();
#endif

	// Test builds on Android (WP-145): the package id behind each entry, in
	// step with _domains. Set for a Get tile and for a game whose package has
	// a newer version (Update); "" for every other game
	Common::StringArray _packageIds;
	// The Google Play app id behind each Buy tile, in step with _domains;
	// "" for every other entry
	Common::StringArray _playIds;
	// The app id behind each storybook's Open tile, in step with _domains; ""
	// for every other entry
	Common::StringArray _bookIds;
#ifdef ANDROID_BACKEND
	// packages/available.json, as last read, and when it was last checked
	Common::String _availableStamp;
	uint32 _availableChecked = 0;
	// store/games.json, as last read
	Common::String _storeStamp;
	// books/installed.json, as last read
	Common::String _booksStamp;

	void addPackageTiles(Common::Array<LauncherEntry> &domainList, Common::Array<GridItemInfo> &gridList,
						 const Common::StringArray &paths);
	void addStoreTiles(Common::Array<LauncherEntry> &domainList, Common::Array<GridItemInfo> &gridList);
	void addBookTiles(Common::Array<LauncherEntry> &domainList, Common::Array<GridItemInfo> &gridList);
#endif
	void installSelectedPackage();
	void openSelectedListing();
	void openSelectedBook();
};
#endif // !DISABLE_LAUNCHERDISPLAY_GRID


void LauncherChooser::selectLauncher() {
#ifndef DISABLE_LAUNCHERDISPLAY_GRID
	LauncherDisplayType requestedType = getRequestedLauncherType();
	if (!_impl || _impl->getType() != requestedType) {
		delete _impl;
		_impl = nullptr;

		switch (requestedType) {
		case kLauncherDisplayGrid:
			_impl = new LauncherGrid("LauncherGrid");
			break;

		default:
			// fallthrough intended
		case kLauncherDisplayList:
#endif // !DISABLE_LAUNCHERDISPLAY_GRID
			_impl = new LauncherSimple("Launcher");
#ifndef DISABLE_LAUNCHERDISPLAY_GRID
			break;
		}
	}
#endif // !DISABLE_LAUNCHERDISPLAY_GRID
}

int LauncherChooser::runModal() {
	if (!_impl)
		return -1;

	int ret;
	do {
		ret = _impl->run();
		if (ret == kSwitchLauncherDialog) {
			Common::StringArray selectedDomains;
			const Common::Array<bool> &selections = _impl->getSelectedItems();
			const Common::StringArray &domains = _impl->getDomains();
			for (uint i = 0; i < selections.size() && i < domains.size(); ++i) {
				if (selections[i]) {
					selectedDomains.push_back(domains[i]);
				}
			}

			selectLauncher();

			if (_impl && !selectedDomains.empty()) {
				const Common::StringArray &newDomains = _impl->getDomains();
				Common::Array<bool> &newSelections = const_cast<Common::Array<bool>&>(_impl->getSelectedItems());
				for (const auto &domain : selectedDomains) {
					for (uint i = 0; i < newDomains.size(); ++i) {
						if (newDomains[i] == domain) {
							if (i < newSelections.size())
								newSelections[i] = true;
							break;
						}
					}
				}
			}
		}
	} while (ret < -1);
	return ret;
}

#pragma mark -

static const int kSelPosGroupingChange = -2;

LauncherSimple::LauncherSimple(const Common::String &title)
	: LauncherDialog(title),
	_list(nullptr), _listInitialized(false) {
	build();
}

LauncherSimple::~LauncherSimple() {
	_list->saveClosedGroups(Common::U32String(groupingModes[_groupBy].name));
}

void LauncherSimple::selectTarget(const Common::String &target) {
	if (!target.empty()) {
		int itemToSelect = 0;
		Common::StringArray::const_iterator iter;
		for (iter = _domains.begin(); iter != _domains.end(); ++iter, ++itemToSelect) {
			if (target == *iter) {
				_list->setSelected(itemToSelect);
				break;
			}
		}
	}
}

int LauncherSimple::getSelected() { return _list->getSelected(); }

const Common::Array<bool>& LauncherSimple::getSelectedItems() const {
	return _list->getSelectedItems();
}

void LauncherSimple::build() {
	LauncherDialog::build();

	_startButton =
		new ButtonWidget(this, "Launcher.StartButton", _("~S~tart"), _("Start selected game"), kStartCmd);

	DropdownButtonWidget *loadButton =
	        new DropdownButtonWidget(this, "Launcher.LoadGameButton", _("~L~oad..."), _("Load saved game for selected game"), kLoadGameCmd);
#ifdef ENABLE_EVENTRECORDER
	loadButton->appendEntry(_("Record..."), kRecordGameCmd);
#endif
	_loadButton = loadButton;

	// Add edit button
	_editButton =
		new ButtonWidget(this, "Launcher.EditGameButton", _("~G~ame Options..."), _("Change game options"), kEditGameCmd, 0, _c("~G~ame Opts...", "lowres"));

	// Add list with game titles
	_list = new GroupedListWidget(this, "Launcher.GameList", Common::U32String(), kListSearchCmd);
	_list->setEditable(false);
	_list->enableDictionarySelect(true);
	_list->setNumberingMode(kListNumberingOff);
	_list->setFilterMatcher(LauncherFilterMatcher, this);
	_list->setMultiSelectEnabled(true);

	// Populate the list
	updateListing();

	// Restore last selection
	Common::String last(ConfMan.get("lastselectedgame", Common::ConfigManager::kApplicationDomain));
	selectTarget(last);

	// En-/disable the buttons depending on the list selection
	updateButtons();
}

void LauncherSimple::updateListing(int selPos) {
	Common::U32StringArray l;
	const int numEntries = ConfMan.getInt("gui_list_max_scan_entries");

	// Retrieve a list of all games defined in the config file
	_domains.clear();
	_domainTitles.clear();
	const Common::ConfigManager::DomainMap &domains = ConfMan.getGameDomains();
	const bool scanEntries = (numEntries == -1) || ((int)domains.size() <= numEntries);

	// Turn it into a sorted list of entries
	Common::Array<LauncherEntry> domainList = generateEntries(domains, false);
	Common::HashMap<Common::String, Common::Array<const LauncherEntry*>> addOnsMap;

	for (const auto &curDomain : domainList) {
		Common::String parentDomain;
		if (curDomain.domain->tryGetVal("parent", parentDomain)) {
			Common::Array<const LauncherEntry*> &gameAddOns = addOnsMap.getOrCreateVal(parentDomain);
			gameAddOns.push_back(&curDomain);
		}
	}

	if (!addOnsMap.empty()) {
		// Rebuild the list by adding add-ons just next to their parent game
		Common::Array<LauncherEntry> newDomainList;
		for (const auto &curDomain : domainList) {
			if (curDomain.domain->contains("parent"))
				continue;

			newDomainList.push_back(curDomain);
			Common::Array<const LauncherEntry*> gameAddOns;
			if (addOnsMap.tryGetVal(curDomain.key, gameAddOns)) {
				// Add add-ons for this game
				for (const auto *addOn : gameAddOns) {
					newDomainList.push_back(*addOn);
				}
			}
		}

		domainList = newDomainList;
	}

	// And fill out our structures
	for (const auto &curDomain : domainList) {
		ThemeEngine::FontColor color = ThemeEngine::kFontColorNormal;

		if (scanEntries) {
			Common::String path;
			if (!curDomain.domain->tryGetVal("path", path) || !Common::FSNode(Common::Path::fromConfig(path)).isDirectory()) {
				color = ThemeEngine::kFontColorAlternate;
				// If more conditions which grey out entries are added we should consider
				// enabling this so that it is easy to spot why a certain game entry cannot
				// be started.

				// description += Common::String::format(" (%s)", _("Not found"));
			}
		}

		bool isAddOn = curDomain.domain->contains("parent");
		if (isAddOn)
			color = ThemeEngine::kFontColorAlternate;

		Common::U32String gameDesc = GUI::ListWidget::getThemeColor(color) + Common::U32String(curDomain.description);

		if (isAddOn)
			gameDesc += Common::U32String(" - ") + _("Add-on");

		l.push_back(gameDesc);
		_domains.push_back(curDomain.key);
		_domainTitles.push_back(curDomain.description);
	}

	const int oldSel = _list->getSelected();

	Common::Array<bool> savedSelection;
	const bool restoringGroupedSelection = (selPos == kSelPosGroupingChange);

	if (restoringGroupedSelection) {
		savedSelection = _list->saveSelection();
	}

	/* Preserve the current collapsed groups before rebuilding the grouped list
	 * Skip this on the very first call as it would overwrite the config state
	 * saved by the previous view's destructor */
	if (_groupBy != kGroupByNone && _listInitialized) {
		_list->saveClosedGroups(Common::U32String(groupingModes[_groupBy].name));
	}
	_listInitialized = true;

	_list->setList(l);

	groupEntries(domainList);

	// Restore collapsed groups after rebuilding
	_list->loadClosedGroups(Common::U32String(groupingModes[_groupBy].name));

	// Update the filter settings, those are lost when "setList"
	// is called.
	_list->setFilter(_searchWidget->getEditString());

	if (restoringGroupedSelection) {
		_list->loadSelection(savedSelection);
	} else if (_groupBy != kGroupByNone && selPos != -1) {
		_list->setSelected(_list->getNewSel(selPos));
	} else if (oldSel < (int)l.size() && oldSel >= 0) {
		_list->setSelected(oldSel);	// Restore the old selection
	} else if (oldSel != -1) {
		// Select the last entry if the list has been reduced
		_list->setSelected(_list->getList().size() - 1);
	}
	updateButtons();
}

int LauncherSimple::getItemPos(int item) {
	return _list->getItemPos(item);
}

void LauncherSimple::groupEntries(const Common::Array<LauncherEntry> &metadata) {
	Common::U32StringArray attrs;
	Common::StringMap metadataNames;
	_list->setGroupsVisibility(true);
	switch (_groupBy) {
	case kGroupByFirstLetter: {
		for (const auto &entry : metadata) {
			attrs.push_back(entry.description.substr(0, 1));
		}
		_list->setGroupHeaderFormat(Common::U32String(""), Common::U32String("..."));
		break;
	}
	case kGroupByEngine: {
		for (const auto &entry : metadata) {
			attrs.push_back(entry.engineid);
		}
		_list->setGroupHeaderFormat(Common::U32String(""), Common::U32String(""));
		// I18N: List grouping when no engine is specified
		metadataNames[""] = _("Unknown Engine");
		Common::HashMap<Common::String, MetadataEngine, Common::IgnoreCase_Hash, Common::IgnoreCase_EqualTo>::iterator i = _metadataParser._engineInfo.begin();
		for (; i != _metadataParser._engineInfo.end(); ++i) {
			if (i->_value.alt_name.empty()) {
				metadataNames[i->_key] = i->_value.name;
			} else {
				metadataNames[i->_key] = Common::String::format("%s (%s)", i->_value.name.c_str(), i->_value.alt_name.c_str());
			}
		}
		break;
	}
	case kGroupByCompany: {
		for (const auto &entry : metadata) {
			attrs.push_back(_metadataParser._gameInfo[buildQualifiedGameName(entry.engineid, entry.gameid)].company_id);
		}
		_list->setGroupHeaderFormat(Common::U32String(""), Common::U32String(""));
		// I18N: List grouping when no publisher is specified
		metadataNames[""] = _("Unknown Publisher");
		Common::HashMap<Common::String, MetadataCompany, Common::IgnoreCase_Hash, Common::IgnoreCase_EqualTo>::iterator i = _metadataParser._companyInfo.begin();
		for (; i != _metadataParser._companyInfo.end(); ++i) {
			if (i->_value.alt_name.empty()) {
				metadataNames[i->_key] = i->_value.name;
			} else {
				metadataNames[i->_key] = Common::String::format("%s (%s)", i->_value.name.c_str(), i->_value.alt_name.c_str());
			}
		}
		break;
	}
	case kGroupBySeries: {
		for (const auto &entry : metadata) {
			attrs.push_back(_metadataParser._gameInfo[buildQualifiedGameName(entry.engineid, entry.gameid)].series_id);
		}
		_list->setGroupHeaderFormat(Common::U32String(""), Common::U32String(""));
		// I18N: List group when no game series is specified
		metadataNames[""] = _("No Series");
		Common::HashMap<Common::String, MetadataSeries, Common::IgnoreCase_Hash, Common::IgnoreCase_EqualTo>::iterator i = _metadataParser._seriesInfo.begin();
		for (; i != _metadataParser._seriesInfo.end(); ++i) {
			metadataNames[i->_key] = i->_value.name;
		}
		break;
	}
	case kGroupByLanguage: {
		for (const auto &entry : metadata) {
			Common::U32String language = entry.domain->getValOrDefault(Common::String("language"));
			attrs.push_back(language);
		}
		_list->setGroupHeaderFormat(Common::U32String(""), Common::U32String(""));
		// I18N: List group when no language is specified
		metadataNames[""] = _("Language not detected");
		const Common::LanguageDescription *l = Common::g_languages;
		for (; l->code; ++l) {
			metadataNames[l->code] = l->description;
		}
		break;
	}
	case kGroupByPlatform: {
		for (const auto &entry : metadata) {
			Common::U32String platform = entry.domain->getValOrDefault(Common::String("Platform"));
			attrs.push_back(platform);
		}
		_list->setGroupHeaderFormat(Common::U32String(""), Common::U32String(""));
		// I18N: List group when no platform is specified
		metadataNames[""] = _("Platform not detected");
		const Common::PlatformDescription *p = Common::g_platforms;
		for (; p->code; ++p) {
			metadataNames[p->code] = p->description;
		}
		break;
	}
	case kGroupByYear: {
		for (const auto &entry : metadata) {
			Common::U32String year = _metadataParser._gameInfo[buildQualifiedGameName(entry.engineid, entry.gameid)].year;
			attrs.push_back(year);

			if (!metadataNames.contains(year))
				metadataNames[year] = year;
		}
		_list->setGroupHeaderFormat(Common::U32String(""), Common::U32String(""));
		// I18N: List group when no year is specified
		metadataNames[""] = _("Unknown Year");
		break;
	}
	case kGroupByNone:	// Fall-through intentional
	default:
		_list->setGroupsVisibility(false);
		break;
	}
	_list->setMetadataNames(metadataNames);
	_list->setAttributeValues(attrs);
	_list->groupByAttribute();
}

void LauncherSimple::handleKeyDown(Common::KeyState state) {
	if (state.keycode == Common::KEYCODE_TAB) {
		// Toggle between the game list and the quick search field.
		if (getFocusWidget() == _searchWidget) {
			setFocusWidget(_list);
		} else if (getFocusWidget() == _list) {
			setFocusWidget(_searchWidget);
		}
	}
	Dialog::handleKeyDown(state);
	updateButtons();
}

bool LauncherDialog::hasAnySelection(const Common::Array<bool> &selectedItems) const {
	for (const auto &item : selectedItems) {
		if (item) {
			return true;
		}
	}
	return false;
}

void LauncherSimple::handleCommand(CommandSender *sender, uint32 cmd, uint32 data) {

	switch (cmd) {
	case kListItemActivatedCmd:
	case kListItemDoubleClickedCmd:
		LauncherDialog::handleCommand(sender, kStartCmd, 0);
		break;
	case kListItemRemovalRequestCmd: {
		// Remove games if we have any selection
		confirmRemoveGames(getSelectedItems());
		break;
	}
	case kListSelectionChangedCmd:
		updateButtons();
		break;
	case kSearchCmd:
		// Update the active search filter.
		_list->setFilter(_searchWidget->getEditString());
		break;
	case kSearchClearCmd:
		// Reset the active search filter, thus showing all games again
		_searchWidget->setEditString(Common::U32String());
		_list->setFilter(Common::U32String());
		break;
	case kSetGroupMethodCmd: {
		// Change the grouping criteria
		GroupingMethod newGroupBy = (GroupingMethod)data;
		if (_groupBy != newGroupBy) {
			_list->saveClosedGroups(Common::U32String(groupingModes[_groupBy].name));
			_groupBy = newGroupBy;
			const GroupingMode *mode = groupingModes;
			while (mode->name) {
				if (mode->id == newGroupBy) {
					ConfMan.setAndFlush("grouping", mode->name);
					break;
				}
				++mode;
			}
			updateListing(kSelPosGroupingChange);
		}
		break;
	}
	case kRemoveGameCmd: {
		// Remove games if we have any selection
		confirmRemoveGames(getSelectedItems());
		break;
	}
	default:
		LauncherDialog::handleCommand(sender, cmd, data);
	}
}


void LauncherSimple::updateSelectionAfterRemoval() {
	if (_list) {
		_list->clearSelection();
		const Common::Array<bool> &selectedItems = getSelectedItems();

		// Get the real data index of the last selected item and adjust with bounds
		int lastSelectedDataItem = MIN((int)selectedItems.size() - 1, _list->getSelected());
		// Convert real data index to visual index for marking
		_list->markSelectedItem(_list->getVisualPos(lastSelectedDataItem), true);
	}
}

void LauncherSimple::updateButtons() {
	int item = _list->getSelected();
	const Common::Array<bool> &selectedItems = getSelectedItems();
	// Count selected items (early exit once we know there's multi-selection)
	int selectedCount = 0;
	for (int i = 0; i < (int)selectedItems.size(); ++i) {
		if (selectedItems[i]) selectedCount++;
		if (selectedCount > 1) break;
	}
	bool hasMultiSelection = selectedCount > 1;
	// Check if at least one entry is selected
	bool hasSelection = selectedCount > 0;
	bool isAddOn = false;
	if (item >= 0) {
		const Common::ConfigManager::Domain *domain = ConfMan.getDomain(_domains[item]);
		isAddOn = domain && domain->contains("parent");
	}

	// Enable Start/Edit buttons only if a single game is selected (not add-on)
	bool enable = (item >= 0 && !isAddOn && !hasMultiSelection && hasSelection);

	_startButton->setEnabled(enable);
	_editButton->setEnabled(enable);

	// Enable Remove button if at least one game is selected
	_removeButton->setEnabled(hasSelection);
	updateRemoveButton();

	bool en = enable;

	// Enable Load button only if a single is game selected, unless the game disables it via GUI options
	if (item >= 0 && !isAddOn && !hasMultiSelection && hasSelection)
		en = !(Common::checkGameGUIOption(GUIO_NOLAUNCHLOAD, ConfMan.get("guioptions", _domains[item])));

	_loadButton->setEnabled(en);
}

#pragma mark -

#ifndef DISABLE_LAUNCHERDISPLAY_GRID
LauncherGrid::LauncherGrid(const Common::String &title)
	: LauncherDialog(title),
	_grid(nullptr), _gridItemSizeSlider(nullptr), _gridItemSizeLabel(nullptr) {
	build();
}

LauncherGrid::~LauncherGrid() {
	_grid->saveClosedGroups(Common::U32String(groupingModes[_groupBy].name));
#if !defined(ANDROID_BACKEND) && defined(USE_HTTP)
	// A check still on its way deletes itself when its answer comes
	if (_updateCheck)
		_updateCheck->release();
#endif
}

void LauncherGrid::groupEntries(const Common::Array<LauncherEntry> &metadata) {
	Common::U32StringArray attrs;
	Common::StringMap metadataNames;
	switch (_groupBy) {
	case kGroupByFirstLetter: {
		for (const auto &entry : metadata) {
			attrs.push_back(entry.description.substr(0, 1));
		}
		_grid->setGroupHeaderFormat(Common::U32String(""), Common::U32String("..."));
		break;
	}
	case kGroupByEngine: {
		for (const auto &entry : metadata) {
			attrs.push_back(entry.engineid);
		}
		_grid->setGroupHeaderFormat(Common::U32String(""), Common::U32String(""));
		// I18N: List grouping when no engine is specified
		metadataNames[""] = _("Unknown Engine");
		Common::HashMap<Common::String, MetadataEngine, Common::IgnoreCase_Hash, Common::IgnoreCase_EqualTo>::iterator i = _metadataParser._engineInfo.begin();
		for (; i != _metadataParser._engineInfo.end(); ++i) {
			if (i->_value.alt_name.empty()) {
				metadataNames[i->_key] = i->_value.name;
			} else {
				metadataNames[i->_key] = Common::String::format("%s (%s)", i->_value.name.c_str(), i->_value.alt_name.c_str());
			}
		}
		break;
	}
	case kGroupByCompany: {
		for (const auto &entry : metadata) {
			attrs.push_back(_metadataParser._gameInfo[buildQualifiedGameName(entry.engineid, entry.gameid)].company_id);
		}
		_grid->setGroupHeaderFormat(Common::U32String(""), Common::U32String(""));
		// I18N: List group when no publisher is specified
		metadataNames[""] = _("Unknown Publisher");
		Common::HashMap<Common::String, MetadataCompany, Common::IgnoreCase_Hash, Common::IgnoreCase_EqualTo>::iterator i = _metadataParser._companyInfo.begin();
		for (; i != _metadataParser._companyInfo.end(); ++i) {
			if (i->_value.alt_name.empty()) {
				metadataNames[i->_key] = i->_value.name;
			} else {
				metadataNames[i->_key] = Common::String::format("%s (%s)", i->_value.name.c_str(), i->_value.alt_name.c_str());
			}
		}
		break;
	}
	case kGroupBySeries: {
		for (const auto &entry : metadata) {
			attrs.push_back(_metadataParser._gameInfo[buildQualifiedGameName(entry.engineid, entry.gameid)].series_id);
		}
		_grid->setGroupHeaderFormat(Common::U32String(""), Common::U32String(""));
		// I18N: List grouping when no game series is specified
		metadataNames[""] = _("No Series");
		Common::HashMap<Common::String, MetadataSeries, Common::IgnoreCase_Hash, Common::IgnoreCase_EqualTo>::iterator i = _metadataParser._seriesInfo.begin();
		for (; i != _metadataParser._seriesInfo.end(); ++i) {
			metadataNames[i->_key] = i->_value.name;
		}
		break;
	}
	case kGroupByLanguage: {
		for (const auto &entry : metadata) {
			// A package tile that isn't installed has no domain, so no language yet
			Common::U32String language = entry.domain ? Common::U32String(entry.domain->getValOrDefault(Common::String("language"))) : Common::U32String();
			attrs.push_back(language);
		}
		_grid->setGroupHeaderFormat(Common::U32String(""), Common::U32String(""));
		// I18N: List group when no language is specified
		metadataNames[""] = _("Language not detected");
		const Common::LanguageDescription *l = Common::g_languages;
		for (; l->code; ++l) {
			metadataNames[l->code] = l->description;
		}
		break;
	}
	case kGroupByPlatform: {
		for (const auto &entry : metadata) {
			// A package tile that isn't installed has no domain, so no platform yet
			Common::U32String platform = entry.domain ? Common::U32String(entry.domain->getValOrDefault(Common::String("Platform"))) : Common::U32String();
			attrs.push_back(platform);
		}
		_grid->setGroupHeaderFormat(Common::U32String(""), Common::U32String(""));
		// I18N: List group when no platform is specified
		metadataNames[""] = _("Platform not detected");
		const Common::PlatformDescription *p = Common::g_platforms;
		for (; p->code; ++p) {
			metadataNames[p->code] = p->description;
		}
		break;
	}
	case kGroupByYear: {
		for (const auto &entry : metadata) {
			Common::U32String year = _metadataParser._gameInfo[buildQualifiedGameName(entry.engineid, entry.gameid)].year;
			attrs.push_back(year);

			if (!metadataNames.contains(year))
				metadataNames[year] = year;
		}
		_grid->setGroupHeaderFormat(Common::U32String(""), Common::U32String(""));
		// I18N: List group when no year is specified
		metadataNames[""] = _("Unknown Year");
		break;
	}
	case kGroupByNone:	// Fall-through intentional
	default:
		for (uint i = 0; i < metadata.size(); ++i) {
			// I18N: Group for All items
			attrs.push_back(_("All"));
		}
		_grid->setGroupHeaderFormat(Common::U32String(""), Common::U32String(""));
		break;
	}
	_grid->setMetadataNames(metadataNames);
	_grid->setAttributeValues(attrs);
	_grid->groupEntries();
}

void LauncherGrid::handleKeyDown(Common::KeyState state) {
	if (state.keycode == Common::KEYCODE_TAB) {
		// Toggle between the game list and the quick search field.
		if (getFocusWidget() == _searchWidget) {
			setFocusWidget(_grid);
		} else {
			setFocusWidget(_searchWidget);
		}
	}
	Dialog::handleKeyDown(state);
	updateButtons();
}

void LauncherGrid::handleCommand(CommandSender *sender, uint32 cmd, uint32 data) {

	switch (cmd) {
	case kPlayButtonCmd:
	case kItemDoubleClickedCmd: {
		// Playing a package tile that isn't installed installs it instead, a
		// Buy tile opens its Google Play listing, and a storybook its own app
		const int sel = getSelected();
		if (sel >= 0 && sel < (int)_domains.size() && _domains[sel].empty()) {
			if (sel < (int)_playIds.size() && !_playIds[sel].empty())
				openSelectedListing();
			else if (sel < (int)_bookIds.size() && !_bookIds[sel].empty())
				openSelectedBook();
			else
				installSelectedPackage();
		} else
			LauncherDialog::handleCommand(sender, kStartCmd, 0);
		break;
	}
	case kInstallPackageCmd:
	case kUpdateButtonCmd:
		installSelectedPackage();
		break;
	case kDeleteDownloadCmd:
		removeGame(getSelected());
		break;
	case kBuyCmd:
		openSelectedListing();
		break;
	case kOpenBookCmd:
		openSelectedBook();
		break;
	case kOpenSiteCmd:
		g_system->openUrl(ConfMan.get("app_site"));
		break;
#ifdef ANDROID_BACKEND
	case kCatalogCmd: {
		CatalogDialog catalog(_libraryGames);
		catalog.runModal();
		break;
	}
	case kAccountCmd: {
		AccountDialog account;
		account.runModal();
		break;
	}
	case kPlayUserCmd:
		JNI::choosePlayUser();
		updatePlayUser();
		break;
#endif
#ifndef ANDROID_BACKEND
	case kCheckUpdatesCmd:
		checkForUpdates();
		break;
#endif
	case kEditButtonCmd:
		LauncherDialog::handleCommand(sender, kEditGameCmd, 0);
		break;
	case kLoadButtonCmd:
		LauncherDialog::handleCommand(sender, kLoadGameCmd, 0);
		break;
	case kRemoveGameCmd:
		// Remove games if we have any selection
		confirmRemoveGames(getSelectedItems());
		break;
	case kItemClicked:
		updateButtons();
		break;
	case kSearchCmd:
		// Update the active search filter.
		_grid->setFilter(_searchWidget->getEditString());
		break;
	case kSearchClearCmd:
		// Reset the active search filter, thus showing all games again
		_searchWidget->setEditString(Common::U32String());
		_grid->setFilter(Common::U32String());
		break;
	case kSetGroupMethodCmd: {
		_grid->saveClosedGroups(Common::U32String(groupingModes[_groupBy].name));

		// Change the grouping criteria
		GroupingMethod newGroupBy = (GroupingMethod)data;
		if (_groupBy != newGroupBy) {
			_groupBy = newGroupBy;
			const GroupingMode *mode = groupingModes;
			while (mode->name) {
				if (mode->id == newGroupBy) {
					ConfMan.setAndFlush("grouping", mode->name);
					break;
				}
				++mode;
			}
			updateListing(kSelPosGroupingChange);
		}
		break;
	}
	case kItemSizeCmd:
		_gridItemSizeLabel->setValue(_gridItemSizeSlider->getValue());
		_gridItemSizeLabel->markAsDirty();
		ConfMan.setInt("grid_items_per_row", _gridItemSizeSlider->getValue());
		ConfMan.flushToDisk();
		reflowLayout();
		break;
	case kIconsSetLoadedCmd:
		rebuild();
		break;
	default:
		LauncherDialog::handleCommand(sender, cmd, data);
	}
}

void LauncherGrid::updateListing(int selPos) {
	// Retrieve a list of all games defined in the config file
	_domains.clear();
	_domainTitles.clear();
	_packageIds.clear();
	_playIds.clear();
	_bookIds.clear();
	const Common::ConfigManager::DomainMap &domains = ConfMan.getGameDomains();

	// Turn it into a sorted list of entries
	Common::Array<LauncherEntry> domainList = generateEntries(domains, true);

	Common::Array<GridItemInfo> gridList;
	// Each entry's game path, for matching it to a package (WP-145)
	Common::StringArray paths;

	int k = 0;
	for (const auto &curDomain : domainList) {
		Common::String gameid = curDomain.domain->getVal("gameid");
		Common::String engineid = "UNK";
		Common::String language = "XX";
		Common::String platform;
		Common::String extra;
		Common::String path;
		Common::String guioptions;
		bool valid_path = false;
		bool canLoad;
		curDomain.domain->tryGetVal("engineid", engineid);
		curDomain.domain->tryGetVal("language", language);
		curDomain.domain->tryGetVal("platform", platform);
		curDomain.domain->tryGetVal("extra", extra);
		curDomain.domain->tryGetVal("guioptions", guioptions);
		valid_path = (!curDomain.domain->tryGetVal("path", path) || !Common::FSNode(Common::Path::fromConfig(path)).isDirectory()) ? false : true;
		canLoad = !Common::checkGameGUIOption(GUIO_NOLAUNCHLOAD, guioptions);
		gridList.push_back(GridItemInfo(k++, engineid, gameid, gridTitle(curDomain), curDomain.title, extra, Common::parseLanguage(language), Common::parsePlatform(platform), valid_path, canLoad));
		gridList.back().setTarget(curDomain.key);
#ifdef ANDROID_BACKEND
		gridList.back().canDelete = !packageOf(curDomain.key).empty();
#endif
		_domains.push_back(curDomain.key);
		_domainTitles.push_back(curDomain.description); // Store the game description (user's name for it)
		_packageIds.push_back(Common::String());
		_playIds.push_back(Common::String());
		_bookIds.push_back(Common::String());
		paths.push_back(path);
	}

#ifdef ANDROID_BACKEND
	// A test build's packages: Get tiles after the games, and Update marks
	addPackageTiles(domainList, gridList, paths);
	// Storybooks installed as their own apps: Open tiles
	addBookTiles(domainList, gridList);
	// Everything so far is the player's, to play or to get
	_libraryGames.clear();
	for (const GridItemInfo &game : gridList)
		_libraryGames.push_back(CatalogDialog::gameKey(game.engineid, game.gameid));
	// Games sold on Google Play that aren't in the library: Buy tiles last
	addStoreTiles(domainList, gridList);
#endif
	updateStorageLabel(paths);

	const int oldSel = _grid->getSelected();

	Common::Array<bool> savedSelection;
	const bool restoringGroupedSelection = (selPos == kSelPosGroupingChange);
	if (restoringGroupedSelection)
		savedSelection = _grid->getSelectedItems();
	_grid->setEntryList(&gridList);
	groupEntries(domainList);

	if (restoringGroupedSelection)
		const_cast<Common::Array<bool>&>(_grid->getSelectedItems()) = savedSelection;
	else if (_groupBy != kGroupByNone && selPos != -1)
		_grid->setSelected(_grid->getNewSel(selPos));
	else if (oldSel < (int)gridList.size() && oldSel >= 0)
		_grid->setSelected(oldSel);	// Restore the old selection
	else if (oldSel != -1)
		// Select the last entry if the list has been reduced
		_grid->setSelected(gridList.size() - 1);
	updateButtons();

	_grid->loadClosedGroups(Common::U32String(groupingModes[_groupBy].name));
}

#ifdef ANDROID_BACKEND
// What identifies a version of a file: it's replaced by a rename, so the
// inode changes with each write, and so may the time and size
static Common::String fileStamp(const Common::String &file) {
	struct stat st;
	if (stat(file.c_str(), &st) != 0)
		return Common::String();
	return Common::String::format("%lld.%ld/%llu/%lld", (long long)st.st_mtime, (long)st.st_mtim.tv_nsec,
								  (unsigned long long)st.st_ino, (long long)st.st_size);
}

static Common::String availableStamp() {
	return fileStamp(packagesFolder() + "available.json");
}

// The games sold on Google Play, as the Classics website lists them: Java's
// StoreList fetches the list at start and keeps it here, in every build
static Common::String storeFile() {
	return JNI::getScummVMBasePath() + "/store/games.json";
}

// The storybooks installed beside this app, as Java's BookList last saw them
static Common::String booksFile() {
	return JNI::getScummVMBasePath() + "/books/installed.json";
}

// The covers the package store keeps (Covers.java), in packages/.covers/icons/:
// the icon set searches them before its packs. stamp is the covers that
// available.json lists; the icons are loaded again when it changes, and the
// launcher is rebuilt with them (kIconsSetLoadedCmd)
static void loadPackageCovers(const Common::String &stamp) {
	static Common::String loaded;
	const Common::Path dir(packagesFolder() + ".covers/", '/');
	if (g_gui.getExtraIconsDirectory() != dir) {
		// The first listing: the folder can hold covers from an earlier run
		// even when there's no available.json (a revoked key keeps the games).
		// Ask the GUI, not a static: ScummVM restarts inside the same process
		// (after an install), which makes a new GuiManager but keeps statics
		loaded = stamp;
		g_gui.setExtraIconsDirectory(dir);
		if (Common::FSNode(dir).isDirectory()) {
			debug(1, "WP-145: loading the package covers");
			g_gui.initIconsSet();
		}
		return;
	}
	if (stamp != loaded) {
		loaded = stamp;
		debug(1, "WP-145: the package covers changed; loading the icons again");
		g_gui.initIconsSet();
	}
}

void LauncherGrid::addPackageTiles(Common::Array<LauncherEntry> &domainList, Common::Array<GridItemInfo> &gridList,
								   const Common::StringArray &paths) {
	_availableStamp = availableStamp();
	if (_availableStamp.empty()) {
		loadPackageCovers(Common::String());
		return;
	}
	const Common::String folder = packagesFolder();
	Common::FSNode node(Common::Path(folder + "available.json", '/'));
	Common::SeekableReadStream *stream = node.createReadStream();
	if (!stream)
		return;
	const Common::String text = stream->readString(0, stream->size());
	delete stream;

	Common::JSONValue *root = Common::JSON::parse(text.c_str());
	if (!root || !root->isObject() || !root->asObject().contains("packages") || !root->asObject()["packages"]->isArray()) {
		warning("WP-145: %savailable.json isn't a package list; no package tiles", folder.c_str());
		delete root;
		return;
	}
	const Common::JSONArray &list = root->asObject()["packages"]->asArray();
	int added = 0, updates = 0;
	Common::String covers;
	for (uint i = 0; i < list.size(); ++i) {
		if (!list[i]->isObject())
			continue;
		const Common::JSONObject &o = list[i]->asObject();
		if (o.contains("id") && o["id"]->isString() && o.contains("cover") && o["cover"]->isString())
			covers += o["id"]->asString() + ":" + o["cover"]->asString() + ";";
		Common::String fields[5];
		const char *const names[5] = { "id", "title", "engineid", "gameid", "kind" };
		bool ok = true;
		for (int f = 0; f < 5; ++f) {
			if (o.contains(names[f]) && o[names[f]]->isString())
				fields[f] = o[names[f]]->asString();
			ok = ok && !fields[f].empty();
		}
		if (!ok)
			continue;
		const Common::String &id = fields[0], &title = fields[1], &engineid = fields[2], &gameid = fields[3], &kind = fields[4];

		// A package's games are the targets whose path is in its folder;
		// never matched by title
		const Common::String prefix = folder + id + "/";
		bool installed = false;
		for (uint d = 0; d < paths.size(); ++d) {
			if (paths[d].hasPrefix(prefix)) {
				installed = true;
				if (kind == "update") {
					gridList[d].kind = GridItemInfo::kKindUpdate;
					_packageIds[d] = id;
					++updates;
				}
			}
		}
		if (installed)
			continue;
		if (kind != "get") {
			// Installed, but not in the library: Remove Game used to leave a
			// download's files behind. Its Get tile adds it again with no
			// download, unless the same game is there from another folder,
			// which ScummVM's --add would keep
			bool listed = false;
			for (uint d = 0; d < paths.size() && !listed; ++d)
				listed = gridList[d].engineid.equalsIgnoreCase(engineid) && gridList[d].gameid.equalsIgnoreCase(gameid);
			if (listed)
				continue;
		}

		gridList.push_back(GridItemInfo(gridList.size(), engineid, gameid, title, title, Common::String(),
										Common::UNK_LANG, Common::kPlatformUnknown, true, false));
		gridList.back().kind = GridItemInfo::kKindGet;
		domainList.push_back(LauncherEntry(Common::String(), engineid, gameid, title, title, nullptr));
		_domains.push_back(Common::String());
		_domainTitles.push_back(title);
		_packageIds.push_back(id);
		_playIds.push_back(Common::String());
		_bookIds.push_back(Common::String());
		++added;
	}
	delete root;
	debug(1, "WP-145: %d package tile(s) to get, %d game(s) to update", added, updates);
	loadPackageCovers(covers);
}

void LauncherGrid::addStoreTiles(Common::Array<LauncherEntry> &domainList, Common::Array<GridItemInfo> &gridList) {
	const Common::String file = storeFile();
	_storeStamp = fileStamp(file);
	if (_storeStamp.empty())
		return;
	Common::FSNode node(Common::Path(file, '/'));
	Common::SeekableReadStream *stream = node.createReadStream();
	if (!stream)
		return;
	const Common::String text = stream->readString(0, stream->size());
	delete stream;

	Common::JSONValue *root = Common::JSON::parse(text.c_str());
	if (!root || !root->isObject() || !root->asObject().contains("games") || !root->asObject()["games"]->isArray()) {
		warning("Store: %s isn't a store list; no Buy tiles", file.c_str());
		delete root;
		return;
	}
	const Common::JSONArray &list = root->asObject()["games"]->asArray();
	int added = 0;
	for (uint i = 0; i < list.size(); ++i) {
		if (!list[i]->isObject())
			continue;
		const Common::JSONObject &o = list[i]->asObject();
		Common::String fields[4];
		const char *const names[4] = { "title", "playid", "engineid", "gameid" };
		bool ok = true;
		for (int f = 0; f < 4; ++f) {
			if (o.contains(names[f]) && o[names[f]]->isString())
				fields[f] = o[names[f]]->asString();
			ok = ok && !fields[f].empty();
		}
		if (!ok)
			continue;
		const Common::String &title = fields[0], &playId = fields[1], &engineid = fields[2], &gameid = fields[3];

		// A game the player already has, or has a Get tile for, needs no Buy
		// tile. Matched by engine and game id, never by title
		bool listed = false;
		for (uint d = 0; d < gridList.size() && !listed; ++d)
			listed = gridList[d].engineid == engineid && gridList[d].gameid == gameid;
		if (listed)
			continue;

		gridList.push_back(GridItemInfo(gridList.size(), engineid, gameid, title, title, Common::String(),
										Common::UNK_LANG, Common::kPlatformUnknown, true, false));
		gridList.back().kind = GridItemInfo::kKindBuy;
		domainList.push_back(LauncherEntry(Common::String(), engineid, gameid, title, title, nullptr));
		_domains.push_back(Common::String());
		_domainTitles.push_back(title);
		_packageIds.push_back(Common::String());
		_playIds.push_back(playId);
		_bookIds.push_back(Common::String());
		++added;
	}
	delete root;
	debug(1, "Store: %d game(s) to buy", added);
}

void LauncherGrid::addBookTiles(Common::Array<LauncherEntry> &domainList, Common::Array<GridItemInfo> &gridList) {
	const Common::String file = booksFile();
	_booksStamp = fileStamp(file);
	if (_booksStamp.empty())
		return;
	Common::FSNode node(Common::Path(file, '/'));
	Common::SeekableReadStream *stream = node.createReadStream();
	if (!stream)
		return;
	const Common::String text = stream->readString(0, stream->size());
	delete stream;

	Common::JSONValue *root = Common::JSON::parse(text.c_str());
	if (!root || !root->isObject() || !root->asObject().contains("books") || !root->asObject()["books"]->isArray()) {
		warning("Books: %s isn't a book list; no Open tiles", file.c_str());
		delete root;
		return;
	}
	for (const Common::JSONValue *entry : root->asObject()["books"]->asArray()) {
		if (!entry->isObject())
			continue;
		const Common::JSONObject &o = entry->asObject();
		Common::String fields[4];
		const char *const names[4] = { "title", "appid", "engineid", "gameid" };
		bool ok = true;
		for (int f = 0; f < 4; ++f) {
			if (o.contains(names[f]) && o[names[f]]->isString())
				fields[f] = o[names[f]]->asString();
			ok = ok && !fields[f].empty();
		}
		if (!ok)
			continue;
		const Common::String &title = fields[0], &appId = fields[1], &engineid = fields[2], &gameid = fields[3];

		gridList.push_back(GridItemInfo(gridList.size(), engineid, gameid, title, title, Common::String(),
										Common::UNK_LANG, Common::kPlatformUnknown, true, false));
		gridList.back().kind = GridItemInfo::kKindBook;
		domainList.push_back(LauncherEntry(Common::String(), engineid, gameid, title, title, nullptr));
		_domains.push_back(Common::String());
		_domainTitles.push_back(title);
		_packageIds.push_back(Common::String());
		_playIds.push_back(Common::String());
		_bookIds.push_back(appId);
	}
	delete root;
}
#endif

void LauncherGrid::installSelectedPackage() {
	const int sel = getSelected();
	if (sel < 0 || sel >= (int)_packageIds.size() || _packageIds[sel].empty())
		return;
#ifdef ANDROID_BACKEND
	debug(1, "WP-145: asking to install package %s", _packageIds[sel].c_str());
	JNI::installPackage(_packageIds[sel]);
#endif
}

void LauncherGrid::openSelectedListing() {
	const int sel = getSelected();
	if (sel < 0 || sel >= (int)_playIds.size() || _playIds[sel].empty())
		return;
	// The Play Store's own address; where there's no Play Store, the backend
	// shows the play.google.com page instead
	debug(1, "Store: opening the Google Play listing of %s", _playIds[sel].c_str());
	g_system->openUrl("market://details?id=" + _playIds[sel]);
}

void LauncherGrid::openSelectedBook() {
	const int sel = getSelected();
	if (sel < 0 || sel >= (int)_bookIds.size() || _bookIds[sel].empty())
		return;
	g_system->openUrl("android-app://" + _bookIds[sel]);
}

#ifdef ANDROID_BACKEND
void LauncherGrid::addGame() {
	LauncherDialog::addGame();
	// Add Game's list is where a game code is entered or removed, which
	// rewrites or deletes available.json: list again as the browser closes,
	// so the Get tiles are there at once (CL-010)
	const Common::String stamp = availableStamp();
	debug(1, "CL-010: Add Game closed; the package list %s", stamp != _availableStamp ? "changed" : "is unchanged");
	updateListing();
	_grid->reflowLayout();
	// Entering one also picks the Google Play user
	updatePlayUser();
	g_gui.scheduleTopDialogRedraw();
}
#endif

void LauncherGrid::handleTickle() {
	LauncherDialog::handleTickle();
	// A holiday can have strips of pictures beside the library
	const int margin = g_gui.holidayLook().filmMargin(_grid->getHeight());
	if (margin != _grid->_sideMargin) {
		_grid->_sideMargin = margin;
		reflowLayout();
		g_gui.scheduleTopDialogRedraw();
	}
	// A TV can stay on this screen past midnight
	if (_dateLabel && g_system->getMillis() - _dateChecked >= 1000)
		updateDate();
	// The QR code's picture is set once the dialog shows, as a button drops
	// pictures set while it's hidden
	if (_siteCode && _siteCodeDrawn != _siteCodeSide)
		drawSiteCode();
#ifndef ANDROID_BACKEND
	showUpdateResult();
#endif
#ifdef ANDROID_BACKEND
	// The package, store and book lists can change after the library is shown (a
	// fetch that finishes late, an install); look at them once a second
	const uint32 now = g_system->getMillis();
	if (now - _availableChecked < 1000)
		return;
	_availableChecked = now;
	if (availableStamp() != _availableStamp || fileStamp(storeFile()) != _storeStamp ||
			fileStamp(booksFile()) != _booksStamp) {
		debug(1, "WP-145: the package, store or book list changed; listing again");
		updateListing();
		_grid->reflowLayout();
		g_gui.scheduleTopDialogRedraw();
	}
#endif
}

int LauncherGrid::getItemPos(int item) {
	return _grid->getItemPos(item);
}

void LauncherGrid::updateButtons() {
    LauncherDialog::updateButtons();
    // Enable remove button if at least one entry is selected
    if (_grid) {
        const Common::Array<bool> &selectedItems = getSelectedItems();
        _removeButton->setEnabled(hasAnySelection(selectedItems));
        updateRemoveButton();
    }
}

void LauncherGrid::selectTarget(const Common::String &target) {
	if (!target.empty()) {
		int itemToSelect = 0;
		Common::StringArray::const_iterator iter;
		for (iter = _domains.begin(); iter != _domains.end(); ++iter, ++itemToSelect) {
			if (target == *iter) {
				_grid->setSelected(itemToSelect);
				break;
			}
		}
	}
}

int LauncherGrid::getSelected() { return _grid->getSelected(); }

const Common::Array<bool>& LauncherGrid::getSelectedItems() const {
	return _grid->getSelectedItems();
}

void LauncherGrid::reflowLayout() {
	LauncherDialog::reflowLayout();
	if (!_gridItemSizeLabel || !_grid)
		return;
	const int16 right = _grid->getRelX() + _grid->getWidth() + _grid->_sideMargin;
	if (_storageLabel) {
		// From the slider's number to the library's right edge, on its row
		const int16 gap = _gridItemSizeLabel->getHeight();
		const int16 x = _gridItemSizeLabel->getRelX() + _gridItemSizeLabel->getWidth() + gap;
		_storageLabel->setPos(x, _gridItemSizeLabel->getRelY());
		_storageLabel->setSize(MAX<int16>(right - x, 1), _gridItemSizeLabel->getHeight());
	}

	if (_dateLabel) {
		// Under the storage line, down to the bottom of the list and grid buttons
		const int16 h = g_gui.getFontHeight(ThemeEngine::kFontStyleTooltip) + 2;
		const Widget *grid = findWidget(Common::String(_title + ".GridSwitch").c_str());
		const int16 numberBottom = _gridItemSizeLabel->getRelY() + _gridItemSizeLabel->getHeight();
		const int16 bottom = MIN<int16>(MAX<int16>(numberBottom + h, grid ? grid->getRelY() + grid->getHeight() : 0), _h);
		const int16 x = _gridItemSizeLabel->getRelX() + _gridItemSizeLabel->getWidth();
		_dateLabel->setPos(x, bottom - h);
		_dateLabel->setSize(MAX<int16>(right - x, 1), h);
	}

	Widget *help = findWidget(Common::String(_title + ".HelpButton").c_str());
#ifdef ANDROID_BACKEND
	placePlayUser();
	// On the help button's row, at the library's right edge, or beside the QR
	// code when there is one (below)
	const int16 buttonW = g_gui.xmlEval()->getVar("Globals.Button.Width", 0);
	if (help)
		placeTopButtons(right, help->getRelY(), buttonW, help->getHeight());
#endif
	if (!_siteCode || !help)
		return;
	// The QR code: a square at the library's right edge, from the help
	// button's top down to just above the library
	const int16 gap = MAX<int16>(_grid->getRelY() / 16, 4);
	const int16 top = help->getRelY();
	const int16 side = MAX<int16>(_grid->getRelY() - gap - top, 16);
	const int16 codeLeft = right - side;
	_siteCode->setPos(codeLeft, top);
	_siteCode->setSize(side, side);
	_siteCodeSide = side;
	drawSiteCode();

	// The version line and Check for Updates, right-aligned beside it: the
	// version on the help button's row, which the logo leaves room for as
	// it's short, and the button on the search row below, where there's room
	// for its width. On Android there's no such button, and the version, which
	// is longer there, has the search row
	const int16 textRight = codeLeft - 2 * gap;
#ifdef ANDROID_BACKEND
	placeTopButtons(textRight, top, buttonW, help->getHeight());
#endif
	StaticTextWidget *ver = (StaticTextWidget *)findWidget(Common::String(_title + ".Version").c_str());
	Widget *search = findWidget(Common::String(_title + ".Search").c_str());
	if (ver) {
		Widget *row = help;
#ifdef ANDROID_BACKEND
		if (search)
			row = search;
#endif
		const int16 w = MIN<int16>(g_gui.getStringWidth(ver->getLabel()) + gap, MAX<int16>(textRight - _grid->getRelX() + _grid->_sideMargin, 1));
		ver->setPos(textRight - w, row->getRelY() + (row->getHeight() - ver->getHeight()) / 2);
		ver->setSize(w, ver->getHeight());
		ver->setAlign(Graphics::kTextAlignRight);
	}
#ifndef ANDROID_BACKEND
	if (_updatesButton && search) {
		const int16 w = g_gui.getStringWidth(_updatesButton->getLabel()) + 4 * g_gui.getStringWidth(Common::U32String("M"));
		const int16 h = help->getHeight();
		_updatesButton->setPos(textRight - w, search->getRelY() + (search->getHeight() - h) / 2);
		_updatesButton->setSize(w, h);
	}
#endif
}

// Today's date as a packaged app's home screen shows it: "31 December 2026"
static Common::U32String launcherDate(const TimeDate &now) {
	// I18N: Today's date. %d is the day, %S the month's name, and the last %d the year
	return Common::U32String::format(_("%d %S %d"), now.tm_mday, monthName(now.tm_mon % 12 + 1).c_str(), now.tm_year + 1900);
}

void LauncherGrid::updateDate() {
	_dateChecked = g_system->getMillis();
	TimeDate now;
	g_system->getTimeAndDate(now, true);
	const int day = now.tm_year * 10000 + now.tm_mon * 100 + now.tm_mday;
	if (!_dateLabel || day == _dateShown)
		return;
	_dateShown = day;
	_dateLabel->setLabel(launcherDate(now));
}

#ifdef ANDROID_BACKEND
void LauncherGrid::placePlayUser() {
	const Widget *help = findWidget(Common::String(_title + ".HelpButton").c_str());
	if (!_playUserButton || !help)
		return;
	// Left of the logo, or of the middle without one
	const Widget *logo = findWidget(Common::String(_title + ".Logo").c_str());
	const int16 h = help->getHeight();
	const int16 gap = h / 4;
	const int16 right = (logo ? visibleLogo(logo).left : _w / 2) - gap;
	const int16 x = help->getRelX();
	const int16 w = g_gui.getStringWidth(_playUserButton->getLabel()) + 2 * h;
	_playUserButton->setPos(x, help->getRelY() + h + gap);
	_playUserButton->setSize(CLIP<int16>(right - x, 1, w), h);
}

void LauncherGrid::updatePlayUser() {
	if (!_playUserButton)
		return;
	const Common::String name = JNI::playUser();
	// I18N: Button that picks which Google account the home screen shows
	_playUserButton->setLabel(name.empty() ? _("Choose Google Play User")
		// I18N: The Google Play user. %s is their email address
		: Common::U32String::format(_("Google Play: %s"), name.c_str()));
	placePlayUser();
	g_gui.scheduleTopDialogRedraw();
}

void LauncherGrid::placeTopButtons(int16 right, int16 y, int16 w, int16 h) {
	for (ButtonWidget *button : { _catalogButton, _accountButton }) {
		if (!button)
			continue;
		button->setPos(right - w, y);
		button->setSize(w, h);
		y += h + h / 4;
	}
}
#endif

void LauncherGrid::drawSiteCode() {
	if (!_siteCode || _siteCodeSide <= 0)
		return;
	QrCode code(ConfMan.get("app_site"));
	// A quiet zone of two modules: on a screen that scans as well as four
	Graphics::Surface *surf = code.render(_siteCodeSide, 2, g_gui.theme()->getPixelFormat());
	if (!surf)
		return;
	_siteCode->setGfx(surf, kPicButtonStateEnabled, false);
	// With the focus on it, a frame in the outer half of the light border:
	// the button itself isn't drawn, so nothing else would show it
	const int frame = MAX(surf->w / (code.size() + 4), 2);
	const uint32 color = surf->format.RGBToColor(148, 166, 10);
	surf->fillRect(Common::Rect(0, 0, surf->w, frame), color);
	surf->fillRect(Common::Rect(0, surf->h - frame, surf->w, surf->h), color);
	surf->fillRect(Common::Rect(0, 0, frame, surf->h), color);
	surf->fillRect(Common::Rect(surf->w - frame, 0, surf->w, surf->h), color);
	_siteCode->setGfx(surf, kPicButtonHighlight, false);
	surf->free();
	delete surf;
	// The button keeps no picture while hidden; try again from handleTickle
	if (isVisible())
		_siteCodeDrawn = _siteCodeSide;
	_siteCode->markAsDirty();
}

#ifndef ANDROID_BACKEND
void LauncherGrid::checkForUpdates() {
	const Common::String url = ConfMan.get("app_update_url");
#ifdef USE_HTTP
	if (_updateCheck)
		return;
	debug(1, "Updates: checking %s", url.c_str());
	_updateCheck = new UpdateCheck();
	_updateCheck->start(url);
	if (_updatesButton) {
		// I18N: On the Check for Updates button while it looks for a newer version
		_updatesButton->setLabel(_("Checking..."));
		_updatesButton->setEnabled(false);
		g_gui.scheduleTopDialogRedraw();
	}
#else
	// Built without HTTP: the website says what's newest
	g_system->openUrl(ConfMan.get("app_site"));
#endif
}

void LauncherGrid::showUpdateResult() {
#ifdef USE_HTTP
	if (!_updateCheck || _updateCheck->state() == UpdateCheck::kPending)
		return;
	UpdateCheck *check = _updateCheck;
	_updateCheck = nullptr;
	if (_updatesButton) {
		_updatesButton->setLabel(_("Check for Updates"));
		_updatesButton->setEnabled(true);
		g_gui.scheduleTopDialogRedraw();
	}

	const Common::String installed = packagedAppVersion();
	if (check->state() == UpdateCheck::kFailed) {
		MessageDialog alert(_("Couldn't check for updates. Check that this computer is online, then try again."));
		alert.runModal();
	} else if (versionIsOlder(installed, check->latest())) {
		const Common::String page = check->page().empty() ? ConfMan.get("app_site") : check->page();
		// I18N: %s is the app's name, then the newest version, then the version installed
		MessageDialog alert(Common::U32String::format(_("A new version of %s is out: %s. You have %s."),
			packagedAppName().c_str(), check->latest().c_str(), installed.c_str()),
			// I18N: Opens the web page with a packaged app's newest version
			_("Get It"), _("Later"));
		if (alert.runModal() == GUI::kMessageOK)
			g_system->openUrl(page);
	} else {
		// I18N: %s is the version installed
		MessageDialog alert(Common::U32String::format(_("You have the newest version, %s."), installed.c_str()));
		alert.runModal();
	}
	check->release();
#endif
}
#endif

void LauncherGrid::updateStorageLabel(const Common::StringArray &paths) {
	if (!_storageLabel)
		return;
	// Each game folder once, and not one inside another already counted.
	// Folders opened through Android's folder picker (/saf/...) can't be
	// measured and aren't counted
	Common::StringArray folders;
	for (const auto &path : paths) {
		if (path.empty() || path.hasPrefix("/saf"))
			continue;
		Common::String folder = Common::Path::fromConfig(path).toString('/');
		while (folder.size() > 1 && folder.lastChar() == '/')
			folder.deleteLastChar();
		folders.push_back(folder);
	}
	Common::sort(folders.begin(), folders.end());
	uint64 games = 0;
	Common::String counted;
	for (const auto &folder : folders) {
		if (!counted.empty() && (folder == counted || folder.hasPrefix(counted + "/")))
			continue;
		counted = folder;
		if (!_folderBytes.contains(folder))
			_folderBytes[folder] = folderBytes(Common::Path(folder, '/'));
		games += _folderBytes[folder];
	}

	// Free space where the app keeps its files on a TV; on a computer, on
	// the drive with the first game, or with the saves when there's none
#ifdef ANDROID_BACKEND
	const Common::Path freePath(JNI::getScummVMBasePath(), '/');
#else
	const Common::Path freePath = folders.empty() ? ConfMan.getPath("savepath") : Common::Path(folders[0], '/');
#endif
	// I18N: Below the game library: what its games take on disk
	Common::U32String text = Common::U32String::format(_("Games: %s"), storageSize(games).c_str());
	uint64 free = 0;
	if (!freePath.empty() && freeDiskBytes(freePath, free))
		// I18N: Below the game library, after "Games:": the space free on the disk
		text += Common::U32String("     ") + Common::U32String::format(_("Free space: %s"), storageSize(free).c_str());
	_storageLabel->setLabel(text);
}

void LauncherGrid::build() {
	LauncherDialog::build();

	new StaticTextWidget(this, "LauncherGrid.GridItemsPerRowDesc", _("Icons per row:"));
	_gridItemSizeSlider = new SliderWidget(this, "LauncherGrid.GridItemsPerRow", Common::U32String(), kItemSizeCmd);
	_gridItemSizeSlider->setMinValue(1);
	_gridItemSizeSlider->setMaxValue(12);
	_gridItemSizeSlider->setValue(ConfMan.getInt("grid_items_per_row"));
	_gridItemSizeLabel = new StaticTextWidget(this, "LauncherGrid.GridItemsPerRowLabel", Common::U32String("  "), Common::U32String(), ThemeEngine::kFontStyleBold, Common::UNK_LANG, false);
	_gridItemSizeLabel->setValue(ConfMan.getInt("grid_items_per_row"));
#ifndef ANDROID_BACKEND
	if (!packagedAppName().empty())
#endif
		_storageLabel = new StaticTextWidget(this, 0, 0, 1, 1, Common::U32String(), Graphics::kTextAlignRight);
	if (!packagedAppName().empty() && !ConfMan.get("app_site").empty()) {
		const Common::String site = ConfMan.get("app_site");
		Common::String shown = site;
		if (shown.hasPrefix("https://"))
			shown = Common::String(shown.c_str() + 8);
		else if (shown.hasPrefix("http://"))
			shown = Common::String(shown.c_str() + 7);
		while (shown.hasSuffix("/"))
			shown.deleteLastChar();
		// I18N: Tooltip of the QR code of a packaged app's website. %s is the site's address
		_siteCode = new PicButtonWidget(this, 0, 0, 1, 1, Common::U32String::format(_("Scan with a phone, or click to open %s"), shown.c_str()), kOpenSiteCmd);
		_siteCode->setButtonDisplay(false);
	}
	_dateLabel = nullptr;
	_dateShown = 0;
	if (!packagedAppName().empty()) {
		_dateLabel = new StaticTextWidget(this, 0, 0, 1, 1, Common::U32String(), Graphics::kTextAlignRight, Common::U32String(), ThemeEngine::kFontStyleTooltip);
		updateDate();
	}
#ifdef ANDROID_BACKEND
	_playUserButton = nullptr;
	if (!packagedAppName().empty()) {
		_playUserButton = new ButtonWidget(this, 0, 0, 1, 1, Common::U32String(), _("Choose which Google Play user is shown here"), kPlayUserCmd);
		updatePlayUser();
	}
	_accountButton = nullptr;
	if (AccountDialog::isOffered())
		// I18N: Button that opens the screen that links this TV to an account
		_accountButton = new ButtonWidget(this, 0, 0, 1, 1, _("Account"), _("Link this TV to an account"), kAccountCmd);
	_catalogButton = nullptr;
	if (CatalogDialog::isOffered())
		// I18N: Button that opens the list of games there are
		_catalogButton = new ButtonWidget(this, 0, 0, 1, 1, _("Catalog"), _("See the games there are"), kCatalogCmd);
#endif
#ifndef ANDROID_BACKEND
	if (!packagedAppName().empty() && !ConfMan.get("app_update_url").empty())
		// I18N: Button in a packaged app built on ScummVM that looks for a newer version of the app
		_updatesButton = new ButtonWidget(this, 0, 0, 1, 1, _("Check for Updates"), Common::U32String(), kCheckUpdatesCmd);
#endif

	// Add list with game titles
	_backgroundType = ThemeEngine::kDialogBackgroundLibrary;
	_grid = new GridWidget(this, "LauncherGrid.IconArea");
	_grid->setMultiSelectEnabled(true);
	_grid->setFilterMatcher(LauncherFilterMatcher, this);

	// Populate the list
	updateListing();

	// Restore last selection
	Common::String last(ConfMan.get("lastselectedgame", Common::ConfigManager::kApplicationDomain));
	selectTarget(last);

	// En-/disable the buttons depending on the list selection
	updateButtons();
}

void LauncherGrid::updateSelectionAfterRemoval() {
	if (_grid) {
		_grid->clearSelection();

		// Select at the same index as before, or the last item if out of bounds
		_grid->_lastSelectedEntryID = MIN((int)getSelectedItems().size() - 1, _grid->_lastSelectedEntryID);
		_grid->markSelectedItem(_grid->_lastSelectedEntryID, true);
	}
}

#endif // !DISABLE_LAUNCHERDISPLAY_GRID

void LauncherDialog::confirmRemoveGames(const Common::Array<bool> &selectedItemsIn) {
	// Package tiles that aren't installed (empty domain names) are never removed
	Common::Array<bool> selectedItems = selectedItemsIn;
	for (int i = 0; i < (int)selectedItems.size(); ++i) {
		if (selectedItems[i] && (i >= (int)_domains.size() || _domains[i].empty()))
			selectedItems[i] = false;
	}

	// Count selected items
	int selectedCount = 0;
	int onlySelected = -1;
	for (int i = 0; i < (int)selectedItems.size(); ++i) {
		if (selectedItems[i]) {
			selectedCount++;
			onlySelected = i;
		}
	}

	// Validate that at least one item is selected
	if (selectedCount == 0) {
		return;
	}

	// Use standard message box if only one item is selected
	if (selectedCount == 1) {
		removeGame(onlySelected);
		return;
	}
	// Build the confirmation message with count
	Common::U32String message = Common::U32String::format(
		_("Do you really want to remove the following %d game configurations?\n\n"),
		selectedCount);
#ifdef ANDROID_BACKEND
	for (uint i = 0; i < selectedItems.size(); ++i) {
		if (selectedItems[i] && !packageOf(_domains[i]).empty()) {
			message += _("Downloaded games are deleted from this device; saves are kept.") + Common::U32String("\n\n");
			break;
		}
	}
#endif

	// Build array of game titles to display
	Common::StringArray gameTitles;
	for (int i = 0; i < (int)selectedItems.size(); ++i) {
		if (selectedItems[i]) {
			// i is the index in _domains and _domainTitles
			if (i >= 0 && i < (int)_domains.size()) {
				Common::String gameTitle = (i < (int)_domainTitles.size()) ? _domainTitles[i] : _domains[i];
				gameTitles.push_back(gameTitle);
			}
		}
	}

	RemovalConfirmationDialog alert(message, gameTitles);
	if (alert.runModal() == RemovalConfirmationDialog::kRemovalYes) {
		removeGames(selectedItems, getType() == kLauncherDisplayGrid);
	}
}

void LauncherDialog::removeGames(const Common::Array<bool> &selectedItems, bool isGrid) {
	// Check if any items are selected
	if (!hasAnySelection(selectedItems))
		return;

	int selPos = -1;
	Common::StringArray domainsToRemove;
	Common::String packages;

	for (int idx = selectedItems.size() - 1; idx >= 0; --idx) {
		if (selectedItems[idx]) {
			if (idx >= 0 && idx < (int)_domains.size() && !_domains[idx].empty()) {
				if (_groupBy != kGroupByNone && !isGrid) {
					selPos = getItemPos(idx);
				}
#ifdef ANDROID_BACKEND
				// A download goes with its files, when ScummVM restarts
				const Common::String package = packageOf(_domains[idx]);
				if (!package.empty()) {
					packages += (packages.empty() ? "" : "\n") + package;
					continue;
				}
#endif
				domainsToRemove.push_back(_domains[idx]);
			}
		}
	}

	// Remove games and addons
	removeGamesWithAddons(domainsToRemove);

	updateListing(selPos);
	// Update UI - each subclass handles its own selection update
	updateSelectionAfterRemoval();
	updateButtons();
	g_gui.scheduleTopDialogRedraw();
#ifdef ANDROID_BACKEND
	if (!packages.empty())
		JNI::removePackages(packages);
#endif
}

RemovalConfirmationDialog::RemovalConfirmationDialog(const Common::U32String &message, const Common::StringArray &gameTitles)
	: Dialog(""),
	  _message(message),
	  _gameTitles(gameTitles),
	  _scrollContainer(nullptr),
	  _buttonWidth(g_gui.xmlEval()->getVar("Globals.Button.Width", 0)),
	  _buttonHeight(g_gui.xmlEval()->getVar("Globals.Button.Height", 0)),
	  _scrollbarWidth(g_gui.xmlEval()->getVar("Globals.Scrollbar.Width", 0)) {

	// Create scroll container with bogus size (will be sized in reflowLayout)
	_scrollContainer = new ScrollContainerWidget(this, 10, 10, 20, 20);
	_scrollContainer->setBackgroundType(ThemeEngine::kWidgetBackgroundPlain);

	// Create Game Widgets with bogus size (will be sized in reflowLayout)
	for (uint i = 0; i < _gameTitles.size(); ++i) {
		_gameNameWidgets.push_back(new StaticTextWidget(_scrollContainer, 0, 0, 0, 0, _gameTitles[i], Graphics::kTextAlignLeft));
	}

	// Create Button Widgets with bogus size (will be sized in reflowLayout)
	_buttons.push_back(new ButtonWidget(this, 0, 0, 0, 0, Common::U32String(_("Yes")), Common::U32String(), kRemovalYes, Common::ASCII_RETURN));
	_buttons.push_back(new ButtonWidget(this, 0, 0, 0, 0, Common::U32String(_("No")), Common::U32String(), kRemovalNo, Common::ASCII_ESCAPE));

	reflowLayout();
}

RemovalConfirmationDialog::~RemovalConfirmationDialog() {
}

void RemovalConfirmationDialog::reflowLayout() {
	int16 screenW, screenH;
	const Common::Rect safeArea = g_system->getSafeOverlayArea(&screenW, &screenH);

	const int buttonCount = _buttons.size();
	const int buttonsTotalWidth = buttonCount * _buttonWidth + (buttonCount - 1) * kButtonSpacing;

	_maxlineWidth = g_gui.getFont().wordWrapText(_message, safeArea.width() - 2 * kHorizontalMargin, _messageLines);

	// Calculate desired dialog size
	_w = MAX(_maxlineWidth, buttonsTotalWidth) + 2 * kHorizontalMargin;
	_w = MIN((uint16)_w, (uint16)safeArea.width());

	int curY = 10;

	// restrict the overall container height to max of 18 lines
	_h = MIN((int)safeArea.height(), (int)(kLineHeight * (18 + 2) + curY + 5 + _buttonHeight));

	// Center the dialog
	_x = (screenW - _w) / 2;
	_y = (screenH - _h) / 2;

	safeArea.constrain(_x, _y, _w, _h);

	int gameListHeight = _h;
	gameListHeight -= curY;
	gameListHeight -= (int)_messageWidgets.size() * kLineHeight;
	gameListHeight -= 5;
	gameListHeight -= kLineHeight;
	gameListHeight -= _buttonHeight;

	// Cleanup message line widgets
	if (_messageWidgets.size() > 0) {
		for (uint i = 0; i < _messageWidgets.size(); ++i) {
			removeWidget(_messageWidgets[i]);
			delete _messageWidgets[i];
		}
	}
	_messageWidgets.clear();

	for (uint i = 0; i < _messageLines.size(); ++i) {
		_messageWidgets.push_back(new StaticTextWidget(this, kHorizontalMargin, curY, _w - 2 * kHorizontalMargin, kLineHeight, _messageLines[i], Graphics::kTextAlignCenter));
		curY += kLineHeight;
	}
	_messageLines.clear();

	curY -= kLineHeight;
	curY += 5;

	// Position scroll container
	_scrollContainer->setPos(kHorizontalMargin, curY);
	_scrollContainer->setSize(_w - 2 * kHorizontalMargin - _scrollbarWidth, gameListHeight);

	// Size and Position game line widgets
	int gameY = kGamePadding;
	for (uint i = 0; i < _gameNameWidgets.size(); ++i) {
		_gameNameWidgets[i]->setPos(kGamePadding, gameY);
		_gameNameWidgets[i]->setSize(_scrollContainer->getWidth() - 2 * kGamePadding - _scrollbarWidth, kLineHeight);
		gameY += kLineHeight;
	}

	curY += gameListHeight + kLineHeight;

	// Size and Position button widgets
	if (buttonCount) {
		int buttonPos = (_w - buttonsTotalWidth) / 2;
		for (int i = 0; i < buttonCount; ++i) {
			_buttons[i]->setPos(buttonPos, curY);
			_buttons[i]->setSize(_buttonWidth, _buttonHeight);
			buttonPos += _buttonWidth + kButtonSpacing;
		}
	}

	Dialog::reflowLayout();
}

void RemovalConfirmationDialog::handleCommand(CommandSender *sender, uint32 cmd, uint32 data) {
	if (cmd == kRemovalYes || cmd == kRemovalNo) {
		setResult(cmd);
		close();
	} else {
		Dialog::handleCommand(sender, cmd, data);
	}
}

} // End of namespace GUI
