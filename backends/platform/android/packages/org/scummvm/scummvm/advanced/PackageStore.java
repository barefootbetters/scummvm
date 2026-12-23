// Classics (CL-010): compiled into both builds, from packages/. The Java
// package stays .advanced, which the test build's advanced mode shares.
package org.scummvm.scummvm.advanced;

import android.content.Context;
import android.os.Build;
import android.os.storage.StorageManager;
import android.system.ErrnoException;
import android.system.Os;
import android.system.OsConstants;
import android.util.Log;

import org.json.JSONArray;
import org.json.JSONException;
import org.json.JSONObject;

import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileDescriptor;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.net.HttpURLConnection;
import java.net.URL;
import java.security.MessageDigest;
import java.security.NoSuchAlgorithmException;
import java.text.SimpleDateFormat;
import java.util.ArrayList;
import java.util.Date;
import java.util.HashMap;
import java.util.Iterator;
import java.util.List;
import java.util.Locale;
import java.util.Map;
import java.util.zip.CRC32;
import java.util.zip.ZipEntry;
import java.util.zip.ZipException;
import java.util.zip.ZipInputStream;

/**
 * Downloads, verifies, extracts and tracks test packages.
 *
 * Layout under getFilesDir() (kept across app updates, removed on uninstall):
 * <pre>
 *   packages/.staging/        downloads and extraction in progress; an interrupted
 *                             download stays as &lt;id&gt;-&lt;version&gt;.zip.part (+ .part.json)
 *   packages/&lt;id&gt;/&lt;version&gt;/  an installed package (game data only)
 *   packages/&lt;id&gt;/&lt;version&gt;.files.json  its files' paths, sizes and CRC-32s, for Verify
 *   packages/.covers/icons/   library covers from the manifest, &lt;engineid&gt;-&lt;gameid&gt;.png (Covers)
 *   packages/installed.json   id -&gt; {version, sha256, installed}
 *   packages/pending.json     an operation for ScummVM's config, applied while the ScummVM thread is stopped
 *   packages/store.log        this store's log
 *   packages/debug-free-bytes optional: a byte count that replaces the measured free space (testing)
 *   packages/debug-extract-delay-ms optional: a pause after each extracted file, for power-cut tests
 * </pre>
 *
 * A package is data only: nothing in it is ever loaded or run by the app.
 */
final class PackageStore {
	/** File name endings refused in a package. */
	private static final String[] REFUSED_ENDINGS = { ".so", ".dex", ".jar", ".apk", ".odex", ".oat", ".vdex" };
	private static final long MAX_MANIFEST_BYTES = 1024 * 1024;
	private static final long MAX_EXTRACTED_BYTES = 8L * 1024 * 1024 * 1024;

	static final class RefusedException extends Exception {
		RefusedException(String reason) {
			super(reason);
		}
	}

	/** A download's progress: a line of text, and the bytes done out of the total. */
	abstract static class Progress {
		abstract void onProgress(String message);

		/**
		 * Called as bytes arrive (and once at the start, with what a resume
		 * already has). Throwing CancelledException stops the download as an
		 * interrupted one: its partial file stays, so a retry resumes it.
		 */
		void onBytes(long done, long total) throws CancelledException {
		}
	}

	/** The person cancelled the download. */
	static final class CancelledException extends IOException {
		CancelledException() {
			super("cancelled");
		}
	}

	/** An HTTP answer other than the one asked for; the message names the host only. */
	static final class HttpStatusException extends IOException {
		final int code;

		HttpStatusException(int code, String host) {
			super("HTTP " + code + " from " + host);
			this.code = code;
		}
	}

	final Context _context;
	final File _filesDir;
	final File _root;
	final File _staging;

	PackageStore(Context context) {
		_context = context;
		_filesDir = context.getFilesDir();
		_root = new File(_filesDir, "packages");
		_staging = new File(_root, ".staging");
	}

	File versionDir(String id, String version) {
		return new File(new File(_root, id), version);
	}

	/** A path for logs and diagnostics, relative to the app's files folder. */
	String rel(File f) {
		String base = ScummVMIni.canonical(_filesDir);
		String p = ScummVMIni.canonical(f);
		return p.startsWith(base + File.separator) ? p.substring(base.length() + 1) : p;
	}

	// ---------------------------------------------------------------- log

	/**
	 * Appends a line to store.log and syncs it, so a power cut keeps every
	 * line logged before it (WP-096: an unsynced log lost its last lines and
	 * kept a zero-filled tail).
	 */
	synchronized void log(String message) {
		Log.i(Packages.TAG, message);
		try {
			_root.mkdirs();
			FileOutputStream out = new FileOutputStream(new File(_root, "store.log"), true);
			try {
				String stamp = new SimpleDateFormat("yyyy-MM-dd HH:mm:ss", Locale.US).format(new Date());
				out.write((stamp + "  " + message + "\n").getBytes("UTF-8"));
				out.getFD().sync();
			} finally {
				out.close();
			}
		} catch (IOException ignored) {
		}
	}

	/** The end of store.log, without the zero bytes a power cut can leave in it. */
	String readLogTail(int maxBytes) {
		File f = new File(_root, "store.log");
		if (!f.exists()) {
			return "";
		}
		try {
			byte[] all = readFully(new FileInputStream(f), Long.MAX_VALUE);
			int from = Math.max(0, all.length - maxBytes);
			return new String(all, from, all.length - from, "UTF-8").replace("\u0000", "");
		} catch (IOException e) {
			return "(log unreadable: " + e.getMessage() + ")";
		}
	}

	// ---------------------------------------------------------- installed

	JSONObject readInstalled() {
		return readJson(new File(_root, "installed.json"));
	}

