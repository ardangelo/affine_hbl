"""Pack exact software-sampled frames for Blender and a quick comparison."""
from variant import mode, out
import hashlib
from PIL import Image

frames = []
for i in range(45):
    im = Image.frombytes('RGBA',(240,160),(out/f'step{i:02}.rgba').read_bytes()).convert('RGB')
    im.save(out/f'step{i:02}.png')
    frames.append(im)
assert len({im.tobytes() for im in frames[12:29]}) == 17
sheet = Image.new('RGB',(732,492),'#151a26')
for i,k in enumerate((0,12,14,17,20,23,26,28,44)):
    sheet.paste(frames[k],(2+244*(i%3),2+164*(i//3)))
sheet.save(out/'review.png')
# Associate the hardware replay with the rendered content, even when a
# subsequent native rebuild rewrites the same files at a later timestamp.
digest = hashlib.sha256()
for hand in (('',) if mode == 'dual' else ('', 'left-')):
    for lens in ('step','wide'):
        for i in range(45):
            digest.update((out/f'{hand}{lens}{i:02}.rgba').read_bytes())
(out/'study.txt').write_text(digest.hexdigest())
