import unreal

def main():
	mat_r = "terrain_pripyat_ground"
	mat_g = "terrain_pripyat_road"
	mat_b = "terrain_pripyat_dirt"
	resolution_x = 4097
	resolution_y = 4097
	unreal.LevelRGBMapGeneratorBPLibrary.create_rgb_map_from_selection_async(
		mat_r, mat_g, mat_b, resolution_x, resolution_y
	)
	print("RGB Map generation started for %s, %s, %s" % (mat_r, mat_g, mat_b))

if __name__ == "__main__":
	main()