	void writeInstalled(JSONObject installed) throws IOException {
		writeJson(new File(_root, "installed.json"), installed);
	}

	// -------------------------------------------------------------- space

	/** A file whose content (a byte count) replaces the measured free space, for testing the space rule. */
	File freeSpaceOverrideFile() {
		return new File(_root, "debug-free-bytes");
	}

	/** @return the override in bytes, or -1 if none is set. */
	long freeSpaceOverride() {
		File f = freeSpaceOverrideFile();
		if (!f.exists()) {
			return -1;
		}
		try {
			return Long.parseLong(new String(readFully(new FileInputStream(f), 64), "UTF-8").trim());
		} catch (IOException | NumberFormatException e) {
			log("Ignoring " + f.getName() + ": " + e.getMessage());
			return -1;
		}
	}

	/** The longest test delay after each extracted file. */
	static final long MAX_EXTRACT_DELAY_MS = 60_000;

	/**
	 * A file whose content (milliseconds) makes the extract pause after each
	 * file is written and synced, so a person has time to cut the power
	 * mid-extract (WP-096 follow-up 4). Testing only.
	 */
	File extractDelayFile() {
		return new File(_root, "debug-extract-delay-ms");
	}

	/** @return the test delay after each extracted file in ms (at most MAX_EXTRACT_DELAY_MS), or 0 if none is set. */
	long extractDelayMs() {
		File f = extractDelayFile();
		if (!f.exists()) {
			return 0;
		}
		try {
			long ms = Long.parseLong(new String(readFully(new FileInputStream(f), 64), "UTF-8").trim());
			return Math.max(0, Math.min(ms, MAX_EXTRACT_DELAY_MS));
		} catch (IOException | NumberFormatException e) {
			log("Ignoring " + f.getName() + ": " + e.getMessage());
			return 0;
		}
	}

	/** Bytes the app can allocate on the volume holding getFilesDir(), or -1 below API 26 or on error. */
	long allocatableBytes() {
		if (Build.VERSION.SDK_INT < 26) {
			return -1;
		}
		try {
			StorageManager sm = (StorageManager) _context.getSystemService(Context.STORAGE_SERVICE);
			return sm.getAllocatableBytes(sm.getUuidForPath(_filesDir));
		} catch (IOException | RuntimeException e) {
			Log.w(Packages.TAG, "getAllocatableBytes failed: " + e);
			return -1;
		}
	}

	/**
	 * The free space the space rule uses: getAllocatableBytes on API 26+
	 * (it counts cache Android can clear), else getUsableSpace. The debug
	 * override replaces it when set. Logs every figure, tagged with the point.
	 */
	long freeBytes(String point) {
		long usable = _filesDir.getUsableSpace();
		long allocatable = allocatableBytes();
		long override = freeSpaceOverride();
		long measured = allocatable >= 0 ? allocatable : usable;
		log("Space " + point + ": allocatable " + allocatable + ", usable " + usable
			+ (override >= 0 ? ", OVERRIDE " + override + " (" + freeSpaceOverrideFile().getName() + ")" : ""));
		return override >= 0 ? override : measured;
	}

	// ------------------------------------------------------------ network

	/** Fetches a manifest over HTTPS. */
	PackageManifest fetchManifest(String url) throws IOException, JSONException, RefusedException {
		if (!PackageManifest.isHttpsUrl(url)) {
			throw new RefusedException("the manifest URL must be HTTPS");
		}
		HttpURLConnection c = open(url);
		try {
			byte[] body = readFully(c.getInputStream(), MAX_MANIFEST_BYTES);
			PackageManifest m = PackageManifest.parse(new String(body, "UTF-8"));
			log("Manifest loaded from " + new URL(url).getHost() + ": " + m.entries.size() + " package(s)"
				+ (m.problems.isEmpty() ? "" : ", skipped " + m.problems));
			return m;
		} finally {
			c.disconnect();
		}
	}

	/** Fetches a small file over HTTPS (a cover), refusing one larger than max bytes. */
	byte[] fetchSmall(String url, long max) throws IOException, RefusedException {
		if (!PackageManifest.isHttpsUrl(url)) {
			throw new RefusedException("the URL must be HTTPS");
		}
		HttpURLConnection c = open(url);
		try {
			return readFully(c.getInputStream(), max);
		} finally {
			c.disconnect();
		}
	}

	private HttpURLConnection open(String url) throws IOException, RefusedException {
		HttpURLConnection c = open(url, 0, null);
		int code = c.getResponseCode();
		if (code != HttpURLConnection.HTTP_OK) {
			c.disconnect();
			throw new HttpStatusException(code, c.getURL().getHost());
		}
		return c;
	}

	/**
	 * Opens a connection, following redirects. With rangeFrom &gt; 0 it sends
	 * Range: bytes=rangeFrom- and, if given, If-Range. 200 is returned, and for
	 * a range request 206 and 416 too; the caller decides. Anything else is an
	 * IOException.
	 */
	private HttpURLConnection open(String url, long rangeFrom, String ifRange) throws IOException, RefusedException {
		HttpURLConnection c = (HttpURLConnection) new URL(url).openConnection();
		c.setConnectTimeout(15000);
		c.setReadTimeout(30000);
		// HttpURLConnection follows redirects only within one protocol, so an
		// HTTPS request can't be redirected to plain HTTP. Request headers
		// (Range, If-Range) are sent again on each redirect. The redirect target
		// is never stored: a resume always starts again from the manifest's URL.
		c.setInstanceFollowRedirects(true);
		if (rangeFrom > 0) {
			c.setRequestProperty("Range", "bytes=" + rangeFrom + "-");
			if (ifRange != null) {
				c.setRequestProperty("If-Range", ifRange);
			}
		}
		int code = c.getResponseCode();
		if (!"https".equals(c.getURL().getProtocol())) {
			c.disconnect();
			throw new RefusedException("redirected away from HTTPS");
		}
		boolean ok = code == HttpURLConnection.HTTP_OK
			|| (rangeFrom > 0 && (code == HttpURLConnection.HTTP_PARTIAL || code == 416));
		if (!ok) {
			c.disconnect();
			throw new HttpStatusException(code, c.getURL().getHost());
		}
		return c;
	}

