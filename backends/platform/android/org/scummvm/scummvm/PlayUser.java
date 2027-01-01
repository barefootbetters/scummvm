package org.scummvm.scummvm;

import android.accounts.Account;
import android.accounts.AccountManager;
import android.app.Activity;
import android.content.ActivityNotFoundException;
import android.content.Context;
import android.content.Intent;
import android.content.SharedPreferences;
import android.os.Build;
import android.util.Log;

/**
 * The Google Play user the home screen shows: the Google account the player
 * picked in Android's own account chooser, here or for a game code (CL-011).
 *
 * Android shows an app only the accounts picked for it, so no permission is
 * needed, and an account that was never picked can't be named. Google Play
 * doesn't tell an app which of a TV's accounts installed it.
 *
 * The address stays on this TV: it's never sent from here, nor logged.
 */
public final class PlayUser {
	/** The account chooser's request code, answered in onActivityResult */
	private static final int REQUEST_ACCOUNT = 50101;
	private static final String GOOGLE = "com.google";

	// Left out of Android's backups (backup_rules.xml, data_extraction_rules.xml)
	private static final String PREFS = "play_user";
	private static final String PREF_NAME = "name";

	/** What runs once the chooser's answer has been dealt with */
	private static Runnable pendingClosed;

	private PlayUser() {
	}

	/** The account's address, or "" when none was picked or it has left the TV */
	static String name(Context context) {
		String picked = prefs(context).getString(PREF_NAME, "");
		if (Build.VERSION.SDK_INT < Build.VERSION_CODES.O) {
			// Before Android 8 the list of accounts needs a permission
			return picked;
		}
		Account[] accounts = AccountManager.get(context).getAccountsByType(GOOGLE);
		for (Account account : accounts) {
			if (account.name.equals(picked)) {
				return picked;
			}
		}
		return accounts.length > 0 ? accounts[0].name : "";
	}

	/** Remembers the account picked last */
	public static void remember(Context context, String name) {
		prefs(context).edit().putString(PREF_NAME, name).apply();
	}

	/** Opens the account chooser. onClosed runs on the UI thread once it closes */
	static void choose(Activity activity, Runnable onClosed) {
		Intent pick = AccountManager.newChooseAccountIntent(null, null, new String[] { GOOGLE },
			null, null, null, null);
		pendingClosed = onClosed;
		try {
			activity.startActivityForResult(pick, REQUEST_ACCOUNT);
		} catch (ActivityNotFoundException ex) {
			Log.w(ScummVM.LOG_TAG, "No account chooser on this device");
			pendingClosed = null;
			onClosed.run();
		}
	}

	/** True when the result was the account chooser's, opened by choose() */
	static boolean onActivityResult(Context context, int requestCode, int resultCode, Intent data) {
		if (requestCode != REQUEST_ACCOUNT) {
			return false;
		}
		String name = resultCode == Activity.RESULT_OK && data != null
			? data.getStringExtra(AccountManager.KEY_ACCOUNT_NAME) : null;
		if (name != null && !name.isEmpty()) {
			remember(context, name);
		}
		Runnable onClosed = pendingClosed;
		pendingClosed = null;
		if (onClosed != null) {
			onClosed.run();
		}
		return true;
	}

	private static SharedPreferences prefs(Context context) {
		return context.getSharedPreferences(PREFS, Context.MODE_PRIVATE);
	}
}
