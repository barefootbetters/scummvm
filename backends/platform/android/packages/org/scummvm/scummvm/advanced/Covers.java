// Classics (CL-010): compiled into both builds, from packages/. The Java
// package stays .advanced, which the test build's advanced mode shares.
package org.scummvm.scummvm.advanced;

import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.security.MessageDigest;
import java.util.Arrays;
import java.util.HashMap;
import java.util.HashSet;
import java.util.Map;
import java.util.Set;

/**
 * packages/.covers/icons/: the library covers the manifest names, one PNG per
 * game, as &lt;engineid&gt;-&lt;gameid&gt;.png. ScummVM's launcher adds the folder to
 * its icon set above the bundled icon packs, so a cover here replaces the one
 * the APK ships, and a cover can be added or fixed without a new APK.
 *
 * A cover is fetched once and kept: each manifest load hashes the copies here
 * and downloads only a cover that's missing or whose SHA-256 changed. A cover
 * the manifest no longer names is deleted, so the bundled one shows again.
 * A failed fetch is logged and never stops the manifest load.
 *
 * The folder starts with a dot, so PackageStore.cleanOrphans() (which deletes
 * package folders that aren't installed) leaves it alone.
 */
final class Covers {
	static final String DIR = ".covers";

	private static final byte[] PNG_SIGNATURE = { (byte) 0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n' };

	private Covers() {
	}

	static File iconsDir(PackageStore store) {
		return new File(new File(store._root, DIR), "icons");
	}

	/**
	 * Brings the folder in line with a manifest just loaded. Returns each
	 * package id whose cover is in place, with that cover's SHA-256.
	 */
	static synchronized Map<String, String> sync(PackageStore store, PackageManifest manifest) {
		File dir = iconsDir(store);
		Map<String, String> present = new HashMap<>();
		Set<String> named = new HashSet<>();
		int fetched = 0, failed = 0;
		for (PackageManifest.Entry e : manifest.entries) {
			if (e.cover == null || e.engineId == null || e.gameId == null) {
				continue;
			}
			String name = e.engineId + "-" + e.gameId + ".png";
			if (!named.add(name)) {
				store.log("Cover of " + e.id + " left out: another entry already gives " + name);
				continue;
			}
			File f = new File(dir, name);
			if (f.isFile() && f.length() == e.cover.size && e.cover.sha256.equals(sha256(f))) {
				present.put(e.id, e.cover.sha256);
				continue;
			}
			try {
				byte[] png = store.fetchSmall(e.cover.url, PackageManifest.MAX_COVER_BYTES);
				String sha = PackageStore.hex(PackageStore.sha256().digest(png));
				if (png.length != e.cover.size) {
					throw new IOException("size " + png.length + " doesn't match the manifest's " + e.cover.size);
				}
				if (!sha.equals(e.cover.sha256)) {
					throw new IOException("SHA-256 " + sha + " doesn't match the manifest's " + e.cover.sha256);
				}
				if (png.length < PNG_SIGNATURE.length || !Arrays.equals(Arrays.copyOf(png, PNG_SIGNATURE.length), PNG_SIGNATURE)) {
					throw new IOException("it isn't a PNG");
				}
				write(dir, f, png);
				present.put(e.id, sha);
				++fetched;
				store.log("Cover of " + e.id + " fetched: " + store.rel(f) + ", " + png.length + " bytes, SHA-256 " + sha);
			} catch (Exception ex) {
				// Only the class and message: never the URL, which holds the tester's key.
				++failed;
				store.log("Cover of " + e.id + " not fetched (" + ex.getClass().getSimpleName() + ": " + ex.getMessage()
					+ ")" + (f.isFile() ? "; the copy already here is kept" : ""));
			}
		}

		int removed = 0;
		File[] files = dir.listFiles();
		if (files != null) {
			for (File f : files) {
				if (f.isFile() && !named.contains(f.getName()) && f.delete()) {
					++removed;
					store.log("Cover " + store.rel(f) + " deleted: the manifest no longer names it");
				}
			}
			if (removed > 0) {
				PackageStore.syncDir(dir);
			}
		}
		if (fetched > 0 || failed > 0 || removed > 0) {
			store.log("Covers: " + present.size() + " in place, " + fetched + " fetched, " + failed + " failed, " + removed + " deleted");
		}
		return present;
	}

	/** Temp file, sync, rename: the cover is either the old one or the new one after a power cut. */
	private static void write(File dir, File f, byte[] png) throws IOException {
		dir.mkdirs();
		File tmp = new File(dir, f.getName() + ".tmp");
		FileOutputStream out = new FileOutputStream(tmp);
		try {
			out.write(png);
			out.getFD().sync();
		} finally {
			out.close();
		}
		if (!tmp.renameTo(f)) {
			tmp.delete();
			throw new IOException("could not write " + f.getName());
		}
		PackageStore.syncDir(dir);
	}

	private static String sha256(File f) {
		try {
			MessageDigest md = PackageStore.sha256();
			PackageStore.hashInto(f, md);
			return PackageStore.hex(md.digest());
		} catch (IOException e) {
			return "";
		}
	}
}
