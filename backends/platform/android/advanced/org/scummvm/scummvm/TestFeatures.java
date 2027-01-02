package org.scummvm.scummvm;

import android.app.Activity;
import android.content.Context;
import android.content.Intent;
import android.view.KeyEvent;

import org.scummvm.scummvm.advanced.AdvancedMode;
import org.scummvm.scummvm.advanced.Packages;
import org.scummvm.scummvm.retro.RetroGuideService;

import java.io.File;

/**
 * Test-build features: the hidden advanced mode for authorized test packages,
 * and the game downloads both builds have (Packages). Compiled into the debug
 * build only; the release build uses the stub in
 * backends/platform/android/advanced-stub/, which has the same methods.
 */
public final class TestFeatures {
	private TestFeatures() {
	}

	/** @return true when the key completes the gesture that opens the test-build tools. */
	public static boolean onKeyEvent(KeyEvent event) {
		return AdvancedMode.onKeyEvent(event);
	}

	public static void open(Activity activity, String engineVersion) {
		AdvancedMode.open(activity, engineVersion);
	}

	/** @return true when the intent asks ScummVMActivity to restart the ScummVM thread. */
	public static boolean isRestartRequest(Intent intent) {
		return Packages.isRestartRequest(intent);
	}

	/** Runs before each start of the ScummVM thread; may replace its arguments. */
	public static String[] beforeScummVMStart(Context context, File configFile, String[] args) {
		return Packages.beforeScummVMStart(context, configFile, args);
	}

	/** Runs once when the app starts, beside the first beforeScummVMStart; must not block. */
	public static void onAppStart(Context context) {
		Packages.onAppStart(context);
	}

	/** The library asks to install or update a package (a Get tile, a tray's Update). */
	public static void installPackage(Activity activity, String id) {
		Packages.installPackage(activity, id);
	}

	/** The library deletes downloaded packages (ids, one per line); saves are kept. */
	public static void removePackages(Activity activity, String ids) {
		Packages.removePackages(activity, ids);
	}

	/** Runs just before RetroArch starts with its one game: the guide's panel. */
	public static void onRetroArchStart(Context context) {
		RetroGuideService.start(context);
	}
}
