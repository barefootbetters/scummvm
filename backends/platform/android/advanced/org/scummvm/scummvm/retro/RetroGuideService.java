package org.scummvm.scummvm.retro;

import android.app.Notification;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.app.Service;
import android.content.Context;
import android.content.Intent;
import android.graphics.PixelFormat;
import android.os.Build;
import android.os.Handler;
import android.os.IBinder;
import android.os.Looper;
import android.os.SystemClock;
import android.provider.Settings;
import android.util.DisplayMetrics;
import android.util.Log;
import android.view.Gravity;
import android.view.WindowManager;

import org.json.JSONException;
import org.scummvm.scummvm.R;

import java.io.ByteArrayOutputStream;
import java.io.IOException;
import java.io.InputStream;

/**
 * The guide's panel, drawn over RetroArch while it runs Castlevania: Symphony
 * of the Night (private test, CL-022 and CL-023). Test builds only.
 *
 * The panel takes no input: the controller stays RetroArch's, and the hint
 * button is read from the game's own memory. It hides when RetroArch stops
 * answering, such as when it closes or goes to the background.
 *
 * Needs "display over other apps", which a person has to turn on. Without it,
 * or without the guide's file, nothing here starts and the game runs alone.
 */
public final class RetroGuideService extends Service {
	private static final String TAG = "RetroGuide";
	// Put in the package by the build, never kept with this code
	private static final String GUIDE = "retro-guides/castlevania-symphony-of-the-night.json";
	private static final String CHANNEL = "retro-guide";
	private static final int NOTIFICATION = 23;

	private static final int PORT = 55355;
	private static final int ANSWER_MS = 250;
	private static final int BUTTON_MS = 30;
	private static final int STATE_MS = 500;
	private static final int HIDE_MS = 1500;
	private static final int STOP_MS = 10 * 60 * 1000;

	private final Handler _ui = new Handler(Looper.getMainLooper());
	private volatile boolean _running;
	private Thread _thread;
	private RetroGuidePanel _panel;

