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

#ifndef GUI_WIDGETS_GRID_H
#define GUI_WIDGETS_GRID_H

#include "gui/dialog.h"
#include "gui/widgets/scrollbar.h"
#include "common/platform.h"
#include "common/str.h"

#include "image/bmp.h"
#include "image/png.h"
#include "graphics/svg.h"

namespace GUI {

class ScrollBarWidget;
class GridItemWidget;
class GridWidget;
class FluidScroller;

enum {
	kPlayButtonCmd = 'PLAY',
	kEditButtonCmd = 'EDIT',
	kLoadButtonCmd = 'LOAD',
	kOpenTrayCmd = 'OPTR',
	kItemClicked = 'LBX1',
	kItemDoubleClickedCmd = 'LBX2',
	kItemSizeCmd = 'SIZE',
	// A package tile asks to be installed (a Get tile) or updated (the tray's Update)
	kInstallPackageCmd = 'INST',
	kUpdateButtonCmd = 'UPDT',
	// The tray's Delete download, for a game that came as a package
	kDeleteDownloadCmd = 'DELD',
	// A Buy tile asks for its Google Play listing
	kBuyCmd = 'BUYG',
	kWishCmd = 'WISH',
	// An Open tile asks for its storybook's app
	kOpenBookCmd = 'BOOK'
};

/** A picture from the icon set, or null if it isn't there. The size is for an SVG. */
Common::SharedPtr<Graphics::ManagedSurface> loadSurfaceFromFile(const Common::String &name, int renderWidth = 0, int renderHeight = 0);
/** Scale a picture to fit in a space, with its own proportions. */
Common::SharedPtr<Graphics::ManagedSurface> scaleGfx(Common::SharedPtr<Graphics::ManagedSurface> &gfx, int w, int h, bool filtering);

/* GridItemInfo */
struct GridItemInfo {
	// What the tile is: a game in the library, a package that can be
	// installed (Get), a game whose package has a newer version (Update), a
	// game sold on Google Play (Buy), or a storybook installed as its own app
	// (Open). In the Catalog, where nothing starts or installs: a game that's
	// wished for, one on sale, or one the player has
	enum Kind {
		kKindInstalled,
		kKindGet,
		kKindUpdate,
		kKindBuy,
		kKindBook,
		kKindWishlist,
		kKindAvailable,
		kKindOwned
	};

	bool		isHeader, validEntry;
	Kind		kind = kKindInstalled;
	// The game is a downloaded package, so its tray can delete the download
	bool		canDelete = false;

	// A game in the library has saves and settings; a Get, Buy or Open tile doesn't
	bool inLibrary() const { return kind == kKindInstalled || kind == kKindUpdate; }
	int 		entryID;
	Common::String 		engineid;
	Common::String 		gameid;
	Common::String 		title;
	Common::String		description;
	Common::String		extra;
	// The library entry's config domain; empty for package and store tiles
	Common::String		target;
	Common::String 		thumbPath;
	// Generic attribute value, may be any piece of metadata
	Common::String		attribute;
	Common::Language	language;
	Common::Platform 	platform;
	bool                    canLoadGame;

	int32				x, y, w, h;

	GridItemInfo(int id, const Common::String &eid, const Common::String &gid, const Common::String &t,
		const Common::String &d, const Common::String &e, Common::Language l, Common::Platform p, bool v, bool cl)
		: entryID(id), gameid(gid), engineid(eid), title(t), description(d), extra(e), language(l), platform(p), validEntry(v), canLoadGame(cl), isHeader(false) {
		thumbPath = Common::String::format("icons/%s-%s.png", engineid.c_str(), gameid.c_str());
	}

	// Classics: an icon of the entry's own, icons/targets/<target>.png, is
	// tried before the game's, so two entries of one game (BASS and BASS HD)
	// can differ. Its own folder, since a target named after the engine
	// ("sky") would read the engine's icons/sky.png.
	void setTarget(const Common::String &t) {
		target = t;
		thumbPath = Common::String::format("icons/targets/%s.png", t.c_str());
	}

