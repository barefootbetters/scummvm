// Classics (CL-010): compiled into both builds, from packages/. The Java
// package stays .advanced, which the test build's advanced mode shares.
package org.scummvm.scummvm.advanced;

import java.io.File;
import java.io.FileInputStream;
import java.io.IOException;
import java.io.InputStream;
import java.util.ArrayList;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Locale;
import java.util.Map;
import java.util.zip.CRC32;

/**
 * An installed package's file list (packages/&lt;id&gt;/&lt;version&gt;.files.json):
 * each file's path, size and CRC-32 as extracted from the zip, and the check
 * that compares an installed folder with it. Free of Android classes, so a
 * desktop JVM can exercise it; PackageStore does the JSON.
 */
final class FileList {
	static final class Rec {
		/** Relative to the version folder, with '/' separators. */
		final String path;
		final long size;
		final long crc;

		Rec(String path, long size, long crc) {
			this.path = path;
			this.size = size;
			this.crc = crc;
		}
	}

	static final class Result {
		final List<String> missing = new ArrayList<>();
		final List<String> changed = new ArrayList<>();
		/** Files on disk that the list doesn't name (reported, not a failure). */
		final List<String> extra = new ArrayList<>();
		int checked;
		long bytes;

		boolean passed() {
			return missing.isEmpty() && changed.isEmpty();
		}
	}

	/** Collects records during an extract; a later entry with the same path replaces an earlier one. */
	static final class Builder {
		private final Map<String, Rec> _recs = new LinkedHashMap<>();

		void add(String path, long size, long crc) {
			_recs.put(path, new Rec(path, size, crc));
		}

		List<Rec> build() {
			return new ArrayList<>(_recs.values());
		}
	}

	private FileList() {
	}

	static String crcHex(long crc) {
		return String.format(Locale.US, "%08x", crc & 0xffffffffL);
	}

	/** @return {size, crc} of a file */
	static long[] sizeAndCrc(File f) throws IOException {
		CRC32 crc = new CRC32();
		InputStream in = new FileInputStream(f);
		long size = 0;
		try {
			byte[] buf = new byte[256 * 1024];
			int n;
			while ((n = in.read(buf)) > 0) {
				crc.update(buf, 0, n);
				size += n;
			}
		} finally {
			in.close();
		}
		return new long[] { size, crc.getValue() };
	}

	/** Re-reads every listed file under dir and compares it with the list. */
	static Result compare(File dir, List<Rec> list) throws IOException {
		Result r = new Result();
		Map<String, Rec> byPath = new LinkedHashMap<>();
		for (Rec rec : list) {
			byPath.put(rec.path, rec);
		}
		for (Rec rec : list) {
			File f = new File(dir, rec.path.replace('/', File.separatorChar));
			if (!f.isFile()) {
				r.missing.add(rec.path);
				continue;
			}
			long[] sc = sizeAndCrc(f);
			r.checked++;
			r.bytes += sc[0];
			if (sc[0] != rec.size) {
				r.changed.add(rec.path + " (size " + sc[0] + ", expected " + rec.size + ")");
			} else if (sc[1] != rec.crc) {
				r.changed.add(rec.path + " (CRC-32 " + crcHex(sc[1]) + ", expected " + crcHex(rec.crc) + ")");
			}
		}
		listExtras(dir, "", byPath, r.extra);
		return r;
	}

	private static void listExtras(File dir, String prefix, Map<String, Rec> known, List<String> out) {
		File[] children = dir.listFiles();
		if (children == null) {
			return;
		}
		for (File c : children) {
			String rel = prefix + c.getName();
			if (c.isDirectory()) {
				listExtras(c, rel + "/", known, out);
			} else if (!known.containsKey(rel)) {
				out.add(rel);
			}
		}
	}
}