	// ------------------------------------------------------------ install

	/** The partial (or complete, not yet installed) download of a package. */
	File partFile(String id, String version) {
		return new File(_staging, id + "-" + version + ".zip.part");
	}

	/** The partial download's sidecar: URL, manifest size and SHA-256, bytes written, validator. */
	File sidecarFile(String id, String version) {
		return new File(_staging, id + "-" + version + ".zip.part.json");
	}

	/** @return null if the partial download can be continued for this entry, else why not */
	private static String whyNotResumable(PackageManifest.Entry e, File part, JSONObject side) {
		if (!part.isFile()) {
			return "no partial file";
		}
		if (!e.url.equals(side.optString("url"))) {
			return "the sidecar is missing or names another URL";
		}
		if (e.size != side.optLong("size", -1) || !e.sha256.equals(side.optString("sha256"))) {
			return "the manifest's size or SHA-256 changed";
		}
		if (side.optString("validator", "").isEmpty()) {
			return "the server gave no ETag or Last-Modified to resume against";
		}
		if (part.length() > e.size) {
			return "the partial file is larger than the package";
		}
		return null;
	}

	/** Bytes of this entry already downloaded and usable by a resume. */
	long resumableBytes(PackageManifest.Entry e) {
		File part = partFile(e.id, e.version);
		return whyNotResumable(e, part, readJson(sidecarFile(e.id, e.version))) == null ? part.length() : 0;
	}

	/**
	 * Downloads a package to the staging folder, refuses it unless its size and
	 * SHA-256 match the manifest, extracts it (data only), and moves it to
	 * packages/&lt;id&gt;/&lt;version&gt;/. Doesn't touch an installed version or
	 * ScummVM's configuration.
	 *
	 * An interrupted download stays as &lt;id&gt;-&lt;version&gt;.zip.part with
	 * a sidecar, and the next fetch of the same id and version continues it. A
	 * refusal, or running out of space, deletes it.
	 */
	File fetch(PackageManifest.Entry e, Progress progress) throws IOException, RefusedException {
		JSONObject installed = readInstalled();
		JSONObject current = installed.optJSONObject(e.id);
		if (current != null && e.version.equals(current.optString("version"))) {
			throw new RefusedException(e.id + " " + e.version + " is already installed");
		}
		String what = e.id + " " + e.version;

		// Storage preflight: refuse before anything is written to .staging/.
		long have = resumableBytes(e);
		long free = freeBytes("before download of " + what);
		long need = Space.required(e.size - have, e.installedSize);
		String note = (e.installedSize < 0 ? " (download only: the manifest has no installedSize)" : "")
			+ (have > 0 ? " (" + have + " bytes already downloaded)" : "");
		String refusal = Space.refusal(what, need, free);
		if (refusal != null) {
			log("REFUSED " + what + ": " + refusal + note);
			freeBytes("after refusal of " + what);
			throw new RefusedException(refusal);
		}
		log("Space check passed for " + what + ": needs " + Space.mb(need) + ", " + Space.mb(free) + " free" + note);

		cleanStaging(e.id, e.version);
		_staging.mkdirs();
		File part = partFile(e.id, e.version);
		File side = sidecarFile(e.id, e.version);
		File tmpDir = new File(_staging, e.id + "-" + e.version + ".d");
		String phase = "downloading";
		boolean keepPart = false;
		try {
			String sha = download(e, part, side, progress);
			if (part.length() != e.size) {
				throw new RefusedException("size " + part.length() + " doesn't match the manifest's " + e.size);
			}
			if (!sha.equals(e.sha256)) {
				throw new RefusedException("SHA-256 " + sha + " doesn't match the manifest's " + e.sha256);
			}
			log("Verified " + what + ": SHA-256 " + sha + ", " + e.size + " bytes");

			// Second check, now that the zip's central directory gives the exact extracted size.
			phase = "checking space";
			long extracted = Space.zipInstalledSize(part);
			if (e.installedSize >= 0 && e.installedSize != extracted) {
				log("Note: the manifest's installedSize " + e.installedSize + " differs from the zip's " + extracted + "; using the zip's");
			}
			free = freeBytes("after download of " + what);
			need = Space.required(0, extracted);
			refusal = Space.refusal(what, need, free);
			if (refusal != null) {
				throw new RefusedException(refusal + " (to extract " + Space.mb(extracted) + ")");
			}
			log("Space check before extracting " + what + ": needs " + Space.mb(need) + ", " + Space.mb(free) + " free");

			phase = "extracting";
			long delayMs = extractDelayMs();
			if (delayMs > 0) {
				log("Test delay: pausing " + delayMs + " ms after each extracted file (" + extractDelayFile().getName() + ")");
			}
			progress.onProgress("Verified. Extracting..."
				+ (delayMs > 0 ? String.format(Locale.US, " (test delay: %.1f s after each file)", delayMs / 1000.0) : ""));
			FileList.Builder list = new FileList.Builder();
			long t0 = System.currentTimeMillis();
			int files = extract(part, tmpDir, list, delayMs);
			long extractMs = System.currentTimeMillis() - t0;
			freeBytes("at the end of the extract of " + what);
			File dest = versionDir(e.id, e.version);
			if (dest.exists()) {
				deleteRecursive(dest);
			}
			dest.getParentFile().mkdirs();
			writeFileList(e.id, e.version, list.build());
			if (!tmpDir.renameTo(dest)) {
				throw new IOException("could not move the package into " + rel(dest));
			}
			syncDir(dest.getParentFile());
			log("Extracted " + files + " file(s) to " + rel(dest) + " in " + extractMs + " ms (each file synced"
				+ (delayMs > 0 ? "; test delay " + delayMs + " ms after each" : "") + "); file list "
				+ rel(fileListFile(e.id, e.version)));
			return dest;
		} catch (RefusedException ex) {
			log("REFUSED " + what + ": " + ex.getMessage());
			throw ex;
		} catch (IOException ex) {
			if (Space.isNoSpace(ex)) {
				log("FAILED " + what + ": out of space (ENOSPC) while " + phase + "; deleting its staging files. " + ex);
				throw new IOException("out of space while " + phase, ex);
			}
			// Anything else (a dropped connection, a timeout, a cancel) keeps
			// the partial download, so a retry continues it.
			keepPart = part.exists();
			log((ex instanceof CancelledException ? "CANCELLED " + what + " while " + phase
					: "FAILED " + what + " while " + phase + ": " + ex)
				+ (keepPart ? "; kept " + part.length() + " bytes in " + part.getName() + " to resume" : ""));
			throw ex;
		} finally {
			if (!keepPart) {
				part.delete();
				side.delete();
			}
			deleteRecursive(tmpDir);
			freeBytes("after " + what + " (staging cleared" + (keepPart ? ", partial download kept" : "") + ")");
		}
	}

