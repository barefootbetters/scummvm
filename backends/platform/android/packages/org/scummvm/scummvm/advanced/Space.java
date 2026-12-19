// Classics (CL-010): compiled into both builds, from packages/. The Java
// package stays .advanced, which the test build's advanced mode shares.
package org.scummvm.scummvm.advanced;

import java.io.File;
import java.io.IOException;
import java.util.Enumeration;
import java.util.Locale;
import java.util.zip.ZipEntry;
import java.util.zip.ZipFile;

/**
 * The storage rule for installing a package: the space it needs, the message
 * when it doesn't fit, and how running out of space shows up. Free of Android
 * classes, so a desktop JVM can exercise it.
 *
 * Required space = bytes still to download + installed size + HEADROOM. An
 * installed older version is already on disk, so it's never counted as free.
 */
final class Space {
	/** Added to every requirement: filesystem overhead and the store's own files (WP-096 D3). */
	static final long HEADROOM = 64L * 1024 * 1024;

	private Space() {
	}

	/**
	 * @param toDownload    bytes of the zip not yet on disk
	 * @param installedSize the extracted size, or a negative number if unknown
	 * @return the bytes that must be free
	 */
	static long required(long toDownload, long installedSize) {
		return Math.max(0, toDownload) + Math.max(0, installedSize) + HEADROOM;
	}

	/** @return null if it fits, else the refusal message (needed, free, shortfall). */
	static String refusal(String what, long needed, long free) {
		if (free >= needed) {
			return null;
		}
		return String.format(Locale.US, "not enough space for %s: needs %s, %s free, short by %s",
			what, mb(needed), mb(free), mb(needed - free));
	}

	static String mb(long bytes) {
		return String.format(Locale.US, "%.1f MB (%d bytes)", bytes / 1048576.0, bytes);
	}

	/**
	 * The zip's extracted size, from its central directory: the sum of its
	 * files' uncompressed sizes. Reads no entry data.
	 */
	static long zipInstalledSize(File zip) throws IOException {
		ZipFile zf = new ZipFile(zip);
		try {
			long total = 0;
			Enumeration<? extends ZipEntry> en = zf.entries();
			while (en.hasMoreElements()) {
				ZipEntry ze = en.nextElement();
				if (ze.isDirectory()) {
					continue;
				}
				long size = ze.getSize();
				if (size < 0) {
					throw new IOException("entry \"" + ze.getName() + "\" has no size in the central directory");
				}
				total += size;
			}
			return total;
		} finally {
			zf.close();
		}
	}

	/** True if the exception (or a cause) is the filesystem running out of space. */
	static boolean isNoSpace(Throwable t) {
		for (int depth = 0; t != null && depth < 8; t = t.getCause(), depth++) {
			String m = t.getMessage();
			if (m != null && (m.contains("ENOSPC") || m.contains("No space left"))) {
				return true;
			}
		}
		return false;
	}
}
