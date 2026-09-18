# Installing StreamScope on Windows

## Download

Latest release:

https://github.com/monkipnet-spec/StreamScope/releases/latest

Direct download for v0.6.1:

https://github.com/monkipnet-spec/StreamScope/releases/download/v0.6.1/StreamScope_Setup_0.6.1_x64.exe

## Verify SHA-256

Expected:

```text
e9234ba7650e17ad9a9b90990da9739f39c3e973d041b5899b7806d4cd362733
```

PowerShell:

```powershell
Get-FileHash .\StreamScope_Setup_0.6.1_x64.exe -Algorithm SHA256
```

## Install

Run:

```powershell
.\StreamScope_Setup_0.6.1_x64.exe
```

The installer contains the runtime components required by StreamScope.

## SmartScreen

The installer is currently not digitally code-signed, so Windows can display
an Unknown Publisher / SmartScreen warning. Verify the SHA-256 and that the
installer came from the official GitHub release before running it.