	/**
	 * Downloads into the .part file, continuing it if its sidecar matches.
	 * @return the SHA-256 of the whole file
	 */
	private String download(PackageManifest.Entry e, File part, File sideFile, Progress progress) throws IOException, RefusedException {
		String what = e.id + " " + e.version;
		String host = new URL(e.url).getHost();
		MessageDigest md = sha256();
		JSONObject side = readJson(sideFile);
		long offset = 0;
		if (part.exists()) {
			String why = whyNotResumable(e, part, side);
			if (why == null) {
				long t0 = System.currentTimeMillis();
				offset = hashInto(part, md);
				log("Resuming " + what + ": re-hashed the " + offset + " bytes already downloaded in "
					+ (System.currentTimeMillis() - t0) + " ms");
			} else {
				log("Not resuming " + what + " (" + why + "); starting from byte 0");
				part.delete();
				sideFile.delete();
				side = new JSONObject();
			}
		}
		if (offset == e.size) {
			log("Reusing the complete download of " + what + " (" + offset + " bytes); not fetching it again");
			return hex(md.digest());
		}

		String stored = side.optString("validator", "");
		if (stored.isEmpty()) {
			stored = null;
		}
		log("Downloading " + what + " from " + host + (offset > 0 ? ", Range: bytes=" + offset + "-, If-Range: " + stored : ""));
		HttpURLConnection c = open(e.url, offset, stored);
		try {
			int code = c.getResponseCode();
			String received = Resume.validator(c.getHeaderField("ETag"), c.getHeaderField("Last-Modified"));
			if (offset > 0) {
				Resume.Decision d = Resume.decide(offset, e.size, code, c.getHeaderField("Content-Range"), stored, received);
				log("Resume answer for " + what + ": HTTP " + code + ", Content-Range " + c.getHeaderField("Content-Range")
					+ ", validator " + received + " -> " + d.action + " (" + d.reason + ")");
				if (d.action == Resume.Action.ERROR) {
					throw new IOException("resume: " + d.reason);
				}
				if (d.action != Resume.Action.APPEND) {
					part.delete();
					md.reset();
					offset = 0;
					if (d.action == Resume.Action.RESTART_NEW_REQUEST) {
						c.disconnect();
						c = open(e.url, 0, null);
						received = Resume.validator(c.getHeaderField("ETag"), c.getHeaderField("Last-Modified"));
					}
				}
			}
			try {
				side = new JSONObject();
				side.put("url", e.url);
				side.put("size", e.size);
				side.put("sha256", e.sha256);
				side.put("validator", received == null ? "" : received);
				side.put("bytes", offset);
			} catch (JSONException ex) {
				throw new IOException(ex);
			}
			writeJson(sideFile, side);

			InputStream in = c.getInputStream();
			FileOutputStream out = new FileOutputStream(part, offset > 0);
			long total = offset;
			long syncMs = -1;
			try {
				byte[] buf = new byte[64 * 1024];
				long nextReport = 0;
				long nextSidecar = total + SIDECAR_EVERY;
				int n;
				progress.onBytes(total, e.size);
				while ((n = in.read(buf)) > 0) {
					total += n;
					if (total > e.size) {
						throw new RefusedException("larger than the manifest's size " + e.size);
					}
					md.update(buf, 0, n);
					out.write(buf, 0, n);
					progress.onBytes(total, e.size);
					if (total >= nextSidecar) {
						updateSidecarBytes(sideFile, side, total);
						nextSidecar = total + SIDECAR_EVERY;
					}
					if (total >= nextReport) {
						progress.onProgress(String.format(Locale.US, "Downloading %s: %.1f of %.1f MB%s",
							e.id, total / 1048576.0, e.size / 1048576.0,
							offset > 0 ? String.format(Locale.US, " (resumed at %.1f MB)", offset / 1048576.0) : ""));
						nextReport = total + 1024 * 1024;
					}
				}
				// On disk before it's verified and extracted: without this a power
				// cut can shorten a download that was already verified (WP-096).
				long t0 = System.currentTimeMillis();
				out.getFD().sync();
				syncMs = System.currentTimeMillis() - t0;
			} finally {
				out.close();
				in.close();
				updateSidecarBytes(sideFile, side, part.length());
			}
			log("Downloaded " + what + ": fetched " + (total - offset) + " bytes this time"
				+ (offset > 0 ? ", resumed from byte " + offset : "") + "; " + total + " of " + e.size + " on disk"
				+ " (synced in " + syncMs + " ms)");
		} finally {
			c.disconnect();
		}
		return hex(md.digest());
	}

