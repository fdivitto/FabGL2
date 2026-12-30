#!/usr/bin/env python3
#
# Builds the web flasher of the FabGL2 apps (www.fabglib.org/flasher/): a page that writes the apps to an ESP32 or
# ESP32-S3 from the browser (Chrome or Edge, Web Serial) with ESP Web Tools.
#
# For every app (apps/<Category>/<Name>) and target it builds the firmware, merges bootloader, partition table and
# application (idf.py merge-bin) and writes an ESP Web Tools manifest. The merged image is split again into its
# parts: written whole it would also erase what lies between them, the NVS partition with the settings of the apps
# and the WiFi network they share.
# The ESP32 image is built for every app, except the ones that do not run on the TTGO VGA32 (composite video) and
# the ones that need an ESP32-S3 (CONFIG_IDF_TARGET="esp32s3" in sdkconfig.defaults). The ESP32-S3 image is built
# when the app has a sdkconfig.defaults.esp32s3.
#
# Output (build_flasher/ by default):
#   build_flasher/flasher/            the site folder: upload it as it is to www.fabglib.org/flasher/
#     index.html, flasher.css, flasher.js   copied from tools/flasher/
#     apps.json                        list of the apps (categories, descriptions, targets, sizes), read by the page
#     firmware/<Name>/manifest.json    ESP Web Tools manifest
#     firmware/<Name>/<Name>-<target>-<offset>.bin   parts of the firmware
#     images/<name>_1.webp             first screenshot of each app
#   build_flasher/build/<Name>-<target>/   build folders (kept: the next run builds only what changed)
#   build_flasher/build/<Name>-<target>.log
#
# Requirements: the ESP-IDF environment (". ~/.espressif/tools/activate_idf_v6.1.1.sh" in the same shell).
#
# Usage:
#   tools/build_flasher.py                  build every app and write the site folder
#   tools/build_flasher.py ZXSpectrum Synth build only the apps whose path contains one of the words (the site
#                                           folder still lists every app already built)
#   tools/build_flasher.py -n               do not build: package the firmware already built in build_flasher/build
#   tools/build_flasher.py -s               serve build_flasher/flasher on http://localhost:8000 at the end
#                                           (Web Serial works on localhost without HTTPS)
#   tools/build_flasher.py -o <dir>         output folder (default build_flasher)

import argparse
import datetime
import functools
import http.server
import json
import os
import re
import shutil
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
APPS = os.path.join(ROOT, "apps")
PAGE = os.path.join(ROOT, "tools", "flasher")
DOCS_HTML = os.path.join(ROOT, "docs", "html")
GITHUB_APPS = "https://github.com/fdivitto/FabGL2/tree/main/apps"

# categories in display order (folder, title)
CATEGORIES = [
  ("Emulators",       "Emulators"),
  ("Games",           "Games"),
  ("Music",           "Music"),
  ("InputOutput",     "Input/Output"),
  ("LibraryFeatures", "Library features"),
  ("Developing",      "Developing"),
]

# NVS partition, the same in every app (partitions.csv and the default tables of ESP-IDF)
NVS_OFFSET = 0x9000
NVS_SIZE   = 0x6000

# apps not offered by the flasher
EXCLUDED = {
  "CompositeBaseExample",   # composite video output, not wired on the TTGO VGA32
}

# apps used from the serial console (tag "serial console" on the page)
CONSOLE = { "BTKeyboardScanCodes", "BTMouseStudio", "KeyboardScanCodes", "KeyboardVirtualKeys", "ModelineStudio",
            "MouseStudio", "TFTTest" }

# ESP Web Tools chip family names
CHIP_FAMILY = { "esp32": "ESP32", "esp32s3": "ESP32-S3" }


def fail(msg):
  print("ERROR: " + msg, file=sys.stderr)
  sys.exit(1)


def readFile(path):
  with open(path, encoding="utf-8") as f:
    return f.read()


def componentVersion():
  m = re.search(r"^version:\s*\"?([^\"\s]+)", readFile(os.path.join(ROOT, "components", "fabgl", "idf_component.yml")), re.M)
  return m.group(1) if m else "unknown"


def stripMarkdown(text):
  text = re.sub(r"\[([^\]]*)\]\([^)]*\)", r"\1", text)   # links -> label
  text = text.replace("`", "").replace("**", "")
  return text.strip()