	// A cover that's a file of its own, not in the icon set
	void setCoverFile(const Common::String &file) { thumbPath = file; }
	bool hasCoverFile() const { return thumbPath.hasPrefix("/"); }

	GridItemInfo(const Common::String &groupHeader, int groupID) : title(groupHeader), description(groupHeader),
		isHeader(true), validEntry(true), entryID(groupID), language(Common::UNK_LANG), platform(Common::kPlatformUnknown) {
		thumbPath = Common::String("");
	}
};

/* GridItemTray */
class GridItemTray: public Dialog, public CommandSender {
	int				_entryID;
	GridWidget		*_grid;
	GuiObject		*_boss;
	ButtonWidget	*_playButton = nullptr;
	ButtonWidget	*_loadButton;
	ButtonWidget	*_editButton;
	ButtonWidget	*_updateButton = nullptr;
	ButtonWidget	*_deleteButton = nullptr;

	bool _mouseOutside;
public:
	// The tray's buttons are words: Saves and Settings, below a Play row when
	// withPlay is set, and above a Delete download row when canDelete is. With
	// canUpdate the Play row also has Update. trayHeight() gives the height
	// that many rows need; a full tray has two
	GridItemTray(GuiObject *boss, int x, int y, int w, int h, int entryID, GridWidget *grid, bool canUpdate = false, bool withPlay = true, bool canDelete = false);
	static int trayRows(bool withPlay, bool canDelete) { return 1 + (withPlay ? 1 : 0) + (canDelete ? 1 : 0); }
	static int trayHeight(int fullHeight, int rows) { return fullHeight * (4 * rows + 1) / 9; }
	void enableLoadButton(bool canLoad) { _loadButton->setEnabled(canLoad); }

	void receivedFocus(int x = -1, int y = -1) override;
	void handleCommand(CommandSender *sender, uint32 cmd, uint32 data) override;
	void handleMouseDown(int x, int y, int button, int clickCount) override;
	void handleMouseUp(int x, int y, int button, int clickCount) override;
	void handleMouseWheel(int x, int y, int direction) override;
	void handleMouseMoved(int x, int y, int button) override;
};


/* GridWidget */
class GridWidget : public ContainerWidget, public CommandSender {
	friend class GridItemWidget;
public:
	typedef bool (*FilterMatcher)(void *arg, int idx, const Common::U32String &item, const Common::U32String &token);

protected:
	Common::HashMap<int, Common::SharedPtr<Graphics::ManagedSurface> > _platformIcons;
	Common::HashMap<int, Common::SharedPtr<Graphics::ManagedSurface> > _languageIcons;
	Common::HashMap<int, Common::SharedPtr<Graphics::ManagedSurface> > _extraIcons;
	Common::HashMap<int, Graphics::AlphaType> _platformIconsAlpha;
	Common::HashMap<int, Graphics::AlphaType> _languageIconsAlpha;
	Common::HashMap<int, Graphics::AlphaType> _extraIconsAlpha;
	Common::SharedPtr<Graphics::ManagedSurface> _disabledIconOverlay;
	// Images are mapped by filename -> surface.
	Common::HashMap<Common::String, Common::SharedPtr<Graphics::ManagedSurface> > _loadedSurfaces;

	Common::Array<GridItemInfo>			_dataEntryList;
	Common::Array<GridItemInfo>			_headerEntryList;
	Common::Array<GridItemInfo *>		_sortedEntryList;
	Common::Array<GridItemInfo *>		_visibleEntryList;

	Common::String							_groupingAttribute;
	Common::HashMap<Common::U32String, int>	_groupValueIndex;
	Common::Array<bool>						_groupExpanded;
	Common::U32String						_groupHeaderPrefix;
	Common::U32String						_groupHeaderSuffix;
	Common::Array<Common::U32String>		_groupHeaders;
	Common::StringMap							_metadataNames;
	Common::HashMap<int, Common::Array<int> >	_itemsInGroup;

	Common::Array<GridItemWidget *>		_gridItems;

	ScrollBarWidget *_scrollBar;

