package org.scummvm.scummvm.retro;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.graphics.Typeface;
import android.text.Layout;
import android.text.StaticLayout;
import android.text.TextPaint;
import android.view.View;

import java.util.ArrayList;
import java.util.List;

/** Draws the guide, in Guided Play's own colors. Shrinks the text if it must. */
final class RetroGuidePanel extends View {
	/** What's on the panel. Made on one thread and drawn on another. */
	static final class Content {
		String area;
		String title;
		String position;
		final List<String> headings = new ArrayList<>();
		final List<String> texts = new ArrayList<>();
		final List<String> buttons = new ArrayList<>();

		static Content of(RetroGuide guide) {
			Content c = new Content();
			RetroGuide.Tip tip = guide.getTip();
			String area = guide.getAreaName();
			c.area = area != null ? area : "Castlevania";
			if (tip == null) {
				c.texts.add(guide.isPlaying() ? "No tips here right now." : "Tips show here once you're playing.");
				c.headings.add(null);
				return c;
			}
			c.title = tip.title;
			if (guide.getCount() > 1)
				c.position = "Tip " + guide.getPosition() + " of " + guide.getCount();
			String[] headings = { null, "Clue", "Answer" };
			for (int i = 0; i <= guide.getShown(); i++) {
				c.headings.add(headings[i]);
				c.texts.add(tip.texts[i]);
			}
			if (guide.getShown() == RetroGuide.NUDGE)
				c.buttons.add("L2: show the clue");
			else if (guide.getShown() == RetroGuide.CLUE)
				c.buttons.add("L2: show the answer");
			if (guide.getCount() > 1)
				c.buttons.add("Hold L2: next tip");
			return c;
		}

		@Override
		public boolean equals(Object o) {
			return o instanceof Content && toString().equals(o.toString());
		}

		@Override
		public int hashCode() {
			return toString().hashCode();
		}

		@Override
		public String toString() {
			return area + "|" + title + "|" + position + "|" + headings + "|" + texts + "|" + buttons;
		}
	}

	private static final int PANEL = Color.rgb(58, 36, 58);
	private static final int BORDER = Color.rgb(120, 84, 120);
	private static final int TEXT = Color.rgb(250, 250, 250);
	private static final int HEADING = Color.rgb(215, 196, 129);
	private static final int TAB = Color.rgb(89, 46, 89);

	// For a screen 1080 high
	private static final float AREA_SIZE = 26;
	private static final float TITLE_SIZE = 36;
	private static final float TEXT_SIZE = 30;
	private static final float SMALLEST = 0.6f;

	private final float _unit;
	private final Paint _paint = new Paint(Paint.ANTI_ALIAS_FLAG);
	private Content _content;

	RetroGuidePanel(Context context, int screenHeight) {
		super(context);
		_unit = screenHeight / 1080f;
	}

	void setContent(Content content) {
		if (content.equals(_content))
			return;
		_content = content;
		invalidate();
	}

	@Override
	protected void onDraw(Canvas canvas) {
		canvas.drawColor(PANEL);
		_paint.setColor(BORDER);
		canvas.drawRect(0, 0, 3 * _unit, getHeight(), _paint);
		if (_content == null)
			return;
		// TVs may cut off the edges of the picture
		int left = Math.round(28 * _unit);
		int width = getWidth() - left - Math.round(44 * _unit);
		float top = 48 * _unit;
		float bottom = getHeight() - 48 * _unit;

		float footer = drawButtons(null, left, 0, width);
		float scale = 1;
		while (scale > SMALLEST && top + drawTip(null, left, 0, width, scale) > bottom - footer)
			scale -= 0.05f;
		drawTip(canvas, left, top, width, scale);
		drawButtons(canvas, left, bottom - footer, width);
	}

	/** Draws it, or with no canvas only measures it. Returns its height. */
	private float drawTip(Canvas canvas, int left, float top, int width, float scale) {
		float y = top;
		y += drawText(canvas, _content.area, left, y, width, AREA_SIZE * scale, HEADING, false);
		y += 10 * _unit;
		if (canvas != null) {
			_paint.setColor(BORDER);
			canvas.drawRect(left, y, left + width, y + 2 * _unit, _paint);
		}
		y += 22 * _unit;
		if (_content.position != null)
			y += drawText(canvas, _content.position, left, y, width, AREA_SIZE * scale, HEADING, false) + 4 * _unit;
		if (_content.title != null)
			y += drawText(canvas, _content.title, left, y, width, TITLE_SIZE * scale, TEXT, true) + 16 * _unit;
		for (int i = 0; i < _content.texts.size(); i++) {
			if (_content.headings.get(i) != null)
				y += drawText(canvas, _content.headings.get(i), left, y, width, TEXT_SIZE * scale, HEADING, true) + 4 * _unit;
			y += drawText(canvas, _content.texts.get(i), left, y, width, TEXT_SIZE * scale, TEXT, false) + 22 * _unit;
		}
		return y - top;
	}

	private float drawButtons(Canvas canvas, int left, float top, int width) {
		float y = top;
		int pad = Math.round(14 * _unit);
		for (String button : _content.buttons) {
			y += 12 * _unit;
			float height = drawText(null, button, left, y, width - 2 * pad, AREA_SIZE, TEXT, true) + 2 * pad;
			if (canvas != null) {
				_paint.setColor(TAB);
				canvas.drawRoundRect(left, y, left + width, y + height, 8 * _unit, 8 * _unit, _paint);
				drawText(canvas, button, left + pad, y + pad, width - 2 * pad, AREA_SIZE, TEXT, true);
			}
			y += height;
		}
		return y - top;
	}

	@SuppressWarnings("deprecation")
	private float drawText(Canvas canvas, String text, float x, float y, int width, float size, int color, boolean bold) {
		TextPaint paint = new TextPaint(Paint.ANTI_ALIAS_FLAG);
		paint.setColor(color);
		paint.setTextSize(size * _unit);
		paint.setTypeface(Typeface.create(Typeface.SANS_SERIF, bold ? Typeface.BOLD : Typeface.NORMAL));
		StaticLayout layout = new StaticLayout(text, paint, width, Layout.Alignment.ALIGN_NORMAL, 1.1f, 0, false);
		if (canvas != null) {
			canvas.save();
			canvas.translate(x, y);
			layout.draw(canvas);
			canvas.restore();
		}
		return layout.getHeight();
	}
}
