package org.scummvm.scummvm;

import android.util.Log;

import java.io.BufferedInputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.net.Inet4Address;
import java.net.InetAddress;
import java.net.InetSocketAddress;
import java.net.NetworkInterface;
import java.net.ServerSocket;
import java.net.Socket;
import java.security.SecureRandom;
import java.util.ArrayList;
import java.util.Collections;
import java.util.HashMap;
import java.util.HashSet;
import java.util.List;
import java.util.Locale;
import java.util.Map;
import java.util.Set;

/**
 * A small web server for the local network, for a dialog that shares
 * something with a phone or computer. It runs only while that dialog is open.
 *
 * Everything is under http://&lt;address&gt;:&lt;port&gt;/&lt;code&gt;, where the code is a
 * random number shown only on the TV, so other devices on the network can't
 * use it without the code. A device that tries too many wrong codes is
 * refused, so the code can't be found by trying them all.
 */
abstract class LocalWebServer {
	private static final int PREFERRED_PORT = 8080;
	private static final int MAX_HEADER_BYTES = 16 * 1024;
	/** Wrong codes one device may try before it's refused */
	private static final int MAX_MISSES_PER_ADDRESS = 10;
	/** Wrong codes from all devices together before every device is refused */
	private static final int MAX_MISSES = 50;
	/** How long stop() waits for requests to wind down */
	private static final long STOP_WAIT_MS = 10 * 1000;

	private final String _code = String.format(Locale.ROOT, "%04d", new SecureRandom().nextInt(10000));
	private ServerSocket _server;
	private volatile boolean _running;

	// Guarded by _lock
	private final Object _lock = new Object();
	private final Set<Socket> _sockets = new HashSet<>();
	private final Set<Thread> _threads = new HashSet<>();
	private final Map<InetAddress, Integer> _misses = new HashMap<>();
	private int _totalMisses;

	/**
	 * Answers a request that has the right code. path is what follows the
	 * code: empty, or starting with a slash. Called on a thread of its own.
	 */
	protected abstract void serve(Socket socket, InputStream in, OutputStream out, String method, String path,
		String query, Map<String, String> headers) throws IOException;

	/** The start of every path: a slash and the code */
	protected String basePath() {
		return "/" + _code;
	}

	protected boolean isRunning() {
		return _running;
	}

	void start() throws IOException {
		_server = new ServerSocket();
		_server.setReuseAddress(true);
		try {
			_server.bind(new InetSocketAddress(PREFERRED_PORT));
		} catch (IOException e) {
			_server.close();
			_server = new ServerSocket();
			_server.bind(new InetSocketAddress(0));
		}
		_running = true;

		Thread acceptThread = new Thread(new Runnable() {
			public void run() {
				acceptLoop();
			}
		}, "LocalWebServer");
		acceptThread.setDaemon(true);
		acceptThread.start();
	}

	/**
	 * Stops the server and anything still arriving, and waits for the
	 * requests to clean up after themselves, so nothing is still running once
	 * this returns.
	 */
	void stop() {
		_running = false;
		try {
			if (_server != null) {
				_server.close();
			}
		} catch (IOException ignored) {
		}
		List<Thread> threads;
		synchronized (_lock) {
			for (Socket s : _sockets) {
				closeQuietly(s);
			}
			threads = new ArrayList<>(_threads);
		}
		long deadline = System.currentTimeMillis() + STOP_WAIT_MS;
		for (Thread t : threads) {
			long left = deadline - System.currentTimeMillis();
			if (left <= 0) {
				Log.w(ScummVM.LOG_TAG, "LocalWebServer: requests are still running after stop");
				break;
			}
			try {
				t.join(left);
			} catch (InterruptedException e) {
				Thread.currentThread().interrupt();
				break;
			}
		}
	}

	/** The address to open on the other device, or null when the TV has no network address */
	String getUrl() {
		String host = findLocalAddress();
		if (host == null || _server == null) {
			return null;
		}
		return "http://" + host + ":" + _server.getLocalPort() + "/" + _code;
	}

	private static String findLocalAddress() {
		String fallback = null;
		try {
			for (NetworkInterface ni : Collections.list(NetworkInterface.getNetworkInterfaces())) {
				if (!ni.isUp() || ni.isLoopback() || ni.isVirtual()) {
					continue;
				}
				for (InetAddress addr : Collections.list(ni.getInetAddresses())) {
					if (!(addr instanceof Inet4Address) || addr.isLoopbackAddress()) {
						continue;
					}
					if (addr.isSiteLocalAddress()) {
						return addr.getHostAddress();
					}
					if (fallback == null) {
						fallback = addr.getHostAddress();
					}
				}
			}
		} catch (Exception e) {
			Log.w(ScummVM.LOG_TAG, "LocalWebServer: can't list network interfaces", e);
		}
		return fallback;
	}

