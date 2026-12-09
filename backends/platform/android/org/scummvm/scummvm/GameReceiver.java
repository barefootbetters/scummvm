package org.scummvm.scummvm;

import android.util.Log;

import java.io.BufferedInputStream;
import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.net.Inet4Address;
import java.net.InetAddress;
import java.net.InetSocketAddress;
import java.net.NetworkInterface;
import java.net.ServerSocket;
import java.net.Socket;
import java.net.URLDecoder;
import java.security.SecureRandom;
import java.util.ArrayList;
import java.util.Collections;
import java.util.HashMap;
import java.util.List;
import java.util.Locale;
import java.util.Map;
import java.util.zip.ZipEntry;
import java.util.zip.ZipInputStream;

/**
 * A small web server for the local network that receives game files into a
 * folder, for TVs that have no system folder picker.
 *
 * It serves one upload page at http://&lt;address&gt;:&lt;port&gt;/&lt;code&gt;, where the
 * code is a random number shown only on the TV, so other devices on the
 * network can't send files without it. The page sends each file with a PUT to
 * &lt;code&gt;/file?path=&lt;relative path&gt;. A .zip sent on its own is unpacked into a
 * folder named after it. The server runs only while the receive dialog is open.
 */
class GameReceiver {
	interface Listener {
		/** Called on the server's threads when a file starts or finishes */
		void onProgress(String currentFile, int filesDone, long bytesDone);
	}

	private static final int PREFERRED_PORT = 8080;
	private static final int MAX_HEADER_BYTES = 16 * 1024;
	private static final int MAX_PATH_DEPTH = 16;

	private final File _root;
	private final String _code;
	private final Listener _listener;
	private ServerSocket _server;
	private volatile boolean _running;

	private int _filesDone;
	private long _bytesDone;

	GameReceiver(File root, Listener listener) {
		_root = root;
		_listener = listener;
		_code = String.format(Locale.ROOT, "%04d", new SecureRandom().nextInt(10000));
	}

	void start() throws IOException {
		_server = new ServerSocket();
		_server.setReuseAddress(true);
		try {
			_server.bind(new InetSocketAddress(PREFERRED_PORT));
		} catch (IOException e) {
			_server.close();
			_server = new ServerSocket();
			_server.bind(new InetSocketAddress(0));
		}
		_running = true;

		Thread acceptThread = new Thread(new Runnable() {
			public void run() {
				acceptLoop();
			}
		}, "GameReceiver");
		acceptThread.setDaemon(true);
		acceptThread.start();
	}

	void stop() {
		_running = false;
		try {
			if (_server != null) {
				_server.close();
			}
		} catch (IOException ignored) {
		}
	}

	/** The address to open on the other device, or null when the TV has no network address */
	String getUrl() {
		String host = findLocalAddress();
		if (host == null || _server == null) {
			return null;
		}
		return "http://" + host + ":" + _server.getLocalPort() + "/" + _code;
	}

	private static String findLocalAddress() {
		String fallback = null;
		try {
			for (NetworkInterface ni : Collections.list(NetworkInterface.getNetworkInterfaces())) {
				if (!ni.isUp() || ni.isLoopback() || ni.isVirtual()) {
					continue;
				}
				for (InetAddress addr : Collections.list(ni.getInetAddresses())) {
					if (!(addr instanceof Inet4Address) || addr.isLoopbackAddress()) {
						continue;
					}
					if (addr.isSiteLocalAddress()) {
						return addr.getHostAddress();
					}
					if (fallback == null) {
						fallback = addr.getHostAddress();
					}
				}
			}
		} catch (Exception e) {
			Log.w(ScummVM.LOG_TAG, "GameReceiver: can't list network interfaces", e);
		}
		return fallback;
	}

	private void acceptLoop() {
		while (_running) {
			final Socket socket;
			try {
				socket = _server.accept();
			} catch (IOException e) {
				break;
			}
			Thread t = new Thread(new Runnable() {
				public void run() {
					try {
						handle(socket);
					} catch (Exception e) {
						Log.w(ScummVM.LOG_TAG, "GameReceiver: request failed", e);
					} finally {
						try {
							socket.close();
						} catch (IOException ignored) {
						}
					}
				}
			}, "GameReceiver-request");
			t.setDaemon(true);
			t.start();
		}
	}

	// region HTTP

