#!/usr/bin/env python3
"""
9NS Windows MSI Installer Generator
Builds dist/9NS-Setup-<VERSION>.msi with the WiX Toolset (3.14): harvests the
portable package (dist/9ns-windows-x64) with heat, compiles packaging/9ns.wxs
with candle, and links an embedded-cab MSI with light (WixUI_Minimal).
Service and driver installation are opt-in via INSTALLSERVICE=1 / INSTALLDRIVER=1.
"""

import os
import sys
import glob
import shutil
import subprocess
import tempfile
from installer_art import render

ROOT_DIR = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DIST_DIR = os.path.join(ROOT_DIR, "dist")
PACKAGE_DIR = os.path.join(DIST_DIR, "9ns-windows-x64")
WXS = os.path.join(ROOT_DIR, "packaging", "9ns.wxs")
HARVEST_WXS = os.path.join(DIST_DIR, "PackageFiles.wxs")
LICENSE = os.path.join(ROOT_DIR, "LICENSE")
LICENSE_RTF = os.path.join(DIST_DIR, "License.rtf")
with open(os.path.join(ROOT_DIR, "VERSION"), encoding="utf-8") as version_file:
    VERSION = version_file.read().strip()
MSI_OUTPUT = os.path.join(DIST_DIR, f"9NS-Setup-{VERSION}.msi")


def find_wix_tool(name):
    """Locates a WiX tool via PATH, WixToolPath, or the standard install dirs."""
    found = shutil.which(name)
    if found:
        return found
    candidates = []
    wix_path = os.environ.get("WixToolPath")
    if wix_path:
        candidates.append(os.path.join(wix_path, name + ".exe"))
    for program_files in (os.environ.get("ProgramFiles(x86)"), os.environ.get("ProgramFiles")):
        if program_files:
            candidates.extend(glob.glob(os.path.join(program_files, "WiX Toolset*", "bin", name + ".exe")))
    for candidate in candidates:
        if os.path.isfile(candidate):
            return candidate
    sys.exit(f"Error: {name} not found. Install the WiX Toolset (e.g. scoop install wixtoolset3).")


def write_license_rtf():
    """Convert the project license to the RTF required by the WiX dialog."""
    with open(LICENSE, encoding="utf-8-sig") as source:
        text = source.read()
    if not text.strip():
        sys.exit("Error: the project LICENSE is empty.")

    escaped = text.translate(str.maketrans({
        "\\": r"\\", "{": r"\{", "}": r"\}", "\n": "\\par\n", "\t": r"\tab ",
    }))
    with open(LICENSE_RTF, "w", encoding="ascii", newline="\n") as output:
        output.write(r"{\rtf1\ansi\uc1\deff0{\fonttbl{\f0\fswiss Segoe UI;}}\f0\fs20 ")
        for char in escaped:
            if char.isascii():
                output.write(char)
            else:
                units = char.encode("utf-16-le")
                for i in range(0, len(units), 2):
                    unit = int.from_bytes(units[i:i + 2], "little", signed=True)
                    output.write(f"\\u{unit}?")
        output.write("}")


def main():
    print("=== 9NS Windows MSI Installer Generator ===")

    if not os.path.isfile(os.path.join(PACKAGE_DIR, "9ns.exe")):
        print("Portable package not found. Running scripts/package_windows.py first...")
        subprocess.run([sys.executable, os.path.join(ROOT_DIR, "scripts", "package_windows.py")], check=True)
    if not os.path.isfile(os.path.join(PACKAGE_DIR, "9ns.exe")):
        sys.exit(f"Error: Could not locate {PACKAGE_DIR}")

    heat = find_wix_tool("heat")
    candle = find_wix_tool("candle")
    light = find_wix_tool("light")
    write_license_rtf()

    print("Harvesting portable package files (heat)...")
    subprocess.run([
        heat, "dir", PACKAGE_DIR,
        "-nologo", "-ag", "-srd", "-sreg", "-platform", "x64",
        "-cg", "PackageFiles",
        "-dr", "INSTALLDIR",
        "-var", "var.PackageDir",
        "-out", HARVEST_WXS
    ], check=True)

    import xml.etree.ElementTree as ET
    files = ET.parse(HARVEST_WXS).findall(".//{*}File")
    app, = [f.attrib["Id"] for f in files if f.get("Source") == r"$(var.PackageDir)\9ns.exe"]
    with tempfile.TemporaryDirectory(dir=DIST_DIR) as directory:
        render(directory)
        link_msi(candle, light, app, os.path.join(directory, 'progress.bmp'))
