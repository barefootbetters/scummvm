package org.scummvm.scummvm;

import android.util.Log;

import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.net.Socket;
import java.net.URLDecoder;
import java.security.SecureRandom;
import java.util.ArrayList;
import java.util.Enumeration;
import java.util.List;
import java.util.Locale;
import java.util.Map;
import java.util.zip.ZipEntry;
import java.util.zip.ZipFile;

/**
 * Receives game files over the local network into a folder, for TVs that have
 * no system folder picker.
 *
 * It serves one upload page (see LocalWebServer for its address). The page
 * sends each file with a PUT to &lt;code&gt;/file?path=&lt;relative path&gt;. A .zip
 * sent on its own is unpacked into a folder named after it: into a hidden
 * folder first, which takes the final name only once everything is out, so a
 * failed unpack leaves nothing half-made behind. The server runs only while
 * the receive dialog is open.
 */
class GameReceiver extends LocalWebServer {
	interface Listener {
		/**
		 * Called on the server's threads when a file starts, finishes or
		 * fails. problem says why the last file failed, or is null.
		 */
		void onProgress(String currentFile, int filesDone, long bytesDone, String problem);
	}

	private static final int MAX_PATH_DEPTH = 16;
	/** A .zip needs room for itself and for the files it unpacks to */
	private static final double ZIP_SPACE_FACTOR = 2.2;
	/** Folders a .zip unpacks into before they take their final name */
	private static final String UNPACK_PREFIX = ".unpacking-";

	private final File _root;
	private final Listener _listener;
	private final SecureRandom _random = new SecureRandom();

	// Guarded by this
	private int _filesDone;
	private long _bytesDone;
	private String _problem;
	private final List<String> _busy = new ArrayList<>();

	GameReceiver(File root, Listener listener) {
		_root = root;
		_listener = listener;
	}

	@Override
	void start() throws IOException {
		removeUnpackLeftovers();
		super.start();
	}

	@Override
	protected void serve(Socket socket, InputStream in, OutputStream out, String method, String path,
			String query, Map<String, String> headers) throws IOException {
		if (path.isEmpty() || path.equals("/")) {
			if (method.equals("GET")) {
				respond(out, 200, "text/html; charset=utf-8", uploadPage());
			} else {
				respond(out, 405, "text/plain", "Method not allowed");
			}
			return;
		}
		if (path.equals("/file") && method.equals("PUT")) {
			receiveFile(socket, in, out, headers, query);
			return;
		}
		respond(out, 404, "text/plain", "Not found");
	}

	/** The name of a file still being received or unpacked, or null when there's none */
	synchronized String busyWith() {
		return _busy.isEmpty() ? null : _busy.get(0);
	}

	// region HTTP

	/** How a request for a file ended */
	private static final class Outcome {
		final int status;
		/** What went wrong, for the sender and the TV, or null */
		final String problem;
		/** Bytes of the request body that weren't read */
		final long unread;

		Outcome(int status, String problem, long unread) {
			this.status = status;
			this.problem = problem;
			this.unread = unread;
		}

		static Outcome ok() {
			return new Outcome(200, null, 0);
		}

		static Outcome fail(int status, long unread, String problem) {
			return new Outcome(status, problem, unread);
		}
	}

	private void receiveFile(Socket socket, InputStream in, OutputStream out, Map<String, String> headers, String query) throws IOException {
		long length;
		try {
			length = Long.parseLong(headers.get("content-length"));
		} catch (Exception e) {
			respond(out, 411, "text/plain", "Length required");
			return;
		}
		boolean expectContinue = "100-continue".equalsIgnoreCase(headers.get("expect"));
		// A sender that waits for "100 Continue" sends no body if it's refused first
		long body = expectContinue ? 0 : length;
		if (length < 0) {
			respond(out, 400, "text/plain", "Bad length");
			return;
		}
		String rawPath = queryParam(query, "path");
		List<String> segments = rawPath == null ? null : safeSegments(rawPath);
		if (segments == null) {
			reply(socket, in, out, body, 400, "Bad file name");
			return;
		}

		String displayName = join(segments);
		started(displayName);
		Outcome outcome;
		try {
			outcome = receive(in, out, segments, displayName, length, expectContinue);
		} catch (IOException e) {
			ended(displayName, false, 0, displayName + " was cut short. Send it again.");
			throw e;
		}
		ended(displayName, outcome.status == 200, length, outcome.problem);
		reply(socket, in, out, outcome.unread, outcome.status, outcome.status == 200 ? "OK" : outcome.problem);
	}

