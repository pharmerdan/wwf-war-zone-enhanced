from pathlib import Path
import subprocess

root=Path(__file__).resolve().parents[1]
projects={
    "psxrecomp": ("b263b8552e5b8838b317f8921dfde8b6aca97904", ["psxrecomp-integration.patch"]),
    "recomp-ui": ("81985d05d3ea3cf97fc9e590eeea2e43a639bd38", ["recomp-ui-integration.patch", "recomp-ui-launcher.patch"]),
}
for name,(revision,patches) in projects.items():
    target=root/name
    if target.exists():
        raise SystemExit(f"{target} already exists. Inspect it before choosing a fresh source directory.")
    subprocess.run(["git","clone","--config","core.autocrlf=false","--no-checkout",
                    f"https://github.com/RetroPortingToolKit/{name}.git",str(target)],check=True)
    subprocess.run(["git","-C",str(target),"checkout","--detach",revision],check=True)
    subprocess.run(["git","-C",str(target),"submodule","update","--init","--recursive"],check=True)
    for patch in patches:
        path=root/"patches"/patch
        subprocess.run(["git","-C",str(target),"apply","--check",str(path)],check=True)
        subprocess.run(["git","-C",str(target),"apply",str(path)],check=True)
print("Pinned dependencies and integration patches are ready.")