	/** Call before RetroArch starts, while this app is still in front. */
	public static void start(Context context) {
		if (!Settings.canDrawOverlays(context)) {
			Log.i(TAG, "no panel: this app may not display over other apps");
			return;
		}
		Intent intent = new Intent(context, RetroGuideService.class);
		try {
			if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O)
				context.startForegroundService(intent);
			else
				context.startService(intent);
		} catch (IllegalStateException | SecurityException e) {
			Log.w(TAG, "no panel: can't start", e);
		}
	}

	@Override
	public IBinder onBind(Intent intent) {
		return null;
	}

	@Override
	public int onStartCommand(Intent intent, int flags, int startId) {
		startForeground(NOTIFICATION, makeNotification());
		// A start while it runs keeps what has been asked for
		if (_thread != null)
			return START_NOT_STICKY;
		final RetroGuide guide;
		try {
			guide = new RetroGuide(readGuide());
		} catch (IOException | JSONException e) {
			Log.w(TAG, "no panel: bad guide", e);
			stopSelf();
			return START_NOT_STICKY;
		}
		_running = true;
		_thread = new Thread(new Runnable() {
			@Override
			public void run() {
				follow(guide);
			}
		}, TAG);
		_thread.start();
		return START_NOT_STICKY;
	}

	@Override
	public void onDestroy() {
		_running = false;
		if (_thread != null)
			_thread.interrupt();
		_ui.removeCallbacksAndMessages(null);
		hide();
		super.onDestroy();
	}

	/** Watches the game until RetroArch has been silent for a long time. */
	private void follow(RetroGuide guide) {
		HintButton button = new HintButton();
		long heard = SystemClock.elapsedRealtime();
		long checked = 0;
		boolean shown = false;
		try (RetroMemory memory = new RetroMemory(PORT, ANSWER_MS)) {
			while (_running) {
				long now = SystemClock.elapsedRealtime();
				try {
					boolean changed = false;
					if (!shown || now - checked >= STATE_MS) {
						guide.update(SotnState.read(memory));
						checked = now;
						changed = true;
					}
					switch (button.update(SotnState.isButtonDown(memory), SystemClock.elapsedRealtime())) {
					case TAP:
						changed |= guide.askForMore();
						break;
					case HOLD:
						changed |= guide.nextTip();
						break;
					default:
						break;
					}
					heard = SystemClock.elapsedRealtime();
					if (changed)
						show(RetroGuidePanel.Content.of(guide));
					shown = true;
					Thread.sleep(BUTTON_MS);
				} catch (IOException e) {
					button.reset();
					long silent = SystemClock.elapsedRealtime() - heard;
					if (shown && silent >= HIDE_MS) {
						shown = false;
						_ui.post(new Runnable() {
							@Override
							public void run() {
								hide();
							}
						});
					}
					if (silent >= STOP_MS)
						break;
					// A closed port answers at once, so wait here too
					Thread.sleep(shown ? BUTTON_MS : STATE_MS);
				}
			}
		} catch (InterruptedException e) {
			return;
		} catch (IOException e) {
			Log.w(TAG, "can't reach RetroArch", e);
		}
		stopSelf();
	}

	private void show(final RetroGuidePanel.Content content) {
		_ui.post(new Runnable() {
			@Override
			public void run() {
				if (!_running)
					return;
				if (_panel == null && !addPanel())
					return;
				_panel.setContent(content);
			}
		});
	}

	private boolean addPanel() {
		WindowManager manager = (WindowManager)getSystemService(WINDOW_SERVICE);
		DisplayMetrics screen = new DisplayMetrics();
		manager.getDefaultDisplay().getRealMetrics(screen);
		// What a 4:3 game at the left edge leaves free
		int width = screen.widthPixels - screen.heightPixels * 4 / 3;
		if (width < screen.widthPixels / 5) {
			Log.w(TAG, "no panel: no room beside the game");
			stopSelf();
			return false;
		}
		int type = Build.VERSION.SDK_INT >= Build.VERSION_CODES.O
			? WindowManager.LayoutParams.TYPE_APPLICATION_OVERLAY : WindowManager.LayoutParams.TYPE_PHONE;
		WindowManager.LayoutParams params = new WindowManager.LayoutParams(width, screen.heightPixels, type,
			WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE | WindowManager.LayoutParams.FLAG_NOT_TOUCHABLE
			| WindowManager.LayoutParams.FLAG_LAYOUT_IN_SCREEN | WindowManager.LayoutParams.FLAG_LAYOUT_NO_LIMITS,
			PixelFormat.OPAQUE);
		params.gravity = Gravity.TOP | Gravity.RIGHT;
		params.setTitle("Classics guide");
		RetroGuidePanel panel = new RetroGuidePanel(this, screen.heightPixels);
		try {
			manager.addView(panel, params);
		} catch (RuntimeException e) {
			// The permission can be taken away at any time
			Log.w(TAG, "no panel: can't draw over RetroArch", e);
			stopSelf();
			return false;
		}
		_panel = panel;
		return true;
	}

	private void hide() {
		if (_panel == null)
			return;
		((WindowManager)getSystemService(WINDOW_SERVICE)).removeView(_panel);
		_panel = null;
	}

	private String readGuide() throws IOException {
		try (InputStream in = getAssets().open(GUIDE)) {
			ByteArrayOutputStream out = new ByteArrayOutputStream();
			byte[] buffer = new byte[16384];
			for (int n; (n = in.read(buffer)) > 0;)
				out.write(buffer, 0, n);
			return out.toString("UTF-8");
		}
	}

	private Notification makeNotification() {
		Notification.Builder builder;
		if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O) {
			NotificationManager manager = (NotificationManager)getSystemService(NOTIFICATION_SERVICE);
			manager.createNotificationChannel(new NotificationChannel(CHANNEL, "Game guide", NotificationManager.IMPORTANCE_LOW));
			builder = new Notification.Builder(this, CHANNEL);
		} else {
			builder = new Notification.Builder(this);
		}
		return builder.setSmallIcon(R.drawable.ic_action_gamepad)
			.setContentTitle("The Castlevania guide is on")
			.setOngoing(true)
			.build();
	}
}
