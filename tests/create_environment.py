"""Create a virtual environment without packages, only with two marker modules."""
import pathlib
import sys
import venv

root = pathlib.Path(sys.argv[1])
venv.create(root, clear=True, with_pip=False)
if sys.platform == "win32":
    site_packages = root / "Lib" / "site-packages"
else:
    site_packages = root / "lib" / ("python%d.%d" % sys.version_info[:2]) / "site-packages"
(site_packages / "environment_marker.py").write_text("VALUE = 40\n")
extra = root / "extra"
extra.mkdir()
(extra / "from_pth_file.py").write_text("VALUE = 2\n")
(site_packages / "extra.pth").write_text(str(extra) + "\n")