def categoryInfo(category):
  """Returns (intro, { name: (description, uses) }) from apps/<Category>/README.md."""
  text = readFile(os.path.join(APPS, category, "README.md"))
  paragraphs = [p.strip() for p in text.split("\n\n")]
  intro = stripMarkdown(paragraphs[1]) if len(paragraphs) > 1 else ""
  rows = {}
  for line in text.splitlines():
    m = re.match(r"^\|\s*\[([^\]]+)\]\([^)]*\)\s*\|(.*)\|(.*)\|\s*$", line)
    if m:
      uses = stripMarkdown(m.group(3))
      rows[m.group(1)] = (stripMarkdown(m.group(2)), "" if uses == "-" else uses)
  return intro, rows


def appTargets(appDir):
  defaults = readFile(os.path.join(appDir, "sdkconfig.defaults"))
  s3Only = re.search(r'^CONFIG_IDF_TARGET="esp32s3"', defaults, re.M) is not None
  targets = [] if s3Only else ["esp32"]
  if s3Only or os.path.exists(os.path.join(appDir, "sdkconfig.defaults.esp32s3")):
    targets.append("esp32s3")
  return targets


def docsPage(name):
  """File name of the Doxygen page of the app (label app_<Name>, mangled by Doxygen), or None."""
  if not os.path.isdir(DOCS_HTML):
    return None
  key = ("app" + name).lower()
  for f in os.listdir(DOCS_HTML):
    if f.startswith("app_") and f.endswith(".html") and f[:-5].replace("_", "") == key:
      return f
  return None


def findApps(filters):
  apps = []
  for category, title in CATEGORIES:
    intro, rows = categoryInfo(category)
    for name in sorted(os.listdir(os.path.join(APPS, category)), key=str.lower):
      appDir = os.path.join(APPS, category, name)
      if name in EXCLUDED or not os.path.exists(os.path.join(appDir, "sdkconfig.defaults")):
        continue
      description, uses = rows.get(name, ("", ""))
      if name in CONSOLE:
        uses = ", ".join(u for u in (uses, "serial console") if u)
      apps.append({
        "category": category, "categoryTitle": title, "categoryIntro": intro,
        "name": name, "dir": appDir, "description": description, "uses": uses,
        "targets": appTargets(appDir),
        "selected": not filters or any(f.lower() in (category + "/" + name).lower() for f in filters),
      })
  return apps


def idf(appDir, bdir, target, *args):
  cmd = ["idf.py", "-C", appDir, "-B", bdir, "-D", "SDKCONFIG=" + os.path.join(bdir, "sdkconfig"),
         "-D", "IDF_TARGET=" + target] + list(args)
  with open(bdir + ".log", "a") as log:
    log.write("\n$ " + " ".join(cmd) + "\n")
    log.flush()
    return subprocess.run(cmd, stdout=log, stderr=subprocess.STDOUT).returncode == 0


def build(app, target, buildRoot):
  bdir = os.path.join(buildRoot, app["name"] + "-" + target)
  os.makedirs(bdir, exist_ok=True)
  if os.path.exists(bdir + ".log"):
    os.remove(bdir + ".log")
  merged = os.path.join(bdir, "merged-flash.bin")
  return idf(app["dir"], bdir, target, "build") and idf(app["dir"], bdir, target, "merge-bin", "-o", merged)


# Splits the merged image into the parts listed by the build (offset, bytes). They are taken from the merged image, not
# from the files of the build, because merge-bin writes the flash settings in the header of the bootloader.
def flashParts(bdir):
  with open(os.path.join(bdir, "merged-flash.bin"), "rb") as f:
    image = f.read()
  with open(os.path.join(bdir, "flasher_args.json")) as f:
    files = json.load(f)["flash_files"]
  parts = []
  for offset, name in sorted((int(o, 0), n) for o, n in files.items()):
    size = os.path.getsize(os.path.join(bdir, name))
    parts.append((offset, image[offset:offset + size]))
  for start, end in ((o, o + len(d)) for o, d in parts):
    if start < NVS_OFFSET + NVS_SIZE and end > NVS_OFFSET:
      fail("%s: a part of the firmware overlaps the NVS partition" % bdir)
  return parts