	/** How often the sidecar's byte count is refreshed during a download. */
	private static final long SIDECAR_EVERY = 16L * 1024 * 1024;

	private void updateSidecarBytes(File sideFile, JSONObject side, long bytes) {
		try {
			side.put("bytes", bytes);
			writeJson(sideFile, side);
		} catch (IOException | JSONException ignored) {
			// Informational only: a resume uses the .part file's length.
		}
	}

	/** Feeds a file into a digest. @return its length */
	static long hashInto(File f, MessageDigest md) throws IOException {
		InputStream in = new FileInputStream(f);
		try {
			byte[] buf = new byte[256 * 1024];
			long total = 0;
			int n;
			while ((n = in.read(buf)) > 0) {
				md.update(buf, 0, n);
				total += n;
			}
			return total;
		} finally {
			in.close();
		}
	}

	/**
	 * Extracts a data-only zip; refuses executables and paths outside the folder.
	 * Records each file's path, size and CRC-32 in list (if not null).
	 * Static and free of Android classes, so a desktop JVM can exercise it too.
	 */
	static int extract(File zip, File dir, FileList.Builder list) throws IOException, RefusedException {
		return extract(zip, dir, list, 0);
	}

	/** As above, pausing delayMs after each file is written and synced (a test delay; 0 for none). */
	static int extract(File zip, File dir, FileList.Builder list, long delayMs) throws IOException, RefusedException {
		deleteRecursive(dir);
		dir.mkdirs();
		String root = dir.getCanonicalPath() + File.separator;
		ZipInputStream zin = new ZipInputStream(new FileInputStream(zip));
		int files = 0;
		long total = 0;
		try {
			ZipEntry ze;
			byte[] buf = new byte[64 * 1024];
			while ((ze = zin.getNextEntry()) != null) {
				String name = ze.getName();
				File out = new File(dir, name);
				String path = out.getCanonicalPath();
				if (!(path + (ze.isDirectory() ? File.separator : "")).startsWith(root) || path.equals(root)) {
					throw new RefusedException("entry \"" + name + "\" points outside the package folder");
				}
				if (ze.isDirectory()) {
					out.mkdirs();
					continue;
				}
				String lower = name.toLowerCase(Locale.ROOT);
				for (String ending : REFUSED_ENDINGS) {
					if (lower.endsWith(ending)) {
						throw new RefusedException("entry \"" + name + "\" is executable code (" + ending + ")");
					}
				}
				out.getParentFile().mkdirs();
				FileOutputStream os = new FileOutputStream(out);
				CRC32 crc = new CRC32();
				long size = 0;
				try {
					byte[] head = new byte[4];
					int headLen = 0;
					int n;
					while (headLen < 4 && (n = zin.read(head, headLen, 4 - headLen)) > 0) {
						headLen += n;
					}
					if (headLen == 4) {
						if (head[0] == 0x7F && head[1] == 'E' && head[2] == 'L' && head[3] == 'F') {
							throw new RefusedException("entry \"" + name + "\" is an ELF executable");
						}
						if (head[0] == 'd' && head[1] == 'e' && head[2] == 'x' && head[3] == '\n') {
							throw new RefusedException("entry \"" + name + "\" is Dalvik bytecode");
						}
					}
					os.write(head, 0, headLen);
					crc.update(head, 0, headLen);
					size += headLen;
					total += headLen;
					while ((n = zin.read(buf)) > 0) {
						total += n;
						if (total > MAX_EXTRACTED_BYTES) {
							throw new RefusedException("extracts to more than " + MAX_EXTRACTED_BYTES + " bytes");
						}
						os.write(buf, 0, n);
						crc.update(buf, 0, n);
						size += n;
					}
					// On disk before the folder is renamed into place, so a power
					// cut can't leave a renamed folder with unwritten files.
					os.getFD().sync();
				} finally {
					os.close();
				}
				if (list != null) {
					list.add(path.substring(root.length()).replace(File.separatorChar, '/'), size, crc.getValue());
				}
				files++;
				if (delayMs > 0) {
					try {
						Thread.sleep(delayMs);
					} catch (InterruptedException ie) {
						Thread.currentThread().interrupt();
						throw new IOException("extract interrupted during the test delay");
					}
				}
			}
		} catch (ZipException e) {
			// Android 14+ rejects some entries (such as "../" paths) itself, before the checks above run.
			throw new RefusedException("zip entry rejected: " + e.getMessage());
		} finally {
			zin.close();
		}
		if (files == 0) {
			throw new RefusedException("the package has no files");
		}
		return files;
	}

	/**
	 * The start-up sweep: deletes everything in .staging/ except partial
	 * downloads (*.zip.part) and their sidecars, which a retry continues.
	 */
	void cleanStaging() {
		cleanStaging(null, null);
	}

