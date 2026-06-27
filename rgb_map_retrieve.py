import unreal
import struct
import zlib
import time

def write_png_chunk(file, chunk_type, chunk_data):
	file.write(struct.pack('>I', len(chunk_data)))
	file.write(chunk_type)
	file.write(chunk_data)
	crc = zlib.crc32(chunk_type)
	crc = zlib.crc32(chunk_data, crc)
	file.write(struct.pack('>I', crc & 0xffffffff))

def write_24bit_rgb_png(file_path, rgb_data, width, height):
	print("Saving 24-bit RGB PNG: %dx%d..." % (width, height))
	with open(file_path, 'wb') as f:
		f.write(b'\x89PNG\r\n\x1a\n')
		ihdr_data = struct.pack('>IIBBBBB', width, height, 8, 2, 0, 0, 0)
		write_png_chunk(f, b'IHDR', ihdr_data)
		raw_data = bytearray()
		for y in range(height):
			raw_data.append(0)
			for x in range(width):
				idx = y * width + x
				color = rgb_data[idx]
				if hasattr(color, 'r'):
					raw_data.extend(struct.pack('BBB', int(color.r), int(color.g), int(color.b)))
				else:
					raw_data.extend(struct.pack('BBB', color[0], color[1], color[2]))
		compressed_data = zlib.compress(bytes(raw_data))
		write_png_chunk(f, b'IDAT', compressed_data)
		write_png_chunk(f, b'IEND', b'')
	print("PNG saved successfully to: %s" % file_path)

def main():
	resolution_x = 4097
	resolution_y = 4097
	output_path = "D:/uestuff/UnrealLandscape/rgb_map_24bit.png"
	print("Polling for completion...")
	while not unreal.LevelRGBMapGeneratorBPLibrary.is_rgb_map_generation_complete():
		time.sleep(0.5)
		print(".", end="", flush=True)
	print("\nGeneration complete! Retrieving data...")
	rgb_data = unreal.LevelRGBMapGeneratorBPLibrary.get_generated_rgb_map_data()
	if len(rgb_data) > 0:
		print("Retrieved %d color pixels" % len(rgb_data))
		write_24bit_rgb_png(output_path, rgb_data, resolution_x, resolution_y)
	else:
		print("ERROR: No RGB data received!")

if __name__ == "__main__":
	main()