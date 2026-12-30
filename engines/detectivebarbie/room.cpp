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

#include "common/file.h"
#include "common/system.h"
#include "common/textconsole.h"
#include "common/util.h"
#include "detectivebarbie/room.h"

namespace DetectiveBarbie {

void Room::load(const char *name, int near, int far, int depthRange, int fullSizeDepth) {
	const Common::String base(name);
	_depth.load(Common::Path(base + ".gsc"));
	_shadowMap = PixelMap();
	if (Common::File::exists(Common::Path(base + ".gss"))) // The maze has none
		_shadowMap.load(Common::Path(base + ".gss"));
	_cells.load(Common::Path(base + ".bbw"));
	loadPicture(Common::Path(base + ".c16"), width(), height(), _pixels);
	_picture.init(width(), height(), width() * 2, &_pixels[0], g_system->getScreenFormat());

	_boxes.clear();
	_flat = false;
	_aimed = false;
	_near = near;
	_depthRange = depthRange;
	_fullSizeDepth = fullSizeDepth;
	_slope = (double)(far - near) / depthRange;
	_depthStep = MAX(1, (int)(1 / _slope));
	setCamera(1. / 3, 600, 450);
}

void Room::setCamera(double zoomDepth, int minWidth, int minHeight) {
	_zoomDepth = zoomDepth;
	_minWidth = minWidth;
	_minHeight = minHeight;
}

// The view closes in as the player walks away, and never leaves the picture
void Room::lookAt(int x, int y, int z) {
	if (_flat)
		return;
	if (_aimed) {
		if (_aimFrames > 0) {
			setView(Common::Rect(_view.left + (_aim.left - _view.left) / _aimFrames, _view.top + (_aim.top - _view.top) / _aimFrames,
			                     _view.right + (_aim.right - _view.right) / _aimFrames, _view.bottom + (_aim.bottom - _view.bottom) / _aimFrames));
			_aimFrames--;
		}
		return;
	}
	const double t = 1 - MIN(1., z / (_depthRange * _zoomDepth));
	double w = MIN<double>(width(), (width() - _minWidth) * t + _minWidth);
	double h = MIN<double>(height(), (height() - _minHeight) * t + _minHeight);
	const double shape = (double)_minWidth / _minHeight;
	if (w / h > shape)
		w = h * shape;
	else
		h = w / shape;

	int left = (int)(x - w / 2), right = (int)(x + w / 2);
	if (left < 0) {
		left = 0;
		right = (int)w;
	} else if (right >= width()) {
		right = width() - 1;
		left = (int)(width() - w);
	}
	int top = (int)(y - h / 2), bottom = (int)(y + h / 2);
	if (top < 0) {
		top = 0;
		bottom = (int)h;
	} else if (bottom >= height()) {
		bottom = height() - 1;
		top = (int)(height() - h);
	}
	setView(Common::Rect(left, top, right + 1, bottom + 1));
}

void Room::setView(const Common::Rect &view) {
	const int left = view.left, top = view.top;
	_view = view;
	_stepX = (_view.width() << 16) / kScreenWidth;
	_stepY = (_view.height() << 16) / kScreenHeight;
	// The game starts at a whole number of screen pixels, so the picture doesn't shimmer
	_startX = ((0xffffffffu / _stepX * (uint32)left) >> 16) * _stepX;
	_startY = ((0xffffffffu / _stepY * (uint32)top) >> 16) * _stepY;
}

void Room::aim(int x, int y, int w, int h, int frames) {
	w = CLIP(w, _minWidth, width());
	h = CLIP(h, _minHeight, height());
	// Both edges are in the view, so it's one pixel larger
	w = MIN(w / 2 * 2 + 1, width());
	h = MIN(h / 2 * 2 + 1, height());
	const int left = CLIP(x - w / 2, 0, width() - w), top = CLIP(y - h / 2, 0, height() - h);
	_aim = Common::Rect(left, top, left + w, top + h);
	_aimed = true;
	_aimFrames = frames;
}

void Room::paste(const byte *pixels, int x, int y, int w, int h) {
	x -= w / 2;
	y -= h / 2;
	const Graphics::PixelFormat disc(2, 5, 6, 5, 0, 11, 5, 0, 0);
	for (int row = 0; row < h; row++) {
		for (int column = 0; column < w; column++, pixels += 2) {
			byte r, g, b;
			disc.colorToRGB(READ_LE_UINT16(pixels), r, g, b);
			if (x + column < width() && y + row < height())
				_picture.setPixel(x + column, y + row, _picture.format.RGBToColor(r, g, b));
		}
	}
}

void Room::loadFlat(const char *name) {
	loadPicture(Common::Path(Common::String(name) + ".c16"), kScreenWidth, kScreenHeight, _pixels);
	_picture.init(kScreenWidth, kScreenHeight, kScreenWidth * 2, &_pixels[0], g_system->getScreenFormat());
	_boxes.clear();
	_flat = true;
	_aimed = false;
	_view = Common::Rect(0, 0, kScreenWidth, kScreenHeight);
	_stepX = _stepY = 65536;
	_startX = _startY = 0;
}

void Room::project(int &x, int &y, int &z, int &scale) const {
	if (_flat)
		return;
	x = (int)((x * 65536. - _startX) / 65536. * (0xffffffffu / _stepX) / 65536.);
	y = (int)((y * 65536. - _startY) / 65536. * (0xffffffffu / _stepY) / 65536.);
	scale = sizeAt(scale, z);
	scale = (int)((uint32)scale * (0xffffffffu / _stepX) >> 16);
	z = depthAt(z);
}

Common::Point Room::toRoom(int x, int y) const {
	return Common::Point(pictureX(x), pictureY(y));
}

int Room::sizeAt(int scale, int z) const {
	const double d = z * _slope + _near;
	return d ? (int)(scale * _fullSizeDepth / d) : scale;
}

// The size she takes up. The game works this one out in whole numbers.
int Room::perspective(int scale, int z) const {
	const int d = (int)(z * _slope) + (int)_near;
	return CLIP(d ? (int)(scale * _fullSizeDepth) / d : scale, 1, 1280);
}

double Room::walkSpeed(int scale, int z, int pixels) const {
	return (int)((uint32)sizeAt(scale, z) * (0xffffffffu / _stepX) >> 16) * pixels / 256.;
}

// ---- What's solid ----

void Room::addBox(const SolidBox &box) {
	removeBox(box);
	_boxes.push_back(box);
}

void Room::removeBox(const SolidBox &box) {
	_boxes.remove(box);
}

Room::Extent Room::extent(const Body &b, int scale, int x, int y, int z) {
	const int w = (b.width * scale) >> 8, h = (b.height * scale) >> 8, d = (b.depth * scale) >> 8;
	Extent e;
	e.x1 = x + ((b.dx * scale) >> 8) - (w >> 1);
	e.y1 = y + ((b.dy * scale) >> 8) - (h >> 1);
	e.z1 = z + ((b.dz * scale) >> 8) - (d >> 1);
	e.x2 = e.x1 + w;
	e.y2 = e.y1 + h;
	e.z2 = e.z1 + d;
	return e;
}

// Calls hit(top, bottom, block) for each solid part of the picture that overlaps e across
// and in depth, between e.y1 and yTo. Stops when it returns true.
// block is the top of the block it's in, and a solid block is one part.
template<typename F>
bool Room::forBoxes(const Extent &e, int yTo, F hit) const {
	const int cw = width() / _cells.nx, ch = height() / _cells.ny, cd = 256 / _cells.nz;
	const int d1 = depthAt(e.z1), d2 = depthAt(e.z2);
	for (int cz = MAX(0, d1 / cd); cz <= MIN(_cells.nz - 1, d2 / cd); cz++) {
		for (int cy = MAX(0, e.y1 / ch); cy <= MIN(_cells.ny - 1, yTo / ch); cy++) {
			for (int cx = MAX(0, e.x1 / cw); cx <= MIN(_cells.nx - 1, e.x2 / cw); cx++) {
				const uint32 v = _cells.cell(cx, cy, cz);
				if (v == 1) {
					if (hit(cy * ch, cy * ch + ch, cy * ch))
						return true;
				} else if (v) {
					const byte *b = &_cells.data[v + 4];
					for (uint32 n = READ_LE_UINT32(&_cells.data[v]); n; n--, b += 6) {
						if (e.x1 <= b[1] + cx * cw && b[0] + cx * cw <= e.x2 &&
						    d1 <= b[5] + cz * cd && b[4] + cz * cd <= d2 &&
						    hit(b[2] + cy * ch, b[3] + cy * ch, cy * ch))
							return true;
					}
				}
			}
		}
	}
	return false;
}

bool Room::isFree(const Body &body, int x, int y, int z) const {
	const Extent e = extent(body, perspective(body.scale, z), x, y, z);
	if (e.z1 >= _depthRange || e.z2 < 0 || e.y2 >= height() || e.y2 < 0 || e.x1 >= width() || e.x2 < 0)
		return false;
	if (forBoxes(e, e.y2, [&](int top, int bottom, int) { return e.y1 <= bottom && top <= e.y2; }))
		return false;

	const Extent r = extent(body, CLIP(body.scale, 1, 1280), x, y, z);
	for (const auto &b : _boxes) {
		if (r.x1 <= b.x2 && b.x1 <= r.x2 && r.z1 <= b.z2 && b.z1 <= r.z2 && r.y1 <= b.y2 && b.y1 <= r.y2)
			return false;
	}
	return true;
}

int Room::roomBelow(const Body &body, int x, int y, int z, int limit) const {
	const Extent e = extent(body, perspective(body.scale, z), x, y, z);
	if (e.z1 >= _depthRange || e.z2 < 0 || e.y2 >= height() || e.y2 < 0 || e.x1 >= width() || e.x2 < 0)
		return -1;
	const int yTo = MIN(height() - 1, limit + e.y2);
	int free = yTo - e.y2 - 1;
	const int blockHeight = height() / _cells.ny;
	if (forBoxes(e, yTo, [&](int top, int bottom, int block) {
			// The game lets her stand in a solid block, and doesn't look far above her feet
			if (bottom - top == blockHeight) {
				if (bottom < e.y2)
					return true;
				free = MIN(free, bottom - e.y2);
				return false;
			}
			if (e.y2 - blockHeight - block >= free || e.y1 > bottom)
				return false;
			if (top <= e.y2)
				return true;
			free = MIN(free, top - e.y2 - 1);
			return false;
		}))
		return -1;

	const Extent r = extent(body, CLIP(body.scale, 1, 1280), x, y, z);
	for (const auto &b : _boxes) {
		if (r.x1 <= b.x2 && b.x1 <= r.x2 && r.z1 <= b.z2 && b.z1 <= r.z2 && r.y1 <= b.y2) {
			if (b.y1 <= r.y2)
				return -1;
			free = MIN(free, b.y1 - r.y2);
		}
	}
	return free;
}

int Room::roomAbove(const Body &body, int x, int y, int z, int limit) const {
	int free = 0;
	while (free < limit && isFree(body, x, y - free - 1, z))
		free++;
	return free;
}

// ---- Drawing ----

void Room::drawBackground(Graphics::Surface &screen) const {
	for (int y = 0; y < kScreenHeight; y++) {
		const uint16 *src = (const uint16 *)_picture.getBasePtr(0, pictureY(y));
		uint16 *dst = (uint16 *)screen.getBasePtr(0, y);
		uint32 at = _startX;
		for (int x = 0; x < kScreenWidth; x++, at += _stepX)
			dst[x] = src[at >> 16];
	}
}

void Room::drawGlass(Graphics::Surface &screen, int cx, int cy, int radius) {
	_glassX = cx;
	_glassY = cy;
	_glassRadius = radius;
	for (int y = MAX(0, cy - radius); y < MIN<int>(kScreenHeight, cy + radius); y++) {
		const int half = (int)sqrt((double)(radius * radius - (y - cy) * (y - cy)));
		const int sy = CLIP((_startY + _stepY / 2 * (y + cy)) / 65536, 0, height() - 1);
		uint16 *dst = (uint16 *)screen.getBasePtr(0, y);
		for (int x = MAX(0, cx - half); x < MIN<int>(kScreenWidth, cx + half); x++) {
			const int sx = CLIP((_startX + _stepX / 2 * (x + cx)) / 65536, 0, width() - 1);
			dst[x] = *(const uint16 *)_picture.getBasePtr(sx, sy);
		}
	}
}

// The game makes these two maps the size of the screen in a different way than the picture. It
// starts at the view's own edge, and it's one pixel off to the side.
void Room::magnify(Graphics::Surface &screen, const Graphics::Surface &from, int cx, int cy, int radius) {
	const int top = MAX(0, cy - radius), start = top + MIN(cy, radius) / 2;
	for (int y = top; y < MIN<int>(kScreenHeight, cy + radius); y++) {
		const int half = (int)sqrt((double)(radius * radius - (y - cy) * (y - cy)));
		const uint16 *src = (const uint16 *)from.getBasePtr(0, start + (y - top) / 2);
		uint16 *dst = (uint16 *)screen.getBasePtr(0, y);
		for (int x = MAX(0, cx - half); x < MIN<int>(kScreenWidth, cx + half); x++)
			dst[x] = src[(x + cx) / 2];
	}
}

int Room::mapX(int x, bool inGlass) const {
	int start = _view.left, step = _stepX;
	uint32 perPixel = 0xffffffffu / _stepX;
	if (inGlass) {
		step /= 2;
		perPixel *= 2;
		start = MAX(0, start + (_view.width() - 1) / 4 - (kScreenWidth / 2 - _glassX) * step / 0xffff);
	}
	return MIN<int>(start + 1 + (int)(((uint64)x << 16) / perPixel), width() - 1);
}

int Room::mapY(int y, bool inGlass) const {
	int start = _view.top, step = _stepY;
	if (inGlass) {
		step /= 2;
		start = MAX(0, start + (_view.height() - 1) / 4 - (kScreenHeight / 2 - _glassY) * step / 0xffff);
	}
	return MIN(start + (step * y >> 16), height() - 1);
}

// Follows the game's own arithmetic, run by run, so sprites cover the same pixels
void Room::drawSprite(Graphics::Surface &screen, const byte *frame, const Blit &blit) const {
	const int scale = MIN(blit.scale, 1280);
	if (scale <= 0)
		return;
	const bool wide = frame[0] == 'T';
	const bool useDepth = blit.useDepth && !_flat;
	const int w = READ_LE_UINT16(frame + 4), h = READ_LE_UINT16(frame + 6);
	const int outW = (w * scale) >> 8, outH = (h * scale) >> 8;
	const int left = blit.x - ((w * scale) >> 9), top = blit.y - ((h * scale) >> 9);
	if (left >= kScreenWidth || left + outW <= 0 || top >= kScreenHeight || top + outH <= 0)
		return;
	const int step = 0x10000 / scale;
	const Graphics::PixelFormat &format = screen.format;

	auto length = [&](const byte *&p) {
		int n = *p++;
		if (wide && n == 255) {
			n = READ_LE_UINT16(p);
			p += 2;
		}
		return n;
	};

	const byte *row = frame + 8;
	int rowIndex = 0;
	for (int oy = 0; oy < outH; oy++) {
		const int want = (oy * step) >> 8;
		for (; rowIndex < MIN(want, h - 1); rowIndex++) {
			for (int x = 0; x < w;) {
				x += length(row);
				if (x < w) {
					const int n = length(row);
					row += n;
					x += n;
				}
			}
		}
		const int y = top + oy;
		if (y < 0)
			continue;
		if (y >= kScreenHeight)
			break;

		int glassHalf = 0;
		if (blit.inGlass) {
			const int dy = y - _glassY;
			if (ABS(dy) >= _glassRadius)
				continue;
			glassHalf = (int)sqrt((double)(_glassRadius * _glassRadius - dy * dy));
		}

		uint16 *dst = (uint16 *)screen.getBasePtr(0, y);
		const byte *depth = nullptr;
		if (useDepth)
			depth = _depth.row(mapY(y, blit.inGlass));
		const byte *p = row;
		int along = 0, part = 0;
		for (int x = 0; x < w;) {
			int n = length(p);
			x += n;
			part += n * scale;
			along += part >> 8;
			if (x >= w)
				break;
			n = length(p);
			x += n;
			part = n * scale + (part & 255);
			for (int k = 0; k < part >> 8; k++, along++) {
				const int sx = blit.mirror ? left + outW - 1 - along : left + along;
				if (sx < 0 || sx >= kScreenWidth)
					continue;
				if (blit.inGlass && (sx < _glassX - glassHalf || sx >= _glassX + glassHalf))
					continue;
				if (useDepth) {
					if (blit.depth > depth[mapX(sx, blit.inGlass)])
						continue;
				}
				const byte *from = p + ((k * step) >> 8);
				uint16 color = blit.palette[*from];
				const int alpha = blit.mask ? blit.mask[from - frame] : blit.alpha;
				if (alpha != 255) {
					byte r, g, b, r2, g2, b2;
					format.colorToRGB(color, r, g, b);
					format.colorToRGB(dst[sx], r2, g2, b2);
					color = format.RGBToColor(r2 + (r - r2) * alpha / 255, g2 + (g - g2) * alpha / 255,
					                          b2 + (b - b2) * alpha / 255);
				}
				dst[sx] = color;
			}
			part &= 255;
			p += n;
		}
	}
}

// The outline starts at the feet and falls away from the light. Its columns run
// along a line square to that, and the angle is in degrees from straight down.
void Room::drawShadow(Graphics::Surface &screen, const byte *shape, int cx, int cy, int scale, int stretch, int angle) const {
	const int w = READ_LE_UINT16(shape + 4), h = READ_LE_UINT16(shape + 6);
	const double outW = (w * scale) >> 8, length = (scale * stretch) >> 8;
	if (outW < 1 || length < 1)
		return;

	Bytes solid;
	solid.resize(w * h);
	const byte *p = shape + 8;
	for (int x = 0; x < w; x++) {
		byte value = 0;
		for (int y = 0; y < h; value ^= 1) {
			for (int n = *p++; n; n--, y++)
				solid[y * w + x] = value;
		}
	}

	const double turn = CLIP(angle, -89, 89) * M_PI / 180;
	// One step along the outline's width, and one along its length
	double ax = 1, ay = -tan(turn), bx = tan(turn), by = 1, reach = length * cos(turn);
	if (ABS(angle) >= 45) {
		const double side = angle < 0 ? -1 : 1;
		ax = side / tan(turn);
		ay = -side;
		bx = side;
		by = side / tan(turn);
		reach = length * fabs(sin(turn));
	}
	const double det = ax * by - ay * bx;
	const Graphics::PixelFormat &format = screen.format;
	const int size = (int)(outW + length * 2);
	for (int y = MAX(0, cy - size); y < MIN<int>(kScreenHeight, cy + size); y++) {
		uint16 *dst = (uint16 *)screen.getBasePtr(0, y);
		const byte *map = _shadowMap.row(mapY(y, false));
		for (int x = MAX(0, cx - size); x < MIN<int>(kScreenWidth, cx + size); x++) {
			const double a = ((x - cx) * by - (y - cy) * bx) / det + outW / 2;
			const double b = ((y - cy) * ax - (x - cx) * ay) / det;
			if (a < 0 || a >= outW || b < 0 || b >= reach)
				continue;
			if (!solid[(int)(b * h / reach) * w + (int)(a * w / outW)] || map[mapX(x, false)] >= 128)
				continue;
			byte r, g, bl;
			format.colorToRGB(dst[x], r, g, bl);
			dst[x] = format.RGBToColor(r * 3 / 4, g * 3 / 4, bl * 3 / 4);
		}
	}
}

} // End of namespace DetectiveBarbie