	/**
	 * Deletes everything in .staging/ except the partial download of
	 * id/version (with id null: except every partial download). Logs each
	 * deletion.
	 */
	void cleanStaging(String id, String version) {
		File[] files = _staging.listFiles();
		if (files == null) {
			return;
		}
		String keepPart = id == null ? null : partFile(id, version).getName();
		String keepSide = id == null ? null : sidecarFile(id, version).getName();
		for (File f : files) {
			String name = f.getName();
			boolean isPart = f.isFile() && (name.endsWith(".zip.part") || name.endsWith(".zip.part.json"));
			boolean keep = isPart && (id == null || name.equals(keepPart) || name.equals(keepSide));
			if (keep) {
				continue;
			}
			log("Staging sweep: deleting " + rel(f) + (f.isDirectory() ? " (an incomplete extraction)" : ""));
			deleteRecursive(f);
		}
	}

	/** A partial download that hasn't changed for this long is deleted at start-up. */
	static final long STALE_PART_DAYS = 7;

	/**
	 * Deletes partial downloads that no retry will use, with their sidecars,
	 * and logs each deletion.
	 *
	 * With manifest null (the start-up sweep): a .part without its sidecar,
	 * a sidecar without its .part, and any .part unchanged for
	 * STALE_PART_DAYS. With a manifest just loaded: also any .part the
	 * manifest doesn't list, or whose entry changed so that it can't be
	 * resumed (fetch() would discard it anyway).
	 */
	void cleanStaleParts(PackageManifest manifest) {
		File[] files = _staging.listFiles();
		if (files == null) {
			return;
		}
		Map<String, PackageManifest.Entry> listed = new HashMap<>();
		if (manifest != null) {
			for (PackageManifest.Entry e : manifest.entries) {
				listed.put(partFile(e.id, e.version).getName(), e);
			}
		}
		long now = System.currentTimeMillis();
		for (File f : files) {
			String name = f.getName();
			if (!f.isFile()) {
				continue;
			}
			if (name.endsWith(".zip.part.json")) {
				File part = new File(_staging, name.substring(0, name.length() - ".json".length()));
				if (!part.isFile()) {
					log("Stale download: deleting " + rel(f) + " (its partial download is gone)");
					f.delete();
				}
				continue;
			}
			if (!name.endsWith(".zip.part")) {
				continue;
			}
			File side = new File(_staging, name + ".json");
			String why = null;
			if (!side.isFile()) {
				why = "it has no sidecar, so it can't be resumed";
			} else if (now - f.lastModified() > STALE_PART_DAYS * 24 * 60 * 60 * 1000) {
				why = "unchanged for more than " + STALE_PART_DAYS + " days";
			} else if (manifest != null) {
				PackageManifest.Entry e = listed.get(name);
				if (e == null) {
					why = "the manifest doesn't list it";
				} else {
					String not = whyNotResumable(e, f, readJson(side));
					if (not != null) {
						why = "it can't be resumed: " + not;
					}
				}
			}
			if (why != null) {
				log("Stale download: deleting " + rel(f) + " (" + f.length() + " bytes; " + why + ")");
				f.delete();
				side.delete();
			}
		}
	}

	/**
	 * Removes version folders (and file lists) that installed.json and
	 * pending.json don't name, left by an interrupted install or update, and
	 * temp files left by an interrupted write. Logs each deletion.
	 */
	void cleanOrphans() {
		JSONObject installed = readInstalled();
		JSONObject pending = readJson(new File(_root, "pending.json"));
		File[] ids = _root.listFiles();
		if (ids == null) {
			return;
		}
		for (File idDir : ids) {
			if (idDir.isFile() && idDir.getName().endsWith(".tmp")) {
				log("Cleaning up " + rel(idDir) + " (an interrupted write)");
				idDir.delete();
				continue;
			}
			if (!idDir.isDirectory() || idDir.getName().startsWith(".")) {
				continue;
			}
			JSONObject cur = installed.optJSONObject(idDir.getName());
			File[] versions = idDir.listFiles();
			if (versions != null) {
				for (File v : versions) {
					// A version folder, or its file list <version>.files.json.
					String version = v.getName();
					if (v.isFile() && version.endsWith(FILE_LIST_SUFFIX)) {
						version = version.substring(0, version.length() - FILE_LIST_SUFFIX.length());
					} else if (v.isFile()) {
						version = null;
					}
					boolean keep = version != null && cur != null && version.equals(cur.optString("version"));
					keep |= version != null && idDir.getName().equals(pending.optString("id")) && version.equals(pending.optString("version"));
					if (!keep) {
						log("Cleaning up " + rel(v) + " (not an installed version)");
						deleteRecursive(v);
					}
				}
			}
			String[] left = idDir.list();
			if (left == null || left.length == 0) {
				idDir.delete();
			}
		}
	}

	// ---------------------------------------------- operations on ScummVM

	/** Records an operation to apply while the ScummVM thread is stopped. */
	void setPending(JSONObject op) throws IOException {
		writeJson(new File(_root, "pending.json"), op);
	}