	/**
	 * Saves the request body as the file at segments, and unpacks it if it's a
	 * .zip sent on its own. Throws only when the connection fails.
	 */
	private Outcome receive(InputStream in, OutputStream out, List<String> segments, String displayName,
			long length, boolean expectContinue) throws IOException {
		boolean isZip = segments.size() == 1 && displayName.toLowerCase(Locale.ROOT).endsWith(".zip");
		long needed = isZip ? (long) Math.ceil(length * ZIP_SPACE_FACTOR) : length;
		long free = _root.getUsableSpace();
		if (free < needed) {
			return Outcome.fail(507, expectContinue ? 0 : length, notEnoughSpace(displayName, needed, free));
		}
		if (expectContinue) {
			out.write("HTTP/1.1 100 Continue\r\n\r\n".getBytes("US-ASCII"));
			out.flush();
		}

		File dest = resolve(segments);
		File parent = dest.getParentFile();
		if (parent != null && !parent.isDirectory() && !parent.mkdirs()) {
			return Outcome.fail(500, length, "The TV couldn't make the folder for " + displayName + ".");
		}
		File part = new File(dest.getPath() + ".part");
		OutputStream fileOut;
		try {
			fileOut = new FileOutputStream(part);
		} catch (IOException e) {
			Log.w(ScummVM.LOG_TAG, "GameReceiver: can't create " + part, e);
			return Outcome.fail(500, length, "The TV couldn't save " + displayName + ".");
		}
		long copied = 0;
		IOException writeError = null;
		boolean ok = false;
		try {
			byte[] buf = new byte[64 * 1024];
			while (copied < length) {
				int n = in.read(buf, 0, (int) Math.min(buf.length, length - copied));
				if (n < 0) {
					break;
				}
				copied += n;
				try {
					fileOut.write(buf, 0, n);
				} catch (IOException e) {
					writeError = e;
					break;
				}
			}
			ok = writeError == null && copied == length;
		} finally {
			closeQuietly(fileOut);
			if (!ok) {
				//noinspection ResultOfMethodCallIgnored
				part.delete();
				removeEmptyFolders(parent);
			}
		}
		if (writeError != null) {
			Log.w(ScummVM.LOG_TAG, "GameReceiver: can't write " + part, writeError);
			return Outcome.fail(isNoSpace(writeError) ? 507 : 500, length - copied, isNoSpace(writeError)
				? notEnoughSpace(displayName, needed, _root.getUsableSpace())
				: "The TV couldn't save " + displayName + ".");
		}
		if (!ok) {
			throw new IOException(displayName + " was cut short");
		}
		//noinspection ResultOfMethodCallIgnored
		dest.delete();
		if (!part.renameTo(dest)) {
			//noinspection ResultOfMethodCallIgnored
			part.delete();
			return Outcome.fail(500, 0, "The TV couldn't save " + displayName + ".");
		}

		// A .zip sent on its own becomes a folder
		return isZip ? unpack(dest, displayName) : Outcome.ok();
	}

	/** Notes that a file started arriving */
	private synchronized void started(String name) {
		_busy.add(name);
		_problem = null;
		notifyListener();
	}

	/** Notes that a file arrived, or why it didn't */
	private synchronized void ended(String name, boolean ok, long bytes, String problem) {
		_busy.remove(name);
		if (ok) {
			_filesDone++;
			_bytesDone += bytes;
		} else {
			_problem = problem;
		}
		notifyListener();
	}

	private synchronized void notifyListener() {
		if (_listener != null) {
			_listener.onProgress(_busy.isEmpty() ? null : _busy.get(0), _filesDone, _bytesDone, _problem);
		}
	}

	private static String notEnoughSpace(String name, long needed, long free) {
		return String.format(Locale.ROOT, "There isn't enough space on the TV for %s: it needs about %d MB, and %d MB is free.",
			name, (needed + 1048575) / 1048576, free / 1048576);
	}

	private static boolean isNoSpace(IOException e) {
		String message = String.valueOf(e.getMessage());
		return message.contains("ENOSPC") || message.contains("No space left");
	}

