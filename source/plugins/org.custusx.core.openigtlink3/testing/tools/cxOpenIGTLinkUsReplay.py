#!/usr/bin/env python3
"""Replay a CustusX US acquisition as an OpenIGTLink server, for repeatable video receive tests.

Sends IMAGE messages (OpenIGTLink header version 2) with the probe definition and
scanner timestamp as metadata, the same keys CustusX's OpenIGTLink video source reads.
Optionally also sends the recorded tool positions as TRANSFORM messages.

Example, 45 fps RGB BK images to CustusX connecting to port 18944:
    python3 cxOpenIGTLinkUsReplay.py <path to US_Acq/US-Acq_xx folder> --fps 45 --rgb

Uses only the Python standard library. The CRC64 of each message is computed with
libOpenIGTLink if found (--igtl-lib), otherwise it is sent as 0, which is fine
for receivers that don't check the CRC (CustusX after v26.09).
"""

import argparse
import bisect
import ctypes
import glob
import math
import os
import re
import socket
import struct
import sys
import threading
import time
import xml.etree.ElementTree as ElementTree
import zlib

HEADER_FORMAT = '>H12s20sQQQ'
HEADER_VERSION = 2
EXTENDED_HEADER_SIZE = 12
IMAGE_HEADER_VERSION = 1
SCALAR_TYPE_UINT8 = 3
ENDIAN_LITTLE = 2
COORD_RAS = 1
ENCODING_US_ASCII = 3
SECTOR = 1
LINEAR = 2


class Crc64:
	"""CRC64 as in OpenIGTLink, computed by libOpenIGTLink when available."""

	def __init__(self, libraryPath):
		self.function = None
		if libraryPath and os.path.exists(libraryPath):
			library = ctypes.CDLL(libraryPath)
			self.function = library.crc64
			self.function.restype = ctypes.c_uint64
			self.function.argtypes = [ctypes.c_char_p, ctypes.c_uint64, ctypes.c_uint64]

	def available(self):
		return self.function is not None

	def compute(self, data, crc=0):
		retval = 0
		if self.function:
			retval = self.function(data if isinstance(data, bytes) else bytes(data), len(data), crc)
		return retval


def defaultIgtlLibrary():
	scriptDir = os.path.dirname(os.path.abspath(__file__))
	rootDir = os.path.abspath(os.path.join(scriptDir, '../../../../../../..'))
	candidates = glob.glob(os.path.join(rootDir, 'OpenIGTLink', 'build_*', 'bin', 'libOpenIGTLink.so'))
	candidates += glob.glob(os.path.join(rootDir, 'OpenIGTLink', 'build_*', 'bin', '*', 'OpenIGTLink.dll'))
	return sorted(candidates)[-1] if candidates else ''


def readMhdHeader(path):
	retval = {}
	with open(path) as file:
		for line in file:
			if '=' in line:
				key, value = line.split('=', 1)
				retval[key.strip()] = value.strip()
	return retval


def readFrame(mhdPath):
	"""Returns (width, height, components, pixel bytes) of a 2D uchar MHD frame."""
	header = readMhdHeader(mhdPath)
	if header.get('ElementType') != 'MET_UCHAR':
		raise ValueError('%s: only MET_UCHAR is supported, got %s' % (mhdPath, header.get('ElementType')))
	width, height = [int(v) for v in header['DimSize'].split()[:2]]
	components = int(header.get('ElementNumberOfChannels', '1'))
	dataPath = os.path.join(os.path.dirname(mhdPath), header['ElementDataFile'])
	with open(dataPath, 'rb') as file:
		data = file.read()
	if header.get('CompressedData', 'False') == 'True':
		data = zlib.decompress(data)
	expected = width * height * components
	if len(data) != expected:
		raise ValueError('%s: expected %d bytes, got %d' % (mhdPath, expected, len(data)))
	return width, height, components, data


def grayToRgb(data):
	retval = bytearray(len(data) * 3)
	retval[0::3] = data
	retval[1::3] = data
	retval[2::3] = data
	return bytes(retval)


def frameNumber(path):
	match = re.search(r'_(\d+)\.mhd$', path)
	return int(match.group(1)) if match else -1


def findFrames(folder):
	frames = [path for path in glob.glob(os.path.join(folder, '*.mhd')) if frameNumber(path) >= 0]
	return sorted(frames, key=frameNumber)


def readProbeMetaData(folder):
	"""The probe definition from the recording's probedata.xml, as CustusX OpenIGTLink metadata."""
	paths = glob.glob(os.path.join(folder, '*.probedata.xml'))
	if not paths:
		raise ValueError('No *.probedata.xml in %s' % folder)
	root = ElementTree.parse(paths[0]).getroot()
	configuration = root.find('configuration')
	image = configuration.find('image')
	probeType = int(configuration.get('type'))
	width = float(configuration.get('width'))
	spacing = image.get('spacing').split()
	origin = image.get('origin_p').split()
	clipRect = image.get('clipRect_p').split()
	angles = '%g %g' % (-width / 2, width / 2) if probeType == SECTOR else '0 0'
	retval = {
		'ProbeType': str(probeType),
		'Origin': ' '.join(origin[:3]),
		'Angles': angles,
		'BoundingBox': ' '.join(clipRect[:4]),
		'Depths': '%s %s' % (configuration.get('depthStart'), configuration.get('depthEnd')),
		'LinearWidth': str(width) if probeType == LINEAR else '0',
		'SpacingX': spacing[0],
		'SpacingY': spacing[1],
		'SpacingZ': spacing[2] if len(spacing) > 2 else '1',
	}
	return retval