	/**
	 * Applies the pending operation, if any, to ScummVM's configuration file.
	 * Called with the ScummVM thread stopped.
	 *
	 * @return the ScummVM arguments to start with
	 */
	String[] applyPending(File configFile, String[] args) throws IOException, JSONException {
		File pendingFile = new File(_root, "pending.json");
		if (!pendingFile.exists()) {
			return args;
		}
		JSONObject op = readJson(pendingFile);
		String kind = op.optString("op");
		String id = op.optString("id");
		String[] result = args;
		JSONObject installed = readInstalled();

		if ("add".equals(kind) || "update".equals(kind)) {
			String version = op.getString("version");
			File newDir = versionDir(id, version);
			if (!newDir.isDirectory()) {
				log("Pending " + kind + " of " + id + " " + version + " dropped: " + rel(newDir) + " is missing");
				pendingFile.delete();
				return args;
			}
			boolean needAdd = true;
			JSONObject old = installed.optJSONObject(id);
			if ("update".equals(kind) && old != null) {
				File oldDir = versionDir(id, old.getString("version"));
				ScummVMIni ini = ScummVMIni.load(configFile);
				List<ScummVMIni.Section> targets = ini.targetsUnder(oldDir);
				String oldRoot = ScummVMIni.canonical(oldDir);
				needAdd = targets.isEmpty();
				for (ScummVMIni.Section s : targets) {
					String path = ScummVMIni.canonical(new File(s.values.get("path")));
					File moved = new File(newDir, path.substring(oldRoot.length()));
					if (moved.isDirectory()) {
						ini.setValue(s.name, "path", moved.getPath());
						log("Switched target " + s.name + " to " + rel(moved));
					} else {
						ini.removeSection(s.name);
						needAdd = true;
						log("Target " + s.name + ": " + rel(moved) + " doesn't exist in the new version; re-adding");
					}
				}
				ini.save(configFile);
			}
			JSONObject rec = new JSONObject();
			rec.put("version", version);
			rec.put("sha256", op.optString("sha256"));
			rec.put("installed", new SimpleDateFormat("yyyy-MM-dd'T'HH:mm:ssZ", Locale.US).format(new Date()));
			installed.put(id, rec);
			writeInstalled(installed);
			if (old != null && !old.getString("version").equals(version)) {
				deleteRecursive(versionDir(id, old.getString("version")));
				fileListFile(id, old.getString("version")).delete();
				log("Removed the old version " + id + " " + old.getString("version"));
			}
			if (needAdd) {
				result = new String[] { "ScummVM", "--add", "--path=" + newDir.getPath(), "--recursive", "--no-exit" };
				log("Adding " + rel(newDir) + " through ScummVM's --add --recursive");
			}
			log("Installed " + id + " " + version);
		} else if ("remove".equals(kind)) {
			// The advanced mode names one id; the library names one or more
			JSONArray ids = op.optJSONArray("ids");
			for (int i = 0; i < (ids == null ? 1 : ids.length()); ++i) {
				removePackage(ids == null ? id : ids.getString(i), configFile, installed);
			}
		} else if ("launch".equals(kind)) {
			result = new String[] { "ScummVM", op.getString("target") };
			log("Launching target " + op.getString("target"));
		}
		pendingFile.delete();
		if (!"launch".equals(kind)) {
			// The library's Get and Update tiles follow the new installed.json.
			AvailableList.remark(this);
		}
		return result;
	}

	/** Deletes a package's files and its library entries. Saves are kept. */
	private void removePackage(String id, File configFile, JSONObject installed) throws IOException {
		// A folder of its own in packages/, never packages/ itself or .staging/
		if (id.isEmpty() || id.startsWith(".") || id.indexOf('/') >= 0) {
			log("Not removing \"" + id + "\": it isn't a package id");
			return;
		}
		File idDir = new File(_root, id);
		ScummVMIni ini = ScummVMIni.load(configFile);
		for (ScummVMIni.Section s : ini.targetsUnder(idDir)) {
			ini.removeSection(s.name);
			log("Removed target " + s.name + " from the library (its saves are kept)");
		}
		ini.save(configFile);
		long t0 = System.currentTimeMillis();
		deleteRecursive(idDir);
		installed.remove(id);
		writeInstalled(installed);
		log("Removed " + id + (idDir.exists() ? ", but some of its files couldn't be deleted" : "")
			+ " (" + (System.currentTimeMillis() - t0) + " ms)");
	}

	/**
	 * Whether an installed package with no library entry can go back in the
	 * library without a download: its files are all there and unchanged. If
	 * not, forgets it and deletes what's left, so it can be downloaded again.
	 */
	boolean reusable(String id, String version) throws IOException {
		if (versionDir(id, version).isDirectory()) {
			List<FileList.Rec> list = null;
			try {
				list = readFileList(id, version);
			} catch (IOException ex) {
				log("Checking " + id + " " + version + ": " + ex.getMessage());
			}
			if (list != null && FileList.compare(versionDir(id, version), list).passed()) {
				return true;
			}
		}
		log("The copy of " + id + " " + version + " on this device is missing or damaged; it will be downloaded again");
		JSONObject installed = readInstalled();
		installed.remove(id);
		writeInstalled(installed);
		deleteRecursive(new File(_root, id));
		return false;
	}

	/** ScummVM targets (from scummvm.ini) that point into a package. */
	List<ScummVMIni.Section> targetsFor(File configFile, String id) {
		try {
			return ScummVMIni.load(configFile).targetsUnder(new File(_root, id));
		} catch (IOException e) {
			return new ArrayList<>();
		}
	}

	// ---------------------------------------------------------- integrity

	static final String FILE_LIST_SUFFIX = ".files.json";

	/** packages/&lt;id&gt;/&lt;version&gt;.files.json: beside the version folder, so ScummVM's detection never sees it. */
	File fileListFile(String id, String version) {
		return new File(new File(_root, id), version + FILE_LIST_SUFFIX);
	}

	void writeFileList(String id, String version, List<FileList.Rec> recs) throws IOException {
		try {
			JSONObject o = new JSONObject();
			o.put("id", id);
			o.put("version", version);
			JSONArray files = new JSONArray();
			long bytes = 0;
			for (FileList.Rec r : recs) {
				JSONObject f = new JSONObject();
				f.put("path", r.path);
				f.put("size", r.size);
				f.put("crc32", FileList.crcHex(r.crc));
				files.put(f);
				bytes += r.size;
			}
			o.put("count", recs.size());
			o.put("bytes", bytes);
			o.put("files", files);
			writeJson(fileListFile(id, version), o);
		} catch (JSONException ex) {
			throw new IOException(ex);
		}
	}

