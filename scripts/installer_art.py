from pathlib import Path
import os
import subprocess

ROOT = Path(__file__).resolve().parents[1]


def render(directory, count=1):
    directory = Path(directory).resolve()
    tool = directory / 'render_installer.exe'
    flags = subprocess.check_output(['pkg-config', '--cflags', '--libs', 'Qt6Svg', 'Qt6Gui'], text=True)
    subprocess.run(['g++', '-std=c++26', str(ROOT / 'scripts/render_installer.cpp'),
                    '-o', str(tool), *flags.split()], check=True)
    svg = ROOT / 'src/resources/icons/query-idle.svg'
    subprocess.run([str(tool), str(svg), str(directory), str(count)], check=True,
                   env=dict(os.environ, QT_QPA_PLATFORM='offscreen'))
    if count > 1:
        if (directory / '0.png').read_bytes() == (directory / '1.png').read_bytes():
            raise ValueError('query-idle.svg did not animate')
        with (directory / 'frames.rc').open('w', encoding='utf-8') as rc:
            for i in range(count):
                rc.write(f'{1000 + i} RCDATA "{i}.png"\n')
