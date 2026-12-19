// Classics (CL-010): compiled into both builds, from packages/. The Java
// package stays .advanced, which the test build's advanced mode shares.
package org.scummvm.scummvm.advanced;

import android.app.Activity;
import android.content.Context;
import android.content.Intent;
import android.content.SharedPreferences;
import android.util.Log;

import java.io.File;

/**
 * The game downloads both builds have: the launch-time fetch that feeds the
 * library's Get and Update tiles, the install screen they open, and applying
 * a package change before ScummVM starts. TestFeatures, in each build,
 * forwards to these; the test build's advanced mode (advanced/) adds its own
 * screen on top.
 */
public final class Packages {
	static final String TAG = "TVPackages";
	static final String EXTRA_RESTART = "org.scummvm.scummvm.advanced.RESTART";

	/** The preferences file that holds the manifest URL. */
	static final String PREFS = "tv_packages";
	/** Preferences key for the manifest URL: a game code's, or one the advanced mode loaded. */
	static final String PREF_MANIFEST_URL = "TVPKG_MANIFEST_URL";

	private Packages() {
	}

	static SharedPreferences prefs(Context context) {
		return context.getApplicationContext().getSharedPreferences(PREFS, Context.MODE_PRIVATE);
	}

	/** Whether a manifest URL is stored, so the library can show Get tiles. */
	public static boolean hasManifestUrl(Context context) {
		return PackageManifest.isHttpsUrl(prefs(context).getString(PREF_MANIFEST_URL, ""));
	}

	public static boolean isRestartRequest(Intent intent) {
		return intent != null && intent.getBooleanExtra(EXTRA_RESTART, false);
	}

	/** Starts the launch-time manifest fetch that feeds the library's Get and Update tiles. */
	public static void onAppStart(Context context) {
		AvailableList.fetchInBackground(context);
	}

	/** Opens the one-package install screen for a Get tile or a tray's Update. */
	public static void installPackage(Activity activity, String id) {
		Log.i(TAG, "Install requested from the library for " + id);
		Intent intent = new Intent(activity, InstallActivity.class);
		intent.putExtra(InstallActivity.EXTRA_PACKAGE_ID, id);
		activity.startActivity(intent);
	}

	/** Applies a pending add, update or remove before the ScummVM thread starts. */
	public static String[] beforeScummVMStart(Context context, File configFile, String[] args) {
		try {
			return new PackageStore(context).applyPending(configFile, args);
		} catch (Exception e) {
			Log.e(TAG, "Applying the pending package operation failed", e);
			return args;
		}
	}
}
