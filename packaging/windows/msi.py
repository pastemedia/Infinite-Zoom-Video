"""Generate one embedded-cabinet x64 MSI with deterministic component IDs."""
from pathlib import Path
import subprocess
import uuid
import xml.etree.ElementTree as ET

version = '2.11.0'
name = 'Omega Infinite Zoom Studio'
upgrade = uuid.UUID('af72001c-9c8c-43ea-bcdc-3bf201119b54')
work = Path('build/win')
payload = work / 'payload'
output = f'OmegaZoom-{version}-Windows-x64.msi'
add = ET.SubElement


def guid(value):
    return str(uuid.uuid5(upgrade, value)).upper()


def ident(value):
    return 'O' + guid(value).replace('-', '')


wix = ET.Element('Wix', xmlns='http://schemas.microsoft.com/wix/2006/wi')
prod = add(wix, 'Product', Id=guid('product-'+version), Name=name, Manufacturer='Omega',
           Version=version, Language='1033', UpgradeCode=str(upgrade).upper())
add(prod, 'Package', InstallerVersion='500', Compressed='yes', InstallScope='perUser',
    Description=name+' (Windows x64 offline)')
add(prod, 'MajorUpgrade', DowngradeErrorMessage='A newer version of Omega Infinite Zoom Studio is installed.')
add(prod, 'Media', Id='1', Cabinet='omega.cab', EmbedCab='yes')
target = add(prod, 'Directory', Id='TARGETDIR', Name='SourceDir')
local = add(target, 'Directory', Id='LocalAppDataFolder')
programs = add(local, 'Directory', Id='LocalPrograms', Name='Programs')
# CostFinalize precedes removal of the old product. A separate destination
# prevents MSI from skipping a DLL that the prior uninstall then removes.
root = add(programs, 'Directory', Id='StudioRoot', Name='OmegaInfiniteZoom')
home = add(root, 'Directory', Id='INSTALLDIR', Name=version)
menu = add(target, 'Directory', Id='ProgramMenuFolder')
feature = add(prod, 'Feature', Id='Studio', Title=name, Level='1')
dirs = {Path('.'): home}
for path in sorted(payload.rglob('*')):
    rel = path.relative_to(payload)
    key = rel.as_posix()
    parent = dirs[rel.parent]
    if path.is_dir():
        dirs[rel] = add(parent, 'Directory', Id=ident('dir/'+key), Name=path.name)
        continue
    comp = add(parent, 'Component', Id=ident('component/'+key), Guid=guid(version+'/'+key), Win64='yes')
    add(comp, 'File', Id=ident('file/'+key), Name=path.name, Source='payload/'+key, KeyPath='yes')
    add(feature, 'ComponentRef', Id=comp.attrib['Id'])

links = add(menu, 'Component', Id='LaunchStudio', Guid=guid('LaunchStudio'), Win64='yes')
add(links, 'Shortcut', Id='StartMenu', Name=name, Target='[INSTALLDIR]omegazoom.exe',
    WorkingDirectory='INSTALLDIR')
add(links, 'RegistryValue', Root='HKCU', Key=r'Software\Omega\InfiniteZoom',
    Name='InstalledVersion', Type='string', Value=version, KeyPath='yes')
add(links, 'RegistryValue', Root='HKCU', Key=r'Software\Classes\.ozmp\OpenWithProgids',
    Name='OmegaZoom.Package', Type='string', Value='')
add(links, 'RegistryValue', Root='HKCU', Key=r'Software\Classes\OmegaZoom.Package\shell\open\command',
    Type='string', Value='"[INSTALLDIR]omegazoom.exe" "%1"')
add(feature, 'ComponentRef', Id='LaunchStudio')
ET.indent(wix)
ET.ElementTree(wix).write(work/'studio.wxs', encoding='utf-8', xml_declaration=True)
subprocess.run(['wixl', '-a', 'x64', '-o', output, 'studio.wxs'], cwd=work, check=True)
print(work/output)