def readNumbers(folder, pattern):
	paths = glob.glob(os.path.join(folder, pattern))
	retval = []
	if paths:
		with open(paths[0]) as file:
			retval = [float(v) for v in file.read().split()]
	return retval


def readToolPositions(folder, frameCount):
	"""The recorded 3x4 tool matrix closest in time to each frame, as 12 row-major values.

	Frames and tool positions are matched by the .fts and .tts timestamps. Without
	them, the positions are used in the order they were recorded."""
	values = readNumbers(folder, '*.tp')
	positions = [values[i:i + 12] for i in range(0, len(values) - 11, 12)]
	toolTimes = readNumbers(folder, '*.tts')
	frameTimes = readNumbers(folder, '*.fts')
	retval = []
	if positions and len(toolTimes) == len(positions) and len(frameTimes) >= frameCount:
		for frameTime in frameTimes[:frameCount]:
			index = bisect.bisect_left(toolTimes, frameTime)
			if index > 0 and (index == len(toolTimes) or frameTime - toolTimes[index - 1] < toolTimes[index] - frameTime):
				index -= 1
			retval.append(positions[index])
	elif positions:
		print('No matching .fts/.tts timestamps: tool positions are sent in recorded order')
		retval = [positions[i % len(positions)] for i in range(frameCount)]
	return retval


def packMetaData(metaData):
	keys = sorted(metaData.keys())
	header = struct.pack('>H', len(keys))
	body = b''
	for key in keys:
		value = metaData[key].encode('ascii')
		header += struct.pack('>HHI', len(key), ENCODING_US_ASCII, len(value))
		body += key.encode('ascii') + value
	return header, body


def igtlTimestamp(seconds):
	whole = int(seconds)
	fraction = int((seconds - whole) * (1 << 32)) & 0xFFFFFFFF
	return (whole << 32) | fraction


def packMessage(messageType, deviceName, timestampSec, content, metaData, crc, messageId):
	"""An OpenIGTLink version 2 message, as parts to send in order."""
	metaHeader, metaBody = packMetaData(metaData)
	extendedHeader = struct.pack('>HHII', EXTENDED_HEADER_SIZE, len(metaHeader), len(metaBody), messageId)
	bodySize = EXTENDED_HEADER_SIZE + len(content) + len(metaHeader) + len(metaBody)
	checksum = 0
	if crc.available():
		checksum = crc.compute(metaHeader + metaBody, crc.compute(content, crc.compute(extendedHeader)))
	header = struct.pack(HEADER_FORMAT, HEADER_VERSION, messageType.encode('ascii'), deviceName.encode('ascii'),
						 igtlTimestamp(timestampSec), bodySize, checksum)
	return header, extendedHeader, content, metaHeader + metaBody


def imageContent(width, height, components, spacing, pixels):
	matrix = [spacing[0], 0, 0, 0, spacing[1], 0, 0, 0, spacing[2], 0, 0, 0]
	header = struct.pack('>HBBBB3H12f3H3H', IMAGE_HEADER_VERSION, components, SCALAR_TYPE_UINT8, ENDIAN_LITTLE,
						 COORD_RAS, width, height, 1, *matrix, 0, 0, 0, width, height, 1)
	return header + pixels


def transformContent(rowMajor3x4):
	m = rowMajor3x4
	columnMajor = [m[0], m[4], m[8], m[1], m[5], m[9], m[2], m[6], m[10], m[3], m[7], m[11]]
	return struct.pack('>12f', *columnMajor)


def loadFrames(folder, rgb, maxFrames):
	paths = findFrames(folder)
	if maxFrames > 0:
		paths = paths[:maxFrames]
	if not paths:
		raise ValueError('No numbered *_N.mhd frames in %s' % folder)
	retval = []
	for path in paths:
		width, height, components, pixels = readFrame(path)
		if rgb and components == 1:
			pixels = grayToRgb(pixels)
			components = 3
		retval.append((width, height, components, pixels))
	return retval


def drainSocket(connection, stopEvent):
	"""Reads and discards what the client sends, so it never blocks on a full socket."""
	try:
		while connection.recv(65536):
			pass
	except OSError:
		pass
	stopEvent.set()


