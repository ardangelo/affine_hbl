"""Assemble integer-scale contact sheets of the mGBA screenshots with ImageMagick."""
from pathlib import Path
import subprocess as sp
import sys


source = Path('build/review')
out = Path(sys.argv[1]) if len(sys.argv)>1 else Path('build/boards')
out.mkdir(parents=True, exist_ok=True)
font = sp.check_output(['fc-match','-f','%{file}','Liberation Sans:style=Bold'],text=True)
bg, bright, accent = '#10141e', '#eeeeef', '#60e1d2'


def board(name, title, columns, rows):
    width = 492 * len(columns)
    def label(w, h, size, text, color):
        return ['(', '-size', f'{w}x{h}', '-font', font, '-pointsize', str(size),
                '-fill', color, '-gravity', 'center', 'label:'+text, ')']
    cmd = ['magick', '-background', bg, '-filter', 'point']
    cmd += label(width, 52, 26, title, bright)
    if columns[0]:
        cmd += ['(']
        for col in columns:
            cmd += label(492, 32, 18, col, accent)
        cmd += ['+append', ')']
    for row in rows:
        assert len(row)==len(columns)
        cmd += ['(']
        for run, frame, caption in row:
            shot = source / run / f'{frame:04}.png'
            assert shot.is_file(), shot
            cmd += ['(', '(', str(shot), '-sample', '480x320', '-bordercolor', bg, '-border', '6x2', ')']
            cmd += label(492, 32, 17, f'{caption}   /   {frame:03}', bright)
            cmd += ['-append', ')']
        cmd += ['+append', ')']
    cmd += ['-append', str(out / (name+'.png'))]
    sp.run(cmd, check=True)


weapons = ('pistol', 'rifle', 'shotgun')
board('weapons', 'Sight alignment   /   All three weapons', ['LEFT', 'CENTER', 'RIGHT'],
      [[(gun, f, gun.title()) for f in (46, 24, 135)] for gun in weapons])
board('comparison', 'Left shoulder   /   Identical inputs', ['PREVIOUS BUILD', 'REVISED BUILD'],
      [[(prefix+gun, 46, gun.title()) for prefix in ('old-', '')] for gun in weapons])
board('transition', 'Changing shoulders   /   Nine consecutive frames', ['']*3,
      [[('pistol', i+j, 'Pistol') for j in range(3)] for i in (32,35,38)])
board('cover', 'Sight lines   /   Cover and crossfire', ['']*2,
      [[('rails', 48, 'Left on the rail'), ('rails', 134, 'Right on the rail')],
       [('gallery', 252, 'Near guard'), ('gallery', 296, 'Far guard')],
       [('vertical', 37, 'High aim'), ('vertical', 81, 'Low aim')]])
