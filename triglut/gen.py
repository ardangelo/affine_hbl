import math
import sys

# Convert BAM to float
def to_float(a):
	return float(a) / 0x10000 * math.pi * 2

# Find ideal number of fractional bits for every input in [lo, hi]
def find_fp_maxes(func, lo, hi):
	fp_maxes = {}

	for a in range(lo, hi + 1):
		fp = 0
		result = func(a)

		if result < 256:
			while round(result * (1 << fp)) < 256:
				fp += 1
			fp -= 1
		else:
			while round(result / (1 << -fp)) >= 256:
				fp -= 1

		# Update maximums
		if fp in fp_maxes:
			(old_max, count) = fp_maxes[fp]
			fp_maxes[fp] = (max(old_max, a), count + 1)
		else:
			fp_maxes[fp] = (a, 1)

	return fp_maxes

# Function output may change rapidly enough at beginning / end of range
# to make it worth generating a lookup for the shift amount to save
# branches in the general case
def trim_shifts(shifts, lo_max, hi_max):
	lo_count = 0
	lo_shifts = []
	while lo_count < lo_max:
		shift = shifts.pop(0)
		(max, count) = fp_maxes[shift]
		lo_shifts += [shift] * count
		lo_count += count

	hi_count = 0
	hi_shifts = []
	while hi_count < hi_max:
		shift = shifts.pop(-1)
		(max, count) = fp_maxes[shift]
		hi_shifts += [shift] * count
		hi_count += count

	# Shifts added in descending order, flip to ascending
	hi_shifts.reverse()

	return (shifts, lo_shifts, hi_shifts)

# Ensure trimmed shifts have same shift direction
def match_trimmed_shifts(trimmed_shifts):
	right_shift = trimmed_shifts[0] > 0
	assert(all([(shift > 0) == right_shift for shift in trimmed_shifts]))
	shift_op = '>>' if right_shift else '<<'
	return shift_op

# constexpr LUT generator
def gen_LUT_switch(fp_maxes, shifts):
	for shift in shifts:
		(max, count) = fp_maxes[shift]

		# Negative shift indicates right shift
		if shift >= 0:
			shift_op = f'* (1 << {shift:2})'
		else:
			shift_op = f'/ (1 << {-shift:2})'

		print(f'  if (a <= 0x{max:04x}) {{ return uint8_t(val {shift_op}); }}')

# Node for constructing binary tree
class Node:
	def __init__(self, val):
		self.l = None
		self.r = None
		self.v = val

# Generate a balanced tree for sorted list shifts
def balanced(shifts):
	if not shifts:
		return None
	idx = int(len(shifts) / 2)
	(max, count) = fp_maxes[shifts[idx]]
	node = Node(max)
	node.l = balanced(shifts[:idx])
	node.r = balanced(shifts[idx + 1:])
	return node

# Generate high / low shift lookup table
def gen_trimmed_lut(name, trimmed_shifts, op):
	print(f'''static constexpr auto {name} = std::array<uint8_t, 0x{len(trimmed_shifts):04x}> {{
	{",".join([str(abs(x)) for x in trimmed_shifts])} }};''')

# Generate result shift code
def gen_shift(shifts, indent):
	if not shifts:
		print('  ' * indent + '// No shifts left!')
		return
	shift = shifts.pop(0)
	print('  ' * indent + f'return val ', end='')
	print(f'>> {shift:2};' if shift >= 0 else f'<< {-shift:2};')
	return shifts

# Generate result branch code
def gen_branch(shifts, root, indent):
	print('  ' * indent + f'if (a <= 0x{root.v:04x}) {{')
	if root.l is None:
		shifts = gen_shift(shifts, indent + 1)
	else:
		gen_branch(shifts, root.l, indent + 1)
	print('  ' * indent + f'}} else {{')
	if root.r is None:
		shifts = gen_shift(shifts, indent + 1)
	else:
		gen_branch(shifts, root.r, indent + 1)
	print('  ' * indent + f'}}')

# -- Tangent