def main():
  parser = argparse.ArgumentParser(description="Builds the FabGL2 web flasher (see the comment at the top).")
  parser.add_argument("filters", nargs="*", help="build only the apps whose path contains one of these words")
  parser.add_argument("-n", "--no-build", action="store_true", help="package the firmware already built")
  parser.add_argument("-s", "--serve", action="store_true", help="serve the site folder on http://localhost:8000")
  parser.add_argument("-o", "--out", default=os.path.join(ROOT, "build_flasher"), help="output folder")
  args = parser.parse_args()

  out = os.path.abspath(args.out)
  buildRoot = os.path.join(out, "build")
  site = os.path.join(out, "flasher")
  os.makedirs(buildRoot, exist_ok=True)

  apps = findApps(args.filters)
  version = componentVersion()

  if not args.no_build:
    if not shutil.which("idf.py"):
      fail("idf.py not found: activate the ESP-IDF environment first")
    failed = []
    for app in apps:
      if not app["selected"]:
        continue
      for target in app["targets"]:
        print("=== Building %s/%s (%s)" % (app["category"], app["name"], target), flush=True)
        if not build(app, target, buildRoot):
          failed.append("%s (%s)" % (app["name"], target))
          print("    FAILED (see %s.log)" % os.path.join(buildRoot, app["name"] + "-" + target), flush=True)
    if failed:
      print("\nFailed builds:\n  " + "\n  ".join(failed))

  # site folder, written from scratch
  shutil.rmtree(site, ignore_errors=True)
  shutil.copytree(PAGE, site)
  os.makedirs(os.path.join(site, "firmware"))
  os.makedirs(os.path.join(site, "images"))

  categories = []
  total = 0
  missing = []
  for app in apps:
    builds = []
    for target in app["targets"]:
      merged = os.path.join(buildRoot, app["name"] + "-" + target, "merged-flash.bin")
      if not os.path.exists(merged):
        missing.append("%s (%s)" % (app["name"], target))
        continue
      dest = os.path.join(site, "firmware", app["name"])
      os.makedirs(dest, exist_ok=True)
      parts = []
      size = 0
      for offset, data in flashParts(os.path.dirname(merged)):
        binName = "%s-%s-%x.bin" % (app["name"], target, offset)
        with open(os.path.join(dest, binName), "wb") as f:
          f.write(data)
        parts.append({ "path": binName, "offset": offset })
        size += len(data)
      total += size
      builds.append({ "target": target, "chipFamily": CHIP_FAMILY[target], "parts": parts, "size": size })
    if not builds:
      continue

    manifest = {
      "name": "FabGL2 " + app["name"],
      "version": version,
      "new_install_prompt_erase": True,
      "new_install_improv_wait_time": 0,
      "builds": [ { "chipFamily": b["chipFamily"], "parts": b["parts"] } for b in builds ],
    }
    with open(os.path.join(site, "firmware", app["name"], "manifest.json"), "w") as f:
      json.dump(manifest, f, indent=2)

    image = None
    shots = os.path.join(app["dir"], "screenshots")
    if os.path.isdir(shots):
      files = sorted(f for f in os.listdir(shots) if f.endswith("_1.webp")) or sorted(os.listdir(shots))
      if files:
        image = files[0]
        shutil.copyfile(os.path.join(shots, image), os.path.join(site, "images", image))

    if not categories or categories[-1]["id"] != app["category"]:
      categories.append({ "id": app["category"], "title": app["categoryTitle"], "intro": app["categoryIntro"], "apps": [] })
    page = docsPage(app["name"])
    categories[-1]["apps"].append({
      "name": app["name"],
      "description": app["description"],
      "uses": app["uses"],
      "manifest": "firmware/%s/manifest.json" % app["name"],
      "image": "images/" + image if image else None,
      "builds": [ { "target": b["target"], "chipFamily": b["chipFamily"], "size": b["size"] } for b in builds ],
      "readme": "../" + page if page else "%s/%s/%s" % (GITHUB_APPS, app["category"], app["name"]),
    })

  with open(os.path.join(site, "apps.json"), "w") as f:
    json.dump({ "version": version, "date": datetime.date.today().isoformat(), "categories": categories }, f, indent=1)

  count = sum(len(c["apps"]) for c in categories)
  print("\nSite folder: %s (%d apps, %.1f MB of firmware)" % (site, count, total / 1048576))
  if missing:
    print("Not built (missing from the page):\n  " + "\n  ".join(missing))

  if args.serve:
    print("Serving on http://localhost:8000 (CTRL+C to stop)")
    handler = functools.partial(http.server.SimpleHTTPRequestHandler, directory=site)
    http.server.ThreadingHTTPServer(("localhost", 8000), handler).serve_forever()


if __name__ == "__main__":
  main()