	private void handle(Socket socket) throws IOException {
		socket.setSoTimeout(60 * 1000);
		InputStream in = new BufferedInputStream(socket.getInputStream());
		OutputStream out = socket.getOutputStream();

		String requestLine = readLine(in);
		if (requestLine == null) {
			return;
		}
		String[] parts = requestLine.split(" ");
		if (parts.length < 2) {
			respond(out, 400, "text/plain", "Bad request");
			return;
		}
		String method = parts[0];
		String target = parts[1];

		Map<String, String> headers = new HashMap<>();
		int headerBytes = requestLine.length();
		String line;
		while ((line = readLine(in)) != null && !line.isEmpty()) {
			headerBytes += line.length();
			if (headerBytes > MAX_HEADER_BYTES) {
				respond(out, 431, "text/plain", "Headers too large");
				return;
			}
			int colon = line.indexOf(':');
			if (colon > 0) {
				headers.put(line.substring(0, colon).trim().toLowerCase(Locale.ROOT), line.substring(colon + 1).trim());
			}
		}

		String query = null;
		int q = target.indexOf('?');
		if (q >= 0) {
			query = target.substring(q + 1);
			target = target.substring(0, q);
		}

		String base = "/" + _code;
		if (target.equals(base) || target.equals(base + "/")) {
			if (method.equals("GET")) {
				respond(out, 200, "text/html; charset=utf-8", uploadPage());
			} else {
				respond(out, 405, "text/plain", "Method not allowed");
			}
			return;
		}
		if (target.equals(base + "/file") && method.equals("PUT")) {
			receiveFile(in, out, headers, query);
			return;
		}
		respond(out, 404, "text/plain", "Not found");
	}

	private void receiveFile(InputStream in, OutputStream out, Map<String, String> headers, String query) throws IOException {
		String rawPath = queryParam(query, "path");
		List<String> segments = rawPath == null ? null : safeSegments(rawPath);
		if (segments == null) {
			respond(out, 400, "text/plain", "Bad file name");
			return;
		}

		String lengthHeader = headers.get("content-length");
		long length;
		try {
			length = Long.parseLong(lengthHeader);
		} catch (Exception e) {
			respond(out, 411, "text/plain", "Length required");
			return;
		}
		if (length < 0) {
			respond(out, 400, "text/plain", "Bad length");
			return;
		}
		if (_root.getUsableSpace() < length) {
			respond(out, 507, "text/plain", "Not enough space on the TV");
			return;
		}
		if ("100-continue".equalsIgnoreCase(headers.get("expect"))) {
			out.write("HTTP/1.1 100 Continue\r\n\r\n".getBytes("US-ASCII"));
			out.flush();
		}

		String displayName = join(segments);
		reportProgress(displayName, false, 0);

		File dest = resolve(segments);
		File parent = dest.getParentFile();
		if (parent != null && !parent.isDirectory() && !parent.mkdirs()) {
			respond(out, 500, "text/plain", "Can't create the folder");
			return;
		}
		File part = new File(dest.getPath() + ".part");
		long copied = 0;
		boolean ok = false;
		OutputStream fileOut = new FileOutputStream(part);
		try {
			byte[] buf = new byte[64 * 1024];
			while (copied < length) {
				int n = in.read(buf, 0, (int) Math.min(buf.length, length - copied));
				if (n < 0) {
					break;
				}
				fileOut.write(buf, 0, n);
				copied += n;
			}
			ok = copied == length;
		} finally {
			fileOut.close();
			if (!ok) {
				//noinspection ResultOfMethodCallIgnored
				part.delete();
			}
		}
		if (!ok) {
			Log.w(ScummVM.LOG_TAG, "GameReceiver: " + displayName + " was cut short");
			return;
		}
		//noinspection ResultOfMethodCallIgnored
		dest.delete();
		if (!part.renameTo(dest)) {
			//noinspection ResultOfMethodCallIgnored
			part.delete();
			respond(out, 500, "text/plain", "Can't save the file");
			return;
		}

		// A .zip sent on its own becomes a folder
		if (segments.size() == 1 && displayName.toLowerCase(Locale.ROOT).endsWith(".zip")) {
			String folder = displayName.substring(0, displayName.length() - 4);
			try {
				unzip(dest, new File(_root, folder.isEmpty() ? "game" : folder));
				//noinspection ResultOfMethodCallIgnored
				dest.delete();
			} catch (IOException e) {
				Log.w(ScummVM.LOG_TAG, "GameReceiver: can't unpack " + displayName, e);
				respond(out, 422, "text/plain", "The .zip couldn't be unpacked");
				return;
			}
		}

		reportProgress(null, true, length);
		respond(out, 200, "text/plain", "OK");
	}

	private synchronized void reportProgress(String currentFile, boolean finished, long bytes) {
		if (finished) {
			_filesDone++;
			_bytesDone += bytes;
		}
		if (_listener != null) {
			_listener.onProgress(currentFile, _filesDone, _bytesDone);
		}
	}

