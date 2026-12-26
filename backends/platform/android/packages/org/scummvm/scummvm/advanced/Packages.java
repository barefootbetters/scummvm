// Classics (CL-010): compiled into both builds, from packages/. The Java
// package stays .advanced, which the test build's advanced mode shares.
package org.scummvm.scummvm.advanced;

import android.app.Activity;
import android.content.Context;
import android.content.Intent;
import android.content.SharedPreferences;
import android.util.Log;
import android.widget.Toast;

import org.json.JSONArray;
import org.json.JSONException;
import org.json.JSONObject;
import org.scummvm.scummvm.ScummVMActivity;

import java.io.File;
import java.io.IOException;
import java.util.Arrays;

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

	/**
	 * Starts the launch-time manifest fetch that feeds the library's Get and
	 * Update tiles, and sends the ideas still waiting on this TV (CL-015).
	 */
	public static void onAppStart(Context context) {
		AvailableList.fetchInBackground(context);
		Ideas.sendInBackground(context);
	}

	/** Opens the one-package install screen for a Get tile or a tray's Update. */
	public static void installPackage(Activity activity, String id) {
		Log.i(TAG, "Install requested from the library for " + id);
		Intent intent = new Intent(activity, InstallActivity.class);
		intent.putExtra(InstallActivity.EXTRA_PACKAGE_ID, id);
		activity.startActivity(intent);
	}

	/**
	 * Deletes downloaded packages (ids, one per line) with their library
	 * entries. Saves are kept. Like an install, it's applied while the ScummVM
	 * thread is stopped, so this restarts it; the library comes back with
	 * their Get tiles. If the app stops first, the next start applies it.
	 */
	public static void removePackages(Activity activity, String ids) {
		PackageStore store = new PackageStore(activity);
		store.log("Delete download asked for from the library: " + ids.replace('\n', ' '));
		try {
			JSONObject op = new JSONObject();
			op.put("op", "remove");
			op.put("ids", new JSONArray(Arrays.asList(ids.split("\n"))));
			store.setPending(op);
		} catch (IOException | JSONException e) {
			store.log("Delete download failed: " + e);
			Toast.makeText(activity, "Couldn't delete the download. Try again.", Toast.LENGTH_LONG).show();
			return;
		}
		restart(activity);
	}

	/** Restarts the ScummVM thread, which applies the pending operation. */
	static void restart(Activity activity) {
		Intent i = new Intent(activity, ScummVMActivity.class);
		i.putExtra(EXTRA_RESTART, true);
		i.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
		activity.startActivity(i);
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