	/** @return the recorded file list, or null if there is none (a package installed before Verify existed). */
	List<FileList.Rec> readFileList(String id, String version) throws IOException {
		File f = fileListFile(id, version);
		if (!f.isFile()) {
			return null;
		}
		try {
			JSONArray files = new JSONObject(new String(readFully(new FileInputStream(f), 64L * 1024 * 1024), "UTF-8")).getJSONArray("files");
			List<FileList.Rec> recs = new ArrayList<>();
			for (int i = 0; i < files.length(); ++i) {
				JSONObject r = files.getJSONObject(i);
				recs.add(new FileList.Rec(r.getString("path"), r.getLong("size"), Long.parseLong(r.getString("crc32"), 16)));
			}
			return recs;
		} catch (JSONException | NumberFormatException ex) {
			throw new IOException("unreadable " + f.getName() + ": " + ex.getMessage());
		}
	}

	/**
	 * Re-reads every file of the installed version of id and compares its
	 * size and CRC-32 with the file list. Logs and returns the result.
	 */
	String verify(String id) {
		JSONObject rec = readInstalled().optJSONObject(id);
		if (rec == null) {
			return "Verify " + id + ": not installed";
		}
		String version = rec.optString("version");
		String what = id + " " + version;
		String result;
		try {
			List<FileList.Rec> list = readFileList(id, version);
			if (list == null) {
				result = "Verify " + what + ": no file list (installed before Verify existed); reinstall it to verify";
			} else {
				long t0 = System.currentTimeMillis();
				FileList.Result r = FileList.compare(versionDir(id, version), list);
				long ms = System.currentTimeMillis() - t0;
				StringBuilder sb = new StringBuilder("Verify " + what + ": ");
				if (r.passed()) {
					sb.append(String.format(Locale.US, "PASS, %d of %d files match (%d bytes, %d ms)", r.checked, list.size(), r.bytes, ms));
				} else {
					sb.append("FAILED");
					for (String m : r.missing) {
						sb.append("; missing ").append(m);
					}
					for (String c : r.changed) {
						sb.append("; changed ").append(c);
					}
				}
				for (String x : r.extra) {
					sb.append("; not in the list: ").append(x);
				}
				result = sb.toString();
			}
		} catch (IOException ex) {
			result = "Verify " + what + ": FAILED, " + ex.getMessage();
		}
		log(result);
		return result;
	}

	// ------------------------------------------------------------ helpers

	static MessageDigest sha256() {
		try {
			return MessageDigest.getInstance("SHA-256");
		} catch (NoSuchAlgorithmException e) {
			throw new IllegalStateException(e);
		}
	}

	static String hex(byte[] bytes) {
		StringBuilder sb = new StringBuilder();
		for (byte b : bytes) {
			sb.append(String.format(Locale.US, "%02x", b & 0xff));
		}
		return sb.toString();
	}

	static byte[] readFully(InputStream in, long max) throws IOException {
		try {
			ByteArrayOutputStream bos = new ByteArrayOutputStream();
			byte[] buf = new byte[16 * 1024];
			int n;
			while ((n = in.read(buf)) > 0) {
				if (bos.size() + n > max) {
					throw new IOException("response larger than " + max + " bytes");
				}
				bos.write(buf, 0, n);
			}
			return bos.toByteArray();
		} finally {
			in.close();
		}
	}

	static JSONObject readJson(File f) {
		if (!f.exists()) {
			return new JSONObject();
		}
		try {
			return new JSONObject(new String(readFully(new FileInputStream(f), MAX_MANIFEST_BYTES), "UTF-8"));
		} catch (IOException | JSONException e) {
			Log.w(Packages.TAG, "Unreadable " + f.getName() + ": " + e);
			return new JSONObject();
		}
	}

	/** Writes a temp file, syncs it, renames it over f and syncs the folder: f is either old or new after a power cut. */
	static void writeJson(File f, JSONObject o) throws IOException {
		f.getParentFile().mkdirs();
		File tmp = new File(f.getPath() + ".tmp");
		FileOutputStream out = new FileOutputStream(tmp);
		try {
			try {
				out.write(o.toString(2).getBytes("UTF-8"));
			} catch (JSONException e) {
				throw new IOException(e);
			}
			out.getFD().sync();
		} finally {
			out.close();
		}
		if (!tmp.renameTo(f)) {
			tmp.delete();
			throw new IOException("could not write " + f.getName());
		}
		syncDir(f.getParentFile());
	}

	/** Makes a rename in dir durable (fsync of the folder). Best effort; needs API 21. */
	static void syncDir(File dir) {
		if (Build.VERSION.SDK_INT < 21) {
			return;
		}
		try {
			FileDescriptor fd = Os.open(dir.getPath(), OsConstants.O_RDONLY, 0);
			try {
				Os.fsync(fd);
			} finally {
				Os.close(fd);
			}
		} catch (ErrnoException e) {
			Log.w(Packages.TAG, "fsync of " + dir.getName() + " failed: " + e);
		}
	}

	static void deleteRecursive(File f) {
		if (f == null || !f.exists()) {
			return;
		}
		File[] children = f.listFiles();
		if (children != null) {
			for (File c : children) {
				deleteRecursive(c);
			}
		}
		f.delete();
	}

	static List<String> keys(JSONObject o) {
		List<String> result = new ArrayList<>();
		Iterator<String> it = o.keys();
		while (it.hasNext()) {
			result.add(it.next());
		}
		return result;
	}
}