def link_msi(candle, light, app, bitmap):
    print("Compiling installer sources (candle)...")
    subprocess.run([
        candle, "-nologo", "-arch", "x64",
        f"-dProgressBitmap={bitmap}",
        f"-dAppFile={app}",
        f"-dPackageDir={PACKAGE_DIR}",
        f"-dLicenseRtf={LICENSE_RTF}",
        f"-dVersion={VERSION}",
        "-out", DIST_DIR + os.sep,
        WXS, HARVEST_WXS
    ], check=True)

    print("Linking MSI with embedded cabinet (light)...")
    subprocess.run([
        light, "-nologo",
        "-ext", "WixUIExtension",
        "-ext", "WixUtilExtension",
        "-out", MSI_OUTPUT,
        os.path.join(DIST_DIR, "9ns.wixobj"),
        os.path.join(DIST_DIR, "PackageFiles.wixobj")
    ], check=True)

    subprocess.run(['powershell.exe', '-NoProfile', '-NonInteractive', '-Command', r'''
$ErrorActionPreference = 'Stop'
$installer = New-Object -ComObject WindowsInstaller.Installer
$db = $installer.OpenDatabase($env:NS9_MSI, 1)
$view = $db.OpenView("INSERT INTO ``Control`` (``Dialog_``,``Control``,``Type``,``X``,``Y``,``Width``,``Height``,``Attributes``,``Text``) VALUES ('ProgressDlg','Artwork','Bitmap',135,129,100,100,1,'QueryIdle')")
$view.Execute()
$view.Close()
foreach ($sql in @(
    "INSERT INTO ``Control`` (``Dialog_``,``Control``,``Type``,``X``,``Y``,``Width``,``Height``,``Attributes``,``Text``,``Control_Next``) VALUES ('ExitDialog','Donate','PushButton',10,243,65,17,2,'&Donate','Cancel')",
    "UPDATE ``Control`` SET ``Control_Next``='Donate' WHERE ``Dialog_``='ExitDialog' AND ``Control``='Finish'",
    "INSERT INTO ``ControlCondition`` (``Dialog_``,``Control_``,``Action``,``Condition``) VALUES ('ExitDialog','Donate','Show','NOT Installed AND NOT REMOVE')",
    "INSERT INTO ``ControlEvent`` (``Dialog_``,``Control_``,``Event``,``Argument``,``Condition``,``Ordering``) VALUES ('ExitDialog','Donate','DoAction','OpenDonationPage','NOT Installed AND NOT REMOVE',1)"
)) {
    $view = $db.OpenView($sql)
    $view.Execute()
    $view.Close()
}
$db.Commit()
'''], check=True, env=dict(os.environ, NS9_MSI=MSI_OUTPUT))
    size_mb = os.path.getsize(MSI_OUTPUT) / (1024 * 1024)
    print(f"\n[SUCCESS] Windows MSI Installer generated successfully:")
    print(f"  Installer: {MSI_OUTPUT} ({size_mb:.2f} MB)")
    print(f"  Architecture: x64, per-machine (Windows 10 / Windows 11)")
    print(f"  Optional integration: msiexec /i \"{MSI_OUTPUT}\" INSTALLSERVICE=1 INSTALLDRIVER=1")


if __name__ == "__main__":
    main()