# Find fixed point maximums for tangent
tan_bam = lambda a: math.tan(to_float(a))
fp_maxes = find_fp_maxes(tan_bam, 0x1, 0x3fff)

# Tangent values start small and grow, so shifts must start big and shrink
shifts = sorted(fp_maxes.keys())
shifts.reverse()

# Generate LUT production code
if sys.argv[1] == "header":
	print('''
	struct GenTanMul {
	constexpr static auto run(uint16_t a) {
	  if (a == 0) { return uint8_t(0); }
	  auto val = double(tan(to_float(a)));''')
	gen_LUT_switch(fp_maxes, shifts)
	print('}};')
	print('using TanMulLut = LUT<GenTanMul, 0x3fff>;')

# Generate lookup code
else:
	# Tangent changes ideal shift amounts rapidly at beginning and end
	# Trim first and last few shifts to reduce number of branches
	(shifts, lo_shifts, hi_shifts) = trim_shifts(shifts, 0xa, 0xf)

	if lo_shifts:
		lo_shift_op = match_trimmed_shifts(lo_shifts)
		# Add first element to low shifts to not have to check for zero angle
		lo_shifts = [0] + lo_shifts

	if hi_shifts:
		hi_shift_op = match_trimmed_shifts(hi_shifts)

	# Angle at which high shift lookup begins
	hi_min = fp_maxes[shifts[-1]][0] + 1

	print('''
	static int32_t py_tan_mul(uint8_t const* tan_vals, uint16_t a, int32_t x) {
	auto val = x * uint32_t(tan_vals[a]);''')

	# Generate trimmed shift lookups
	if lo_shifts:
		gen_trimmed_lut('loShifts', lo_shifts, lo_shift_op)
		print(f'if (a < 0x{len(lo_shifts):04x}) {{ return val {lo_shift_op} loShifts[a]; }}')
	if hi_shifts:
		gen_trimmed_lut('hiShifts', hi_shifts, hi_shift_op)
		print(f'if (0x{hi_min:04x} <= a) {{ return val {hi_shift_op} hiShifts[a - 0x{hi_min:04x}]; }}')

	# Create branch tree from nontrimmed shifts
	root = balanced(shifts)
	gen_branch(shifts, root, 0)
	print('return 0;}')

# -- Cosine

# Find fixed point maximums for cosine
cos_bam = lambda a: math.cos(to_float(a))
fp_maxes = find_fp_maxes(cos_bam, 0x0, 0x3fff)

# Cosine values start big and shrink, so shifts must start small and grow
shifts = sorted(fp_maxes.keys())

# Generate LUT production code
if sys.argv[1] == "header":
	print('''
	struct GenCosMul {
	constexpr static auto run(uint16_t a) {
	  if (a == 0x4000) { return uint8_t(0); }
	  auto val = double(cos(to_float(a)));''')
	gen_LUT_switch(fp_maxes, shifts)
	print('}};')
	print('using CosMulLut = LUT<GenCosMul, 0x3fff>;')

# Generate lookup code
else:
	# Cosine changes ideal shift amounts rapidly at end
	# Trim last few shifts to reduce number of branches
	(shifts, lo_shifts, hi_shifts) = trim_shifts(shifts, 0x0, 0xa)

	if hi_shifts:
		hi_shift_op = match_trimmed_shifts(hi_shifts)

	# Angle at which high shift lookup begins
	hi_min = fp_maxes[shifts[-1]][0] + 1

	print('''
	static int32_t py_cos_mul(uint8_t const* cos_vals, uint16_t a, int32_t x) {
	if (a == 0x4000) { return int32_t(0); }
	auto val = x * uint32_t(cos_vals[a]);''')

	# Generate trimmed shift lookups
	if hi_shifts:
		gen_trimmed_lut('hiShifts', hi_shifts, hi_shift_op)
		print(f'if (0x{hi_min:04x} <= a) {{ return val {hi_shift_op} hiShifts[a - 0x{hi_min:04x}]; }}')

	# Create branch tree from nontrimmed shifts
	root = balanced(shifts)
	gen_branch(shifts, root, 0)
	print('return 0;}')