	int				_scrollBarWidth;
	int				_scrollWindowHeight;
	int				_scrollWindowWidth;
	int				_scrollSpeed;
	float			_scrollPos;
	int				_innerHeight;
	int				_innerWidth;
	int				_thumbnailHeight;
	int				_thumbnailWidth;
	int				_flagIconHeight;
	int				_flagIconWidth;
	int				_platformIconHeight;
	int				_platformIconWidth;
	int				_extraIconHeight;
	int				_extraIconWidth;
	int				_minGridXSpacing;
	int				_minGridYSpacing;
	int				_rows;
	int				_itemsPerRow;
	int				_firstVisibleItem;
	int				_lastVisibleItem;
	bool			_isGridInvalid;

	int				_scrollWindowPaddingX;
	int				_scrollWindowPaddingY;
	int				_gridHeaderHeight;
	int				_gridHeaderWidth;
	int				_trayHeight;

	// The height the tallest tray any entry can open needs below its row
	int trayReserve() const;
	int entryTrayRows(const GridItemInfo &entry) const;

	bool			_multiSelectEnabled;	/// Flag for multi-selection

	FilterMatcher _filterMatcher;
	void *_filterMatcherArg;

	// Drag to scroll
	bool _isMouseDown;
	bool _isDragging;
	bool _selectionPending;
	int _dragStartY, _dragLastY;
	uint32 _mouseDownTime;
	static const int kDragThreshold = 5;

	FluidScroller *_fluidScroller;
	bool _wasAnimating;
	GridItemWidget *_highlightedItem = nullptr;
	// Set while a right-click selects an entry: it opens the tray instead of
	// starting the game
	bool _menuClick = false;

public:
	int				_gridItemHeight;
	int				_gridItemWidth;
	int				_gridXSpacing;
	int				_gridYSpacing;
	int				_thumbnailMargin;
	// Set when the theme gives the slot its own height
	// (Globals.Grid.ThumbnailHeightPercent): each cover then sits at the
	// bottom of its slot, centred, and what is drawn on a cover follows it
	bool			_thumbnailsBottomAligned;
	// Set when the theme also asks for a play band (Globals.Grid.PlayBand):
	// covers then sit at the top of their slot, and below a cover shorter
	// than the slot a band reads "Play"
	bool			_playBand;

	bool			_isTitlesVisible;
	/** Room the layout gives the grid that it leaves free at each side. */
	int				_sideMargin = 0;

	GridItemInfo	*_selectedEntry;

	Common::U32String	_filter;

	GridWidget(GuiObject *boss, const Common::String &name);
	~GridWidget();

	Common::SharedPtr<Graphics::ManagedSurface> filenameToSurface(const Common::String &name);
	Common::SharedPtr<Graphics::ManagedSurface> languageToSurface(Common::Language languageCode, Graphics::AlphaType &alphaType);
	Common::SharedPtr<Graphics::ManagedSurface> platformToSurface(Common::Platform platformCode, Graphics::AlphaType &alphaType);
	Common::SharedPtr<Graphics::ManagedSurface> demoToSurface(const Common::String &extraString, Graphics::AlphaType &alphaType);
	Common::SharedPtr<Graphics::ManagedSurface> disabledThumbnail();

	/// Update _visibleEntries from _allEntries and returns true if reload is required.
	bool calcVisibleEntries();
	void setEntryList(Common::Array<GridItemInfo> *list);
	void setAttributeValues(const Common::Array<Common::U32String> &attrs);
	void setMetadataNames(const Common::StringMap &metadata);
	void setTitlesVisible(bool vis);
	void markGridAsInvalid() { _isGridInvalid = true; }
	void setGroupHeaderFormat(const Common::U32String &prefix, const Common::U32String &suffix);

	void groupEntries();
	// Shows the entries in their own order, with no group headers
	void showUngrouped();
	void sortGroups();
	bool groupExpanded(int groupID) { return _groupExpanded[groupID]; }
	void toggleGroup(int groupID);
	void loadClosedGroups(const Common::U32String &groupName);
	void saveClosedGroups(const Common::U32String &groupName);

