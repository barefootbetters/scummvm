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

// Allow use of stuff in <time.h>
#define FORBIDDEN_SYMBOL_EXCEPTION_time_h

#include "common/memstream.h"
#include "common/printman.h"
#include "common/textconsole.h"

#include "image/png.h"

#include "backends/platform/android/jni-android.h"
#include "backends/platform/android/printing.h"

namespace {

// US Letter at 144 dpi. The Humongous Entertainment games draw their pages
// at this size, so without Fit to page they come out exactly right.
const int kPaperDpi = 144;
const int kPaperShortSide = 1224;
const int kPaperLongSide = 1584;

class AndroidTVPrintingManager : public Common::PrintingManager {
public:
	Common::StringArray listPrinterNames() const override {
		return Common::StringArray(1, getDefaultPrinterName());
	}

	Common::String getDefaultPrinterName() const override {
		return "Phone or computer";
	}

	Common::Rect getPaperDimensions() const override {
		return _orientation == kPageOrientationLandscape
			? Common::Rect(kPaperLongSide, kPaperShortSide)
			: Common::Rect(kPaperShortSide, kPaperLongSide);
	}

	Common::Rect getPrintableArea() const override {
		return getPaperDimensions();
	}

	void doPrint(const Graphics::ManagedSurface &surf, const Common::Rect &destRect) override;
};

void AndroidTVPrintingManager::doPrint(const Graphics::ManagedSurface &surf, const Common::Rect &destRect) {
	byte palette[256 * 3];
	surf.grabPalette(palette, 0, 256);

	Common::MemoryWriteStreamDynamic png(DisposeAfterUse::YES);
	if (!Image::writePNG(png, surf, palette)) {
		warning("AndroidTVPrintingManager::doPrint: Could not encode the page");
		return;
	}
	JNI::printPage(png.getData(), png.size(), destRect, getPaperDimensions(), kPaperDpi);
}

} // End of anonymous namespace

Common::PrintingManager *createAndroidTVPrintingManager() {
	return new AndroidTVPrintingManager();
}