	private static void respond(OutputStream out, int status, String type, String body) throws IOException {
		byte[] bytes = body.getBytes("UTF-8");
		String head = "HTTP/1.1 " + status + " " + reason(status) + "\r\n"
			+ "Content-Type: " + type + "\r\n"
			+ "Content-Length: " + bytes.length + "\r\n"
			+ "Cache-Control: no-store\r\n"
			+ "Connection: close\r\n\r\n";
		out.write(head.getBytes("US-ASCII"));
		out.write(bytes);
		out.flush();
	}

	private static String reason(int status) {
		switch (status) {
		case 200: return "OK";
		case 400: return "Bad Request";
		case 404: return "Not Found";
		case 405: return "Method Not Allowed";
		case 411: return "Length Required";
		case 422: return "Unprocessable Entity";
		case 431: return "Request Header Fields Too Large";
		case 507: return "Insufficient Storage";
		default: return "Error";
		}
	}

	/** Reads one CRLF-terminated ASCII line, or null at the end of the stream */
	private static String readLine(InputStream in) throws IOException {
		StringBuilder sb = new StringBuilder();
		int c;
		while ((c = in.read()) >= 0) {
			if (c == '\n') {
				int len = sb.length();
				if (len > 0 && sb.charAt(len - 1) == '\r') {
					sb.setLength(len - 1);
				}
				return sb.toString();
			}
			if (sb.length() >= MAX_HEADER_BYTES) {
				throw new IOException("Line too long");
			}
			sb.append((char) c);
		}
		return sb.length() > 0 ? sb.toString() : null;
	}

	private static String queryParam(String query, String name) {
		if (query == null) {
			return null;
		}
		for (String pair : query.split("&")) {
			int eq = pair.indexOf('=');
			if (eq > 0 && pair.substring(0, eq).equals(name)) {
				try {
					return URLDecoder.decode(pair.substring(eq + 1), "UTF-8");
				} catch (Exception e) {
					return null;
				}
			}
		}
		return null;
	}

	// endregion

	// region Paths

	/** Splits a relative path into names that can't leave the receive folder, or null if it isn't safe */
	private static List<String> safeSegments(String path) {
		List<String> segments = new ArrayList<>();
		for (String s : path.split("/")) {
			if (s.isEmpty()) {
				continue;
			}
			if (s.equals(".") || s.equals("..") || s.indexOf('\\') >= 0 || s.length() > 255) {
				return null;
			}
			for (int i = 0; i < s.length(); i++) {
				if (s.charAt(i) < 0x20) {
					return null;
				}
			}
			segments.add(s);
		}
		if (segments.isEmpty() || segments.size() > MAX_PATH_DEPTH) {
			return null;
		}
		return segments;
	}

	private File resolve(List<String> segments) {
		File f = _root;
		for (String s : segments) {
			f = new File(f, s);
		}
		return f;
	}

	private static String join(List<String> segments) {
		StringBuilder sb = new StringBuilder();
		for (String s : segments) {
			if (sb.length() > 0) {
				sb.append('/');
			}
			sb.append(s);
		}
		return sb.toString();
	}

	/**
	 * Unpacks a .zip into a folder. If everything in it sits in one top
	 * folder, that folder's contents go straight into the destination, so
	 * the game doesn't end up a level deeper than the folder the player picks.
	 */
	private static void unzip(File zip, File destDir) throws IOException {
		String commonTop = null;
		boolean oneTop = true;
		ZipInputStream zin = new ZipInputStream(new java.io.FileInputStream(zip));
		try {
			ZipEntry e;
			while ((e = zin.getNextEntry()) != null) {
				List<String> segs = safeSegments(e.getName());
				if (segs == null) {
					continue;
				}
				if (segs.size() < 2 && !e.isDirectory()) {
					oneTop = false;
				} else if (commonTop == null) {
					commonTop = segs.get(0);
				} else if (!commonTop.equals(segs.get(0))) {
					oneTop = false;
				}
			}
		} finally {
			zin.close();
		}
		int skip = (oneTop && commonTop != null) ? 1 : 0;

		zin = new ZipInputStream(new java.io.FileInputStream(zip));
		try {
			byte[] buf = new byte[64 * 1024];
			ZipEntry e;
			while ((e = zin.getNextEntry()) != null) {
				List<String> segs = safeSegments(e.getName());
				if (segs == null || segs.size() <= skip) {
					continue;
				}
				File f = destDir;
				for (String s : segs.subList(skip, segs.size())) {
					f = new File(f, s);
				}
				if (e.isDirectory()) {
					//noinspection ResultOfMethodCallIgnored
					f.mkdirs();
					continue;
				}
				File parent = f.getParentFile();
				if (parent != null && !parent.isDirectory() && !parent.mkdirs()) {
					throw new IOException("Can't create " + parent);
				}
				OutputStream fout = new FileOutputStream(f);
				try {
					int n;
					while ((n = zin.read(buf)) > 0) {
						fout.write(buf, 0, n);
					}
				} finally {
					fout.close();
				}
			}
		} finally {
			zin.close();
		}
	}

