# Verify the Windows attached console

The automated `windows_host_consumer` uses a private console and controlled
input records. This opt-in fixture checks live input and restoration in the
console you launch it from. Run it in the foreground on Windows x64 with the
complete ABI 3 SDK archive and a compiler that matches its MSVC or MinGW
toolchain family.

## Build from the release archive

In an x64 developer PowerShell, fill in the archive path, SHA-256, and full Git
commit from the release receipt. Use a fresh working directory.

```powershell
$archive = (Resolve-Path '.\argand-sdk-0.3.0-windows-x86_64-msvc-complete.tar.gz').Path
$expectedSha = '<archive SHA-256>'
$expectedCommit = '<full lowercase source commit>'
if ((Get-FileHash -LiteralPath $archive -Algorithm SHA256).Hash -ne $expectedSha) { throw 'Wrong archive SHA-256' }
tar -xf $archive
if ($LASTEXITCODE -ne 0) { throw 'SDK extraction failed' }
$sdk = (Resolve-Path ((Split-Path $archive -Leaf) -replace '\.tar\.gz$', '')).Path
$build = Join-Path $PWD 'attached-console-build'
cmake -S "$sdk\share\argand\tests\consumer\windows_attached_console" -B $build `
    "-DCMAKE_PREFIX_PATH=$sdk" "-DARGAND_EXPECTED_SOURCE_COMMIT=$expectedCommit" `
    -DCMAKE_BUILD_TYPE=Release
if ($LASTEXITCODE -ne 0) { throw 'Fixture configuration failed' }
cmake --build $build --config Release
if ($LASTEXITCODE -ne 0) { throw 'Fixture build failed' }
$exe = (Get-ChildItem $build -Filter attached_console.exe -Recurse).FullName
$version = & $exe --version
if ($LASTEXITCODE -ne 0 -or $version -cne "source_commit=$expectedCommit header_abi=3 runtime_abi=3") {
    throw 'Wrong fixture source or linked ABI'
}
Get-FileHash -LiteralPath $exe -Algorithm SHA256
```

The project verifies the archive's source commit, profile, architecture,
toolchain family, package version, and ABI before compiling. Each run checks
the linked ABI and records the source commit and both ABI versions in its
report. Keep the absolute executable path, the archive and executable SHA-256
values, and the Windows build and terminal name and version with the reports.

## Run on each console

Use a disposable inbox conhost window and a Windows Terminal tab. Pass a new
absolute report path on each run. Create `C:\proof` for the sample commands or
choose another existing directory. `result=pass` requires at least two presented
frames, the expected exit path, and restored console modes and cursor.

1. **Paste and reserved Ctrl+Q.** Copy exactly `💻€` and turn on Num Lock. Run
   `& $exe C:\proof\conhost-input.txt main input`. Paste once using the terminal's
   clipboard action. If the terminal supports pointer delivery, click the status
   row and move the mouse. Wait through several frames, then press Ctrl+Q.
   Verify one astral character, one euro character, the quit chord, and a click
   when the report advertises pointer delivery. Record physical Num Lock and the
   reported `quit_with_num_lock` flag. Repeat with a different Quick Edit or
   extended-mode setting if exposed. Compare the selection behavior before and
   after the run.
2. **Screen and scrollback.** Print a distinctive line and enough ordinary lines
   to create scrollback. Run `& $exe C:\proof\conhost-main.txt main scrollback`,
   wait through several frames, and press Ctrl+Q. Confirm you can still reach
   the distinctive history line. Repeat with `alternate scrollback` and a fresh
   file. Confirm the prior display and history return immediately after exit.
3. **Ctrl+Break.** Run `& $exe C:\proof\conhost-break.txt alternate break`. Wait
   through several frames, then press Ctrl+Break and inspect the report.
4. **Console close.** Run `& $exe C:\proof\conhost-close.txt alternate close` in a
   shell you can close. Close the window or tab after several frames. Check the
   report from another shell. If Windows terminates the process before it can
   record the control event and restoration, the case remains unverified.

Retain any failed reports and record missing reports separately.
