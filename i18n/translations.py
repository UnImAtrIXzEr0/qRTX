#!/usr/bin/env python3
"""Keeps the German translation of qRTX complete.

  i18n/translations.py update   take new and changed texts of the program over into de.ts
  i18n/translations.py check    fail if a text has no German translation (run by ctest)

lupdate comes with the Qt tools; --lupdate gives its path if it is not found.
"""
import argparse, os, re, shutil, subprocess, sys, tempfile
import xml.etree.ElementTree as ET

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
TS = os.path.join(ROOT, "i18n", "de.ts")


def lupdate(tool, ts):
    """Runs lupdate, returns its messages about texts that can never be translated."""
    out = subprocess.run(
        [tool, os.path.join(ROOT, "src"), os.path.join(ROOT, "lib"), os.path.join(ROOT, "shared", "ui"),
         "-extensions", "cc,hh,ui", "-locations", "none", "-no-obsolete", "-ts", ts],
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    if out.returncode:
        sys.exit("lupdate failed:\n" + out.stdout)
    return [l for l in out.stdout.splitlines() if "without context" in l]


def problems(ts):
    found = []
    for context in ET.parse(ts).getroot().iter("context"):
        name = context.findtext("name")
        for message in context.iter("message"):
            source = message.findtext("source") or ""
            translation = message.find("translation")
            forms = [f.text or "" for f in translation.iter("numerusform")] or [translation.text or ""]
            short = "%s: %r" % (name, source if len(source) < 90 else source[:87] + "...")
            if translation.get("type") == "unfinished" or not all(f.strip() for f in forms):
                found.append("not translated    " + short)
                continue
            for form in forms:
                # %1..%9 must all be there, %n may be left out ("eine Einstellung").
                if sorted(set(re.findall(r"%\d", source))) != sorted(set(re.findall(r"%\d", form))):
                    found.append("placeholders      " + short)
                if sorted(re.findall(r"</?\w+", source)) != sorted(re.findall(r"</?\w+", form)):
                    found.append("HTML tags         " + short)
                if re.findall(r"\{\w+\}", source) != re.findall(r"\{\w+\}", form):
                    found.append("{placeholders}    " + short)
                if source.count(";;") != form.count(";;"):
                    found.append("file filter       " + short)
    return found


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("action", choices=["update", "check"])
    parser.add_argument("--lupdate", default=shutil.which("lupdate6") or "/usr/lib/qt6/bin/lupdate")
    args = parser.parse_args()

    if args.action == "update":
        found = lupdate(args.lupdate, TS) + problems(TS)
    else:
        with tempfile.TemporaryDirectory() as tmp:
            ts = os.path.join(tmp, "de.ts")
            shutil.copy(TS, ts)
            found = lupdate(args.lupdate, ts) + problems(ts)
    print("\n".join(found))
    if found:
        print("\n%d problem(s) in the German translation. Run 'i18n/translations.py update', translate "
              "the new texts in i18n/de.ts and commit it, see i18n/README.md." % len(found))
        return 1
    print("German translation complete.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