	void reloadThumbnails();
	void loadFlagIcons();
	void loadPlatformIcons();
	void loadExtraIcons();

	void destroyItems();
	void calcInnerHeight();
	void calcEntrySizes();
	void updateGrid();
	void move(int x, int y);
	void scrollToEntry(int id, bool forceToTop);
	void assignEntriesToItems();

	int getItemPos(int item);
	int getNewSel(int index);
	int getVisualPos(int entryID) const;
	void selectVisualRange(int startPos, int endPos);
	float getScrollPos() const { return _scrollPos; }
	int getSelected() const { return ((_selectedEntry == nullptr) ? -1 : _selectedEntry->entryID); }
	int getThumbnailHeight() const { return _thumbnailHeight; }
	int getThumbnailWidth() const { return _thumbnailWidth; }

	void handleMouseWheel(int x, int y, int direction) override;
	void handleMouseDown(int x, int y, int button, int clickCount) override;
	void handleMouseUp(int x, int y, int button, int clickCount) override;
	void handleMouseMoved(int x, int y, int button) override;
	void handleTickle() override;
	void applyScrollPos(); // Updates the grid's visual elements to match current scroll position
	void handleCommand(CommandSender *sender, uint32 cmd, uint32 data) override;
	void reflowLayout() override;

	// Let's accept the focus to prevent the search widget to get it.
	// This prevents the launcher to start with the virtual keyboard displayed.
	bool wantsFocus() override { return true; }
	// The arrow keys move the selection by entry, and Return starts it
	bool handleKeyDown(Common::KeyState state) override;
	Common::Rect getNavigationRect() const override;
	Common::Rect getNavigationTargetRect() const override;
	// The selected entry looks different while the grid has the focus
	void receivedFocusWidget() override { markAsDirty(); }
	void lostFocusWidget() override { markAsDirty(); }

	void cancelDrag() override;
	void cancelTickle() override;

	// Choosing the selected entry (OK, Return, a click). With a play band, an
	// installed game starts at once; anything else opens the tray
	void activateSelected();
	// The tray: Saves and Settings, with Play when choosing the entry doesn't
	// already start it. MENU and a right-click open it too
	void openTrayAtSelected();
	void scrollBarRecalc();

	void setSelected(int id);
	void setFilter(const Common::U32String &filter);
	void setFilterMatcher(FilterMatcher matcher, void *arg) { _filterMatcher = matcher; _filterMatcherArg = arg; }

	// Multi-selection methods
	void setMultiSelectEnabled(bool enabled) { _multiSelectEnabled = enabled; }
	bool isMultiSelectEnabled() const { return _multiSelectEnabled; }
	Common::Array<bool> _selectedItems;	/// Multiple selected items (bool array)
	int _lastSelectedEntryID = -1;		/// Used for Shift+Click range selection
	bool isItemSelected(int entryID) const;
	void markSelectedItem(int entryID, bool state);
	void clearSelection();
	const Common::Array<bool> &getSelectedItems() const { return _selectedItems; }
};

/* GridItemWidget */
class GridItemWidget : public ContainerWidget, public CommandSender {
protected:
	Common::SharedPtr<Graphics::ManagedSurface> _thumbGfx;
	Graphics::AlphaType _thumbAlpha;

	GridItemInfo	*_activeEntry;
	GridWidget		*_grid;
	bool			_isHighlighted;

public:
	GridItemWidget(GridWidget *boss);

	void move(int x, int y);
	void update();
	void updateThumb();
	void setActiveEntry(GridItemInfo &entry);

	void drawWidget() override;

	void handleMouseWheel(int x, int y, int direction) override;
	void handleMouseEntered(int button) override;
	void handleMouseLeft(int button) override;
	void handleMouseDown(int x, int y, int button, int clickCount) override;
	void handleMouseUp(int x, int y, int button, int clickCount) override;
	void handleMouseMoved(int x, int y, int button) override;
	void doSelection();
};

} // End of namespace GUI

#endif
