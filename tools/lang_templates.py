"""The lists of texts the Android launcher saves for translators (the PC launcher makes its own): lang_template.txt (the launcher's texts,
from the Java sources: every string that has a line in lang/hu.txt) and lang_template_game.txt (the port's messages, game_messages[] in
src/launcher.c; the credits come from the game's data, so only the PC launcher can list them).
Usage: lang_templates.py <output folder>"""
import glob
import os
import re
import sys

R = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
out = sys.argv[1]


def write(name, kind, keys):
    with open(os.path.join(out, name), 'w', encoding='utf-8', newline='\r\n') as f:
        f.write('# texts: %s\n# Write the translations after the arrows, save it as UTF-8, name it after the language (de-%s.txt, fr-%s.txt ...)\n'
                '# and load it with the launcher\'s button. A line without a translation stays English.\nlanguage => \n\n' % (kind, kind, kind))
        for k in dict.fromkeys(keys):
            f.write(k + ' => \n')


translated = [l.split('=>')[0].strip() for l in open(os.path.join(R, 'lang', 'hu.txt'), encoding='utf-8') if '=>' in l and l[0] != '#']
src = ''.join(open(f, encoding='utf-8').read() for f in glob.glob(os.path.join(R, 'android/app/java/org/**/*.java'), recursive=True))
used = [s for s in re.findall(r'"((?:[^"\\]|\\.)*)"', src) if s in translated]
write('lang_template.txt', 'launcher', [k for k in translated if k in used and k != 'language'])

c = open(os.path.join(R, 'src', 'launcher.c'), encoding='utf-8').read()
game = re.findall(r'"([^"]+)"', c[c.index('game_messages[] = {'):].split('};')[0])
write('lang_template_game.txt', 'game', game)
