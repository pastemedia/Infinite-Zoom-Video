"""Omega's optional Python scripting interface. Requires only the standard library."""
import json
import subprocess
from pathlib import Path
from tempfile import TemporaryDirectory


class Studio:
    def __init__(self, executable):
        self.executable = str(Path(executable).resolve())

    def run(self, command, project, *options):
        return subprocess.run([self.executable, command, '--project', project, *options],
                              check=True, stdout=subprocess.PIPE).stdout

    def inspect(self, project):
        return json.loads(self.run('inspect', project))

    def apply(self, project, operations, package):
        with TemporaryDirectory() as directory:
            recipe = Path(directory) / 'motion.ozfx'
            recipe.write_text(json.dumps(dict(omegaRecipe=1, operations=operations)), encoding='utf8')
            self.run('recipe', project, '--recipe', recipe, '--out', package)

    def render(self, project, destination, preset='prores-422', stream=False, jobs=None):
        options = ['--preset', preset, '--out', destination]
        if stream:
            options.append('--stream')
        if jobs is not None:
            options.extend(['--jobs', str(int(jobs))])
        self.run('render', project, *options)
