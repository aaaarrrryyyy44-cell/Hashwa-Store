#!/usr/bin/env python3
"""Static regression checks for the PS4 HTTP download -> BGFT install pipeline."""
import sys
from pathlib import Path

source = Path(sys.argv[1]).read_text(encoding="utf-8")
checks = {
    "HTTP status validation": "statusCode == 200" in source,
    "HTTP redirect support": "set_auto_redirect(g_http_template, 1)" in source,
    "connect/send/receive timeouts": all(x in source for x in (
        "sceHttpSetConnectTimeOut", "sceHttpSetSendTimeOut", "set_recv_timeout(g_http_template, 30000000)"
    )),
    "partial-file staging": 'output_path + ".part"' in source,
    "PKG magic validation before publish": all(x in source for x in (
        "magic[0] != 0x7f", "magic[1] != 0x43", "magic[2] != 0x4e", "magic[3] != 0x54"
    )),
    "atomic final-file rename": "std::rename(temporary_path.c_str(), output_path.c_str())" in source,
    "Google Drive confirmation parser": all(x in source for x in (
        "BuildGoogleDriveConfirmationUrl", 'ExtractHtmlInputValue(html, "confirm")',
        'ExtractHtmlInputValue(html, "uuid")'
    )),
    "Google Drive confirmation retry": "HttpDownloadFile(confirmed_url, temporary_path, display_name)" in source,
    "preserve previous valid PKG after failed redownload": (
        "static void* DownloadInstallWorker" in source and
        "static bool StartDownloadAndInstall" in source and
        "remove(task->path.c_str())" not in source.split("static void* DownloadInstallWorker", 1)[1].split("static bool StartDownloadAndInstall", 1)[0]
    ),
    "PKG content ID read from header": "seekg(0x40, std::ios::beg)" in source,
    "BGFT content ID populated": "params.param.id = content_id.c_str()" in source,
    "BGFT local install option": "params.param.option = 0x8" in source,
    "BGFT task registration": "sceBgftServiceIntDownloadRegisterTaskByStorageEx(&params, &task_id)" in source,
    "BGFT task start": "sceBgftServiceDownloadStartTask(task_id)" in source,
    "background download then install": "DownloadPkgFile(task->url, task->path, task->title)" in source and "InstallPkgOnPS4(task->path" in source,
    "downloads directory creation": 'mkdir("/data/HashwaStore/downloads", 0777)' in source,
}
if len(sys.argv) > 2:
    ui_source = Path(sys.argv[2]).read_text(encoding="utf-8")
    checks["missing package feedback in game modal"] = (
        "PACKAGE LINK NOT AVAILABLE - CATALOGUE ENTRY ONLY" in ui_source
        and 'download_status.find("not available")' in ui_source
        and "lang, download_status);" in ui_source
    )

failed = [name for name, passed in checks.items() if not passed]
for name, passed in checks.items():
    print(("PASS" if passed else "FAIL") + ": " + name)
if failed:
    raise SystemExit("Download/install flow validation failed: " + ", ".join(failed))
print(f"Download/install flow validation passed: {len(checks)} checks")
