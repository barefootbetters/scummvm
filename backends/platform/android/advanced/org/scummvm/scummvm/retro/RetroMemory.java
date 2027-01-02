package org.scummvm.scummvm.retro;

import java.io.IOException;
import java.net.DatagramPacket;
import java.net.DatagramSocket;
import java.net.InetAddress;
import java.nio.charset.Charset;
import java.util.Locale;

/**
 * Reads the memory of the game RetroArch is running on this device, through
 * RetroArch's network commands (network_cmd_enable in its settings file).
 * It only ever reads. RetroArch answers about one request a frame.
 */
final class RetroMemory implements AutoCloseable {
	private static final Charset ASCII = Charset.forName("US-ASCII");
	private static final String COMMAND = "READ_CORE_MEMORY";

	private final DatagramSocket _socket;
	private final byte[] _buffer = new byte[16384];

	RetroMemory(int port, int timeoutMs) throws IOException {
		_socket = new DatagramSocket();
		_socket.setSoTimeout(timeoutMs);
		_socket.connect(InetAddress.getByAddress(new byte[] { 127, 0, 0, 1 }), port);
	}

	/** Throws when there's no answer: RetroArch is closed, in the background or still loading. */
	byte[] read(int address, int length) throws IOException {
		String name = COMMAND + " " + Integer.toHexString(address);
		byte[] request = (name + " " + length).getBytes(ASCII);
		_socket.send(new DatagramPacket(request, request.length));
		// A late answer to an earlier request may come first
		for (int i = 0; i < 8; i++) {
			DatagramPacket packet = new DatagramPacket(_buffer, _buffer.length);
			_socket.receive(packet);
			String reply = new String(_buffer, 0, packet.getLength(), ASCII).trim();
			String[] parts = reply.split("\\s+");
			if (parts.length < 3 || !(parts[0] + " " + parts[1].toLowerCase(Locale.ROOT)).equals(name))
				continue;
			if (parts[2].equals("-1"))
				throw new IOException(reply);
			if (parts.length != length + 2)
				continue;
			byte[] bytes = new byte[length];
			try {
				for (int j = 0; j < length; j++)
					bytes[j] = (byte)Integer.parseInt(parts[j + 2], 16);
			} catch (NumberFormatException e) {
				throw new IOException(reply);
			}
			return bytes;
		}
		throw new IOException("no answer to " + name);
	}

	@Override
	public void close() {
		_socket.close();
	}
}
