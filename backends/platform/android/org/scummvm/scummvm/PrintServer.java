package org.scummvm.scummvm;

import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.net.Socket;
import java.util.Locale;
import java.util.Map;

/**
 * Shows one printed page to a phone or computer on the local network, which
 * can print or save it. For TVs, which have no printing of their own.
 */
class PrintServer extends LocalWebServer {
	interface Listener {
		/** Called on one of the server's threads when a device opens the page */
		void onOpened();
	}

	/** Where the picture goes on the sheet of paper, in parts of the paper's size */
	static final class Layout {
		/** The paper's size in inches */
		final double paperWidth, paperHeight;
		final double left, top, width, height;

		Layout(double paperWidth, double paperHeight, double left, double top, double width, double height) {
			this.paperWidth = paperWidth;
			this.paperHeight = paperHeight;
			this.left = left;
			this.top = top;
			this.width = width;
			this.height = height;
		}
	}

	private final byte[] _png;
	private final byte[] _pdf;
	private final Layout _layout;
	private final Listener _listener;

	/** pdf may be null, and then the page doesn't offer it */
	PrintServer(byte[] png, byte[] pdf, Layout layout, Listener listener) {
		_png = png;
		_pdf = pdf;
		_layout = layout;
		_listener = listener;
	}

	@Override
	protected void serve(Socket socket, InputStream in, OutputStream out, String method, String path,
			String query, Map<String, String> headers) throws IOException {
		if (!method.equals("GET")) {
			respond(out, 405, "text/plain", "Method not allowed");
		} else if (path.isEmpty() || path.equals("/")) {
			respond(out, 200, "text/html; charset=utf-8", printPage());
			_listener.onOpened();
		} else if (path.equals("/page.png")) {
			respond(out, 200, "image/png", _png);
		} else if (path.equals("/page.pdf") && _pdf != null) {
			respond(out, 200, "application/pdf", _pdf);
		} else {
			respond(out, 404, "text/plain", "Not found");
		}
	}

	private String printPage() {
		Layout l = _layout;
		String paper = String.format(Locale.ROOT, "%.2fin %.2fin", l.paperWidth, l.paperHeight);
		// A hair shorter than the paper, or some browsers add an empty second sheet
		String printSize = String.format(Locale.ROOT, "width:%.2fin;height:%.2fin", l.paperWidth, l.paperHeight - 0.02);
		String place = String.format(Locale.ROOT, "left:%.3f%%;top:%.3f%%;width:%.3f%%;height:%.3f%%",
			l.left * 100, l.top * 100, l.width * 100, l.height * 100);
		return "<!DOCTYPE html>\n"
			+ "<html lang=\"en\"><head><meta charset=\"utf-8\">\n"
			+ "<meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">\n"
			+ "<title>Page from your TV</title>\n"
			+ "<style>\n"
			+ "@page{size:" + paper + ";margin:0}\n"
			+ "body{font-family:system-ui,sans-serif;max-width:36rem;margin:1.5rem auto;padding:0 1rem;line-height:1.5;color:#222}\n"
			+ "h1{font-size:1.5rem;margin:0 0 .5rem}\n"
			+ ".button{display:inline-block;font:inherit;margin:.25rem .5rem .25rem 0;padding:.6rem 1rem;border:0;border-radius:.4rem;background:#4b2a8a;color:#fff;text-decoration:none;cursor:pointer}\n"
			+ "#paper{position:relative;overflow:hidden;background:#fff;box-shadow:0 0 0 1px #bbb;margin-top:1rem;aspect-ratio:"
			+ String.format(Locale.ROOT, "%.2f/%.2f", l.paperWidth, l.paperHeight) + "}\n"
			+ "#paper img{position:absolute;" + place + "}\n"
			+ "@media print{\n"
			+ " html,body{margin:0;padding:0;max-width:none}\n"
			+ " #controls{display:none}\n"
			+ " #paper{margin:0;box-shadow:none;aspect-ratio:auto;" + printSize + "}\n"
			+ "}\n"
			+ "</style></head><body>\n"
			+ "<div id=\"controls\"><h1>Page from your TV</h1>\n"
			+ "<p><button class=\"button\" onclick=\"window.print()\">Print</button>"
			+ (_pdf != null ? "<a class=\"button\" href=\"" + basePath() + "/page.pdf\" target=\"_blank\">Open as a PDF</a>" : "")
			+ "<a class=\"button\" href=\"" + basePath() + "/page.png\" download=\"page-from-tv.png\">Save the picture</a></p>\n"
			+ "<p>To keep cut-outs the right size, print at 100% or <b>Actual size</b>.</p></div>\n"
			+ "<div id=\"paper\"><img src=\"" + basePath() + "/page.png\" alt=\"The page to print\"></div>\n"
			+ "</body></html>\n";
	}
}