	/**
	 * Responds, then reads and drops what's left of the request body, so the
	 * sender sees the response instead of a connection reset.
	 */
	private void reply(Socket socket, InputStream in, OutputStream out, long unread, int status, String body) throws IOException {
		respond(out, status, "text/plain; charset=utf-8", body);
		if (unread <= 0) {
			return;
		}
		socket.shutdownOutput();
		byte[] buf = new byte[64 * 1024];
		try {
			while (unread > 0 && isRunning()) {
				int n = in.read(buf, 0, (int) Math.min(buf.length, unread));
				if (n < 0) {
					break;
				}
				unread -= n;
			}
		} catch (IOException ignored) {
		}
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
	 * Splits a name inside a .zip into a path, as safeSegments does, after
	 * turning backslashes into slashes: Windows PowerShell 5.1's
	 * Compress-Archive writes "Game\FILE". Returns an empty list for the
	 * zip's own top ("/" or "./"), or null if the name isn't safe.
	 */
	private static List<String> zipSegments(String name) {
		StringBuilder sb = new StringBuilder();
		for (String s : name.replace('\\', '/').split("/")) {
			if (s.isEmpty() || s.equals(".")) {
				continue;
			}
			if (sb.length() > 0) {
				sb.append('/');
			}
			sb.append(s);
		}
		return sb.length() == 0 ? new ArrayList<String>() : safeSegments(sb.toString());
	}

	/** True for what a Mac adds to a .zip it makes: __MACOSX/, ._ files and .DS_Store */
	private static boolean isMacJunk(List<String> segments) {
		String last = segments.get(segments.size() - 1);
		return segments.get(0).equals("__MACOSX") || last.startsWith("._") || last.equals(".DS_Store");
	}

	/** What a .zip holds, and where each entry goes */
	private static final class ZipPlan {
		final List<ZipEntry> entries = new ArrayList<>();
		final List<List<String>> paths = new ArrayList<>();
		final List<Boolean> isDir = new ArrayList<>();
		/** Names that aren't safe to unpack */
		final List<String> rejected = new ArrayList<>();
		/** Leading names dropped from every path: 1 when everything sits in one top folder */
		int skip;
		int files;
		long bytes;
	}

	/**
	 * Reads the .zip's list of entries. If everything in it sits in one top
	 * folder, that folder's contents are to go straight into the destination,
	 * so the game doesn't end up a level deeper than the folder the player
	 * picks.
	 */
	private static ZipPlan planUnzip(ZipFile zip) {
		ZipPlan plan = new ZipPlan();
		String commonTop = null;
		boolean oneTop = true;
		Enumeration<? extends ZipEntry> en = zip.entries();
		while (en.hasMoreElements()) {
			ZipEntry e = en.nextElement();
			String name = e.getName().replace('\\', '/');
			List<String> segs = zipSegments(name);
			if (segs == null) {
				plan.rejected.add(e.getName());
				continue;
			}
			if (segs.isEmpty() || isMacJunk(segs)) {
				continue;
			}
			boolean dir = name.endsWith("/");
			if (segs.size() < 2 && !dir) {
				oneTop = false;
			} else if (commonTop == null) {
				commonTop = segs.get(0);
			} else if (!commonTop.equals(segs.get(0))) {
				oneTop = false;
			}
			plan.entries.add(e);
			plan.paths.add(segs);
			plan.isDir.add(dir);
			if (!dir) {
				plan.files++;
				plan.bytes += Math.max(e.getSize(), 0);
			}
		}
		plan.skip = (oneTop && commonTop != null) ? 1 : 0;
		return plan;
	}

	/**
	 * Unpacks a .zip that arrived into a folder named after it, and removes
	 * the .zip. The files go into a hidden folder first, which takes the
	 * final name (or is merged into a folder of that name already there)
	 * only once everything is out; if anything fails, it and the .zip are
	 * removed. A .zip holding names that aren't safe is kept, not unpacked.
	 */
	private Outcome unpack(File zipFile, String displayName) {
		String folder = displayName.substring(0, displayName.length() - 4);
		if (folder.isEmpty() || folder.equals(".") || folder.equals("..") || folder.startsWith(UNPACK_PREFIX)) {
			folder = "game";
		}
		File temp = new File(_root, UNPACK_PREFIX + Long.toHexString(_random.nextLong() & Long.MAX_VALUE));
		boolean keepZip = false;
		ZipFile zip = null;
		try {
			ZipPlan plan;
			try {
				zip = new ZipFile(zipFile);
				plan = planUnzip(zip);
			} catch (IOException | RuntimeException e) {
				Log.w(ScummVM.LOG_TAG, "GameReceiver: can't read " + displayName, e);
				return Outcome.fail(422, 0, "The TV can't read " + displayName + ". Is it a .zip?");
			}
			if (!plan.rejected.isEmpty()) {
				keepZip = true;
				Log.w(ScummVM.LOG_TAG, "GameReceiver: " + displayName + " has unsafe names, such as " + plan.rejected.get(0));
				return Outcome.fail(422, 0, displayName + " has names the TV can't use, such as \""
					+ plan.rejected.get(0) + "\", so it wasn't unpacked. It's on the TV as " + displayName + ".");
			}
			if (plan.files == 0) {
				return Outcome.fail(422, 0, "There are no files in " + displayName + ".");
			}
			long free = _root.getUsableSpace();
			if (free < plan.bytes) {
				return Outcome.fail(507, 0, notEnoughSpace(displayName, plan.bytes, free));
			}
			extract(zip, plan, temp);
			moveInto(temp, new File(_root, folder));
			return Outcome.ok();
		} catch (IOException | RuntimeException e) {
			Log.w(ScummVM.LOG_TAG, "GameReceiver: can't unpack " + displayName, e);
			if (e instanceof IOException && isNoSpace((IOException) e)) {
				return Outcome.fail(507, 0, "There isn't enough space on the TV to unpack " + displayName + ".");
			}
			return Outcome.fail(422, 0, displayName + " couldn't be unpacked.");
		} finally {
			closeQuietly(zip);
			deleteTree(temp);
			if (!keepZip) {
				//noinspection ResultOfMethodCallIgnored
				zipFile.delete();
			}
		}
	}

	private void extract(ZipFile zip, ZipPlan plan, File destDir) throws IOException {
		if (!destDir.mkdirs()) {
			throw new IOException("Can't create " + destDir);
		}
		byte[] buf = new byte[64 * 1024];
		for (int i = 0; i < plan.entries.size(); i++) {
			List<String> segs = plan.paths.get(i);
			if (segs.size() <= plan.skip) {
				continue;
			}
			File f = destDir;
			for (String s : segs.subList(plan.skip, segs.size())) {
				f = new File(f, s);
			}
			if (plan.isDir.get(i)) {
				if (!f.isDirectory() && !f.mkdirs()) {
					throw new IOException("Can't create " + f);
				}
				continue;
			}
			File parent = f.getParentFile();
			if (parent != null && !parent.isDirectory() && !parent.mkdirs()) {
				throw new IOException("Can't create " + parent);
			}
			InputStream zin = zip.getInputStream(plan.entries.get(i));
			try {
				OutputStream fout = new FileOutputStream(f);
				try {
					int n;
					while ((n = zin.read(buf)) > 0) {
						if (!isRunning()) {
							throw new IOException("Stopped");
						}
						fout.write(buf, 0, n);
					}
				} finally {
					fout.close();
				}
			} finally {
				zin.close();
			}
		}
	}

	/** Moves from to the name to, or, if a folder to is there, moves what's in from into it, replacing files of the same name */
	private static void moveInto(File from, File to) throws IOException {
		if (!to.exists()) {
			if (!from.renameTo(to)) {
				throw new IOException("Can't rename " + from + " to " + to);
			}
			return;
		}
		if (!to.isDirectory()) {
			throw new IOException(to + " is a file");
		}
		File[] children = from.listFiles();
		if (children == null) {
			throw new IOException("Can't list " + from);
		}
		for (File c : children) {
			File target = new File(to, c.getName());
			if (c.isDirectory() && target.isDirectory()) {
				moveInto(c, target);
				continue;
			}
			if (target.exists()) {
				deleteTree(target);
			}
			if (!c.renameTo(target)) {
				throw new IOException("Can't rename " + c + " to " + target);
			}
		}
	}

	/** Removes the folders of unpacks that a crash or a closed app left behind */
	private void removeUnpackLeftovers() {
		File[] children = _root.listFiles();
		if (children == null) {
			return;
		}
		for (File c : children) {
			if (c.getName().startsWith(UNPACK_PREFIX)) {
				deleteTree(c);
			}
		}
	}

	/** Removes dir and the folders above it, up to the receive folder, while they're empty */
	private void removeEmptyFolders(File dir) {
		for (File d = dir; d != null && !d.equals(_root); d = d.getParentFile()) {
			if (!d.delete()) {
				break;
			}
		}
	}

	private static void deleteTree(File f) {
		File[] children = f.isDirectory() ? f.listFiles() : null;
		if (children != null) {
			for (File c : children) {
				deleteTree(c);
			}
		}
		//noinspection ResultOfMethodCallIgnored
		f.delete();
	}

	// Separate for each type: ZipFile is Closeable only from API 19

	private static void closeQuietly(OutputStream c) {
		try {
			c.close();
		} catch (IOException ignored) {
		}
	}

	private static void closeQuietly(ZipFile c) {
		if (c == null) {
			return;
		}
		try {
			c.close();
		} catch (IOException ignored) {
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