	// endregion

	// region Upload page

	private static String uploadPage() {
		return "<!DOCTYPE html>\n"
			+ "<html lang=\"en\"><head><meta charset=\"utf-8\">\n"
			+ "<meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">\n"
			+ "<title>Send games to your TV</title>\n"
			+ "<style>\n"
			+ "body{font-family:system-ui,sans-serif;max-width:36rem;margin:2rem auto;padding:0 1rem;line-height:1.5;color:#222}\n"
			+ "h1{font-size:1.5rem}\n"
			+ "label.button{display:inline-block;margin:.25rem .5rem .25rem 0;padding:.6rem 1rem;border-radius:.4rem;background:#4b2a8a;color:#fff;cursor:pointer}\n"
			+ "label.button input{display:none}\n"
			+ "input[type=text]{font:inherit;padding:.3rem;width:14rem}\n"
			+ "#status{margin-top:1rem;font-weight:600}\n"
			+ "#log{font-size:.9rem;color:#555;white-space:pre-wrap}\n"
			+ ".hidden{display:none}\n"
			+ "</style></head><body>\n"
			+ "<h1>Send games to your TV</h1>\n"
			+ "<p>Send the folder that holds your game's files, or a .zip of that folder.</p>\n"
			+ "<p><label class=\"button hidden\" id=\"folderButton\">Send a folder<input type=\"file\" id=\"folder\" webkitdirectory multiple></label>"
			+ "<label class=\"button\">Send files or a .zip<input type=\"file\" id=\"files\" multiple></label></p>\n"
			+ "<p>Files that aren't in a folder or a .zip go in a folder named <input type=\"text\" id=\"name\" value=\"New game\">.</p>\n"
			+ "<div id=\"status\"></div><div id=\"log\"></div>\n"
			+ "<p>When everything is sent, select <b>Done</b> on the TV, then choose the game's folder.</p>\n"
			+ "<script>\n"
			+ "var base=location.pathname.replace(/\\/$/,'');\n"
			+ "var statusEl=document.getElementById('status'),logEl=document.getElementById('log');\n"
			+ "if('webkitdirectory' in document.createElement('input'))document.getElementById('folderButton').classList.remove('hidden');\n"
			+ "function put(path,file,onprogress){return new Promise(function(ok,fail){\n"
			+ " var x=new XMLHttpRequest();x.open('PUT',base+'/file?path='+encodeURIComponent(path));\n"
			+ " x.upload.onprogress=function(e){if(e.lengthComputable)onprogress(e.loaded,e.total);};\n"
			+ " x.onload=function(){x.status==200?ok():fail(x.responseText||('Error '+x.status));};\n"
			+ " x.onerror=function(){fail('The TV stopped answering. Is the window on the TV still open?');};\n"
			+ " x.send(file);});}\n"
			+ "function mb(n){return (n/1048576).toFixed(1)+' MB';}\n"
			+ "async function send(list){\n"
			+ " var files=Array.prototype.slice.call(list);if(!files.length)return;\n"
			+ " var folder=(document.getElementById('name').value||'New game').replace(/[\\/\\\\]/g,' ').trim()||'New game';\n"
			+ " var total=files.reduce(function(s,f){return s+f.size;},0),done=0;\n"
			+ " logEl.textContent='';\n"
			+ " for(var i=0;i<files.length;i++){var f=files[i];\n"
			+ "  var path=f.webkitRelativePath||(/\\.zip$/i.test(f.name)?f.name:folder+'/'+f.name);\n"
			+ "  try{await put(path,f,function(l){statusEl.textContent='Sending '+(i+1)+' of '+files.length+': '+mb(done+l)+' of '+mb(total);});}\n"
			+ "  catch(e){statusEl.textContent='Stopped: '+path+': '+e;return;}\n"
			+ "  done+=f.size;logEl.textContent+=path+'\\n';}\n"
			+ " statusEl.textContent='Sent '+files.length+(files.length==1?' file':' files')+' ('+mb(total)+'). Select Done on the TV.';}\n"
			+ "document.getElementById('folder').onchange=function(e){send(e.target.files);};\n"
			+ "document.getElementById('files').onchange=function(e){send(e.target.files);};\n"
			+ "</script></body></html>\n";
	}

	// endregion
}