	private void acceptLoop() {
		while (_running) {
			final Socket socket;
			try {
				socket = _server.accept();
			} catch (IOException e) {
				break;
			}
			Thread t = new Thread(new Runnable() {
				public void run() {
					try {
						handle(socket);
					} catch (Exception e) {
						Log.w(ScummVM.LOG_TAG, "LocalWebServer: request failed", e);
					} finally {
						closeQuietly(socket);
						synchronized (_lock) {
							_sockets.remove(socket);
							_threads.remove(Thread.currentThread());
						}
					}
				}
			}, "LocalWebServer-request");
			t.setDaemon(true);
			synchronized (_lock) {
				if (!_running) {
					closeQuietly(socket);
					break;
				}
				_sockets.add(socket);
				_threads.add(t);
			}
			t.start();
		}
	}

	private void handle(Socket socket) throws IOException {
		socket.setSoTimeout(60 * 1000);
		InputStream in = new BufferedInputStream(socket.getInputStream());
		OutputStream out = socket.getOutputStream();

		String requestLine = readLine(in);
		if (requestLine == null) {
			return;
		}
		String[] parts = requestLine.split(" ");
		if (parts.length < 2) {
			respond(out, 400, "text/plain", "Bad request");
			return;
		}
		String method = parts[0];
		String target = parts[1];

		Map<String, String> headers = new HashMap<>();
		int headerBytes = requestLine.length();
		String line;
		while ((line = readLine(in)) != null && !line.isEmpty()) {
			headerBytes += line.length();
			if (headerBytes > MAX_HEADER_BYTES) {
				respond(out, 431, "text/plain", "Headers too large");
				return;
			}
			int colon = line.indexOf(':');
			if (colon > 0) {
				headers.put(line.substring(0, colon).trim().toLowerCase(Locale.ROOT), line.substring(colon + 1).trim());
			}
		}

		String query = null;
		int q = target.indexOf('?');
		if (q >= 0) {
			query = target.substring(q + 1);
			target = target.substring(0, q);
		}

		InetAddress from = socket.getInetAddress();
		if (isRefused(from)) {
			respond(out, 403, "text/plain; charset=utf-8", "Too many wrong addresses were tried. "
				+ "Close the window on the TV and open it again for a new address.");
			return;
		}
		String first = target.startsWith("/") ? target.substring(1) : target;
		int slash = first.indexOf('/');
		if (slash >= 0) {
			first = first.substring(0, slash);
		}
		if (!first.equals(_code)) {
			// Only a number can be a guess at the code; a browser's own
			// requests, such as /favicon.ico, aren't counted
			if (!first.isEmpty() && first.matches("[0-9]+")) {
				countMiss(from);
			}
			respond(out, 404, "text/plain", "Not found");
			return;
		}

		serve(socket, in, out, method, target.substring(1 + _code.length()), query, headers);
	}

	private boolean isRefused(InetAddress from) {
		synchronized (_lock) {
			Integer misses = _misses.get(from);
			return _totalMisses >= MAX_MISSES || (misses != null && misses >= MAX_MISSES_PER_ADDRESS);
		}
	}

	private void countMiss(InetAddress from) {
		synchronized (_lock) {
			Integer misses = _misses.get(from);
			_misses.put(from, misses == null ? 1 : misses + 1);
			_totalMisses++;
			if (_totalMisses == MAX_MISSES) {
				Log.w(ScummVM.LOG_TAG, "LocalWebServer: too many wrong codes; refusing every device");
			}
		}
	}

	protected static void respond(OutputStream out, int status, String type, String body) throws IOException {
		respond(out, status, type, body.getBytes("UTF-8"));
	}

	protected static void respond(OutputStream out, int status, String type, byte[] bytes) throws IOException {
		String head = "HTTP/1.1 " + status + " " + reason(status) + "\r\n"
			+ "Content-Type: " + type + "\r\n"
			+ "Content-Length: " + bytes.length + "\r\n"
			+ "Cache-Control: no-store\r\n"
			+ "Connection: close\r\n\r\n";
		out.write(head.getBytes("US-ASCII"));
		out.write(bytes);
		out.flush();
	}

	private static String reason(int status) {
		switch (status) {
		case 200: return "OK";
		case 400: return "Bad Request";
		case 403: return "Forbidden";
		case 404: return "Not Found";
		case 405: return "Method Not Allowed";
		case 411: return "Length Required";
		case 422: return "Unprocessable Entity";
		case 431: return "Request Header Fields Too Large";
		case 500: return "Internal Server Error";
		case 507: return "Insufficient Storage";
		default: return "Error";
		}
	}

	/** Reads one CRLF-terminated ASCII line, or null at the end of the stream */
	private static String readLine(InputStream in) throws IOException {
		StringBuilder sb = new StringBuilder();
		int c;
		while ((c = in.read()) >= 0) {
			if (c == '\n') {
				int len = sb.length();
				if (len > 0 && sb.charAt(len - 1) == '\r') {
					sb.setLength(len - 1);
				}
				return sb.toString();
			}
			if (sb.length() >= MAX_HEADER_BYTES) {
				throw new IOException("Line too long");
			}
			sb.append((char) c);
		}
		return sb.length() > 0 ? sb.toString() : null;
	}

	private static void closeQuietly(Socket c) {
		try {
			c.close();
		} catch (IOException ignored) {
		}
	}

}
