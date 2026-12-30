"""Select the PDF desktop runtime from a Craft portable archive."""
from pathlib import Path
import sys
from zipfile import ZIP_DEFLATED, ZipFile

import pefile


def runtime_file(name):
    if name in {
        "bin/okular.exe", "bin/kioworker.exe", "bin/gpgme-w32spawn.exe",
        "bin/softokn3.dll", "bin/freebl3.dll", "bin/nssckbi.dll",
        "bin/copying.txt", "bin/data/icu/78.3/license",
        "bin/platforms/qwindows.dll", "bin/kf6/parts/okularpart.dll",
        "bin/okular_generators/okulargenerator_poppler.dll",
        "bin/multimedia/windowsmediaplugin.dll",
    }:
        return True
    if name.startswith(("bin/data/locale/", "share/locale/")):
        return name.split("/")[-3].startswith(("zh", "en"))
    if name.startswith("bin/translations/"):
        return "_zh" in name or "_en" in name
    return name.startswith((
        "licenses/", "share/fonts/", "share/poppler/", "etc/ssl/",
        "bin/data/okular/", "bin/data/mime/", "bin/data/kf6/",
        "bin/data/config.kcfg/", "bin/data/color-schemes/", "bin/data/kstyle/",
        "bin/kf6/kio/", "bin/kf6/urifilters/", "bin/kf6/ktranscript.",
        "bin/styles/", "bin/iconengines/", "bin/kiconthemes6/",
        "bin/imageformats/q", "bin/tls/", "bin/networkinformation/",
        "bin/sqldrivers/", "bin/kf6/sonnet/", "bin/texttospeech/",
    ))


def dependencies(data):
    with pefile.PE(data=data, fast_load=True) as pe:
        for table in ("IMAGE_DIRECTORY_ENTRY_IMPORT", "IMAGE_DIRECTORY_ENTRY_DELAY_IMPORT"):
            pe.parse_data_directories(directories=[pefile.DIRECTORY_ENTRY[table]])
            for entry in getattr(pe, table.removeprefix("IMAGE_"), []):
                yield "bin/" + entry.dll.decode("ascii").lower()


def package(source, output, launcher):
    with ZipFile(source) as archive, ZipFile(output, "w", ZIP_DEFLATED, compresslevel=9) as slim:
        files = {item.filename.lower(): item for item in archive.infolist() if not item.is_dir()}
        slim.write(launcher, "K-Okular.exe")
        pending = {name for name in files if runtime_file(name) or Path(name).name.startswith(("license", "copying"))}
        included = set()
        while pending:
            name = pending.pop()
            data = archive.read(files[name])
            slim.writestr(files[name].filename, data)
            included.add(name)
            if name.endswith((".exe", ".dll")):
                pending.update(dep for dep in dependencies(data) if dep in files and dep not in included)
    print(f"{len(included)} files, {Path(output).stat().st_size:,} bytes")


if __name__ == "__main__":
    package(*sys.argv[1:])
