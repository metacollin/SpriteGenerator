# Reference dumper: runs the ORIGINAL GDScript generator headlessly and writes
# results that the C++ port is checked against (Godot 3.5.x headless build).
#
#   godot --no-window --path <repo> -s res://cpp/tests/godot/reference.gd -- \
#       sprites <out.txt> [hex]
#   godot --no-window --path <repo> -s res://cpp/tests/godot/reference.gd -- \
#       noise <out.txt>
#
# "sprites" output, one line per case (tab separated):
#   seed width height outline name layers fnv32 [hexpixels]
# where layers is "lifetime:eye,lifetime:eye,..." in draw order and fnv32 is a
# 32-bit FNV-1a hash of the (width+2)x(height+2) RGBA8 export image.
extends SceneTree

const CASES_SIZES = [
	[45, 45, true], [45, 45, false], [10, 10, true], [128, 128, true],
	[20, 60, true], [64, 32, false], [33, 17, true], [11, 90, true],
]
const SEEDS = [0, 1, 2, 3, 42, 1337, 65535, 123456789, 2147483647, 2147483648,
	3000000000, 4294967295]

var done = false

func _idle(_delta):
	if done:
		return false
	done = true
	var args = OS.get_cmdline_args()
	var user = []
	var seen = false
	for a in args:
		if seen:
			user.append(a)
		elif a == "--":
			seen = true
	if user.size() < 2:
		printerr("usage: -- sprites|noise <out> [hex]")
		quit(1)
		return true
	if user[0] == "noise":
		_dump_noise(user[1])
	else:
		_dump_sprites(user[1], user.size() > 2 and user[2] == "hex")
	quit(0)
	return true

func _dump_noise(path):
	var f = File.new()
	f.open(path, File.WRITE)
	var configs = [[5, 30.0, 0.4, 3.0], [3, 40.0, 0.4, 3.0], [3, 64.0, 0.5, 2.0]]
	for s in [0, 7, 123456, -5, 2147483647, -2147483648]:
		for cfg in configs:
			var nz = OpenSimplexNoise.new()
			nz.octaves = cfg[0]
			nz.period = cfg[1]
			nz.persistence = cfg[2]
			nz.lacunarity = cfg[3]
			nz.seed = s
			var buf = StreamPeerBuffer.new()
			for y in range(-3, 140):
				for x in range(-3, 70):
					buf.put_float(nz.get_noise_2d(x, y))
			# fractional coordinates as well
			for i in range(0, 2000):
				buf.put_float(nz.get_noise_2d(i * 0.173 - 50.0, i * 0.291 - 70.0))
			f.store_line("%d\t%d\t%s" % [s, cfg[0], buf.data_array.hex_encode()])
	f.close()

func _fnv(bytes):
	var h = 2166136261
	for b in bytes:
		h = ((h ^ b) * 16777619) & 0xFFFFFFFF
	return h

func _to8(v):
	return int(round(clamp(v, 0.0, 1.0) * 255.0))

func _dump_sprites(path, with_hex):
	var gen = load("res://Generator/SpriteGenerator.gd").new()
	var namegen = load("res://Generator/NameGenerator.gd").new()
	var gd_scene = load("res://Generator/GroupDrawer.tscn")
	var f = File.new()
	f.open(path, File.WRITE)
	for cs in CASES_SIZES:
		for sd in SEEDS:
			var w = cs[0]
			var h = cs[1]
			var outline = cs[2]
			# Same call sequence as GUI.gd: generate, then name from the same RNG.
			var sprite = gen.get_sprite(sd, Vector2(w, h), 12, outline)
			var nm = namegen.get_name()
			# Same setup as GUI.gd's PNG export (pixel perfect, no movement).
			var gd = gd_scene.instance()
			gd.groups = sprite.groups
			gd.negative_groups = sprite.negative_groups
			gd.draw_size = 1
			gd.disable_movement()
			get_root().add_child(gd)

			var iw = w + 2
			var ih = h + 2
			var px = PoolByteArray()
			px.resize(iw * ih * 4)
			for i in range(iw * ih * 4):
				px[i] = 0
			var layers = []
			# Mirrors CellDrawer._draw(), children drawn in tree order.
			for child in gd.get_children():
				layers.append("%d:%d" % [int(child.lifetime), 1 if child.is_eye else 0])
				var cells = child.cells
				var average = Vector2()
				var size = 0
				var eye_cutoff = 0.0
				if child.is_eye:
					for c in cells:
						size += 1
						average += c.position
					eye_cutoff = sqrt(float(size)) * 0.3
				average = average / cells.size()
				for c in cells:
					var col = c.color
					if child.is_eye && average.distance_to(c.position) < eye_cutoff:
						col = col.darkened(0.85)
					var x = int(c.position.x) + 1
					var y = int(c.position.y) + 1
					var o = (y * iw + x) * 4
					px[o] = _to8(col.r)
					px[o + 1] = _to8(col.g)
					px[o + 2] = _to8(col.b)
					px[o + 3] = _to8(col.a)
			var line = "%d\t%d\t%d\t%d\t%s\t%s\t%08x" % [sd, w, h, 1 if outline else 0, nm, PoolStringArray(layers).join(","), _fnv(px)]
			if with_hex:
				line += "\t" + px.hex_encode()
			f.store_line(line)
			get_root().remove_child(gd)
			gd.free()
			sprite.free()
	f.close()