class Statistics:
	def __init__(self):
		self.reset(time.time())

	def reset(self, now):
		self.start = now
		self.images = 0
		self.transforms = 0
		self.late = 0
		self.maxSendMs = 0.0

	def report(self, now, total):
		elapsed = now - self.start
		print('%6d images: %.1f images/s, %.1f transforms/s, max send %.1f ms, %d images late'
			  % (total, self.images / elapsed, self.transforms / elapsed, self.maxSendMs, self.late), flush=True)
		self.reset(now)


def serveClient(connection, args, contents, metaData, toolPositions, crc):
	stopEvent = threading.Event()
	drainer = threading.Thread(target=drainSocket, args=(connection, stopEvent), daemon=True)
	drainer.start()
	interval = 1.0 / args.fps
	nextTime = time.time()
	statistics = Statistics()
	index = 0
	messageId = 0
	try:
		while not stopEvent.is_set() and (args.count <= 0 or index < args.count):
			now = time.time()
			if now < nextTime:
				time.sleep(nextTime - now)
			elif now - nextTime > interval:
				statistics.late += int((now - nextTime) / interval)
				nextTime = now
			timestamp = time.time()
			frameIndex = index % len(contents)
			imageMetaData = dict(metaData)
			imageMetaData['ScannerTimestamp'] = '%d' % int(timestamp * 1000)
			parts = packMessage('IMAGE', args.device, timestamp, contents[frameIndex], imageMetaData, crc, messageId)
			sendStart = time.time()
			for part in parts:
				connection.sendall(part)
			statistics.maxSendMs = max(statistics.maxSendMs, (time.time() - sendStart) * 1000)
			statistics.images += 1
			messageId += 1
			if toolPositions:
				transform = transformContent(toolPositions[frameIndex])
				for part in packMessage('TRANSFORM', args.tool_device, timestamp, transform, {}, crc, messageId):
					connection.sendall(part)
				statistics.transforms += 1
				messageId += 1
			index += 1
			nextTime += interval
			if time.time() - statistics.start >= args.report_interval:
				statistics.report(time.time(), index)
	except OSError:
		pass
	stopEvent.set()
	try:
		connection.shutdown(socket.SHUT_RDWR)
	except OSError:
		pass
	drainer.join()
	print('Client disconnected after %d images' % index, flush=True)


def positiveFloat(text):
	retval = float(text)
	if not (math.isfinite(retval) and retval > 0):
		raise argparse.ArgumentTypeError('must be a finite number larger than 0: %s' % text)
	return retval


def parseArguments():
	parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
	parser.add_argument('folder', help='US acquisition folder with numbered *_N.mhd frames and a *.probedata.xml')
	parser.add_argument('--port', type=int, default=18944, help='server port (default 18944)')
	parser.add_argument('--fps', type=positiveFloat, default=45, help='images per second (default 45)')
	parser.add_argument('--rgb', action='store_true', help='send grayscale frames as RGB, like a color BK stream')
	parser.add_argument('--device', default='BK', help='image device name, used as the video source uid (default BK)')
	parser.add_argument('--tool-device', default='', help='also send the recorded tool positions as TRANSFORM messages with this device name')
	parser.add_argument('--count', type=int, default=0, help='images to send per connection, 0 for no limit (default)')
	parser.add_argument('--max-frames', type=int, default=0, help='frames to load from the recording, 0 for all (default)')
	parser.add_argument('--report-interval', type=float, default=1.0, help='seconds between statistics lines (default 1)')
	parser.add_argument('--igtl-lib', default=defaultIgtlLibrary(), help='libOpenIGTLink, for the CRC64 (default: from the build tree)')
	return parser.parse_args()


def main():
	args = parseArguments()
	crc = Crc64(args.igtl_lib)
	if crc.available():
		print('CRC64 from %s' % args.igtl_lib)
	else:
		print('libOpenIGTLink not found: sending CRC 0, so receivers that check the CRC will drop the messages')
	metaData = readProbeMetaData(args.folder)
	spacing = [float(metaData['SpacingX']), float(metaData['SpacingY']), float(metaData['SpacingZ'])]
	frames = loadFrames(args.folder, args.rgb, args.max_frames)
	width, height, components, pixels = frames[0]
	print('Loaded %d frames of %dx%dx%d (%.2f MB each) from %s'
		  % (len(frames), width, height, components, len(pixels) / 1e6, args.folder))
	contents = [imageContent(w, h, c, spacing, p) for w, h, c, p in frames]
	toolPositions = readToolPositions(args.folder, len(contents)) if args.tool_device else []
	if args.tool_device:
		print('Sending %d tool positions as %s' % (len(toolPositions), args.tool_device))
	server = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
	server.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
	server.bind(('', args.port))
	server.listen(1)
	print('Waiting for a client on port %d, sending %g images/s' % (args.port, args.fps), flush=True)
	try:
		while True:
			connection, address = server.accept()
			connection.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
			print('Client connected from %s:%d' % address, flush=True)
			serveClient(connection, args, contents, metaData, toolPositions, crc)
			connection.close()
	except KeyboardInterrupt:
		pass
	server.close()


if __name__ == '__main__':
	main()
