param(
    [string]$RepoPath = "D:\PROJECTS\StreamScope",
    [switch]$SkipRepoDocs
)

$ErrorActionPreference = "Stop"

$PackageRoot = Split-Path -Parent $MyInvocation.MyCommand.Path
$Repo = "monkipnet-spec/StreamScope"
$Tag = "v0.6.1"
$Title = "StreamScope v0.6.1"
$InstallerName = "StreamScope_Setup_0.6.1_x64.exe"

$Installer = Join-Path $PackageRoot "release\$InstallerName"
$HashFile = Join-Path $PackageRoot "release\SHA256SUMS.txt"
$Notes = Join-Path $PackageRoot "RELEASE_NOTES_v0.6.1.md"
$Readme = Join-Path $PackageRoot "README.md"
$InstallDoc = Join-Path $PackageRoot "docs\INSTALL.md"

function Require-File([string]$Path, [string]$Description) {
    if (-not (Test-Path $Path)) {
        throw "$Description не найден: $Path"
    }
}

Require-File $Installer "Installer"
Require-File $HashFile "SHA256SUMS.txt"
Require-File $Notes "Release notes"

if (-not (Test-Path $RepoPath)) {
    throw "Локальный репозиторий не найден: $RepoPath"
}

Set-Location $RepoPath

if (-not (Test-Path ".git")) {
    throw "$RepoPath не является Git-репозиторием."
}

Write-Host ""
Write-Host "=== StreamScope v0.6.1 GitHub publisher ==="
Write-Host "Repo: $RepoPath"
Write-Host "Package: $PackageRoot"
Write-Host ""

# Make sure git identity exists before doing any automatic commit.
$GitName = git config user.name
$GitEmail = git config user.email

if (-not $GitName) {
    throw "Git user.name не настроен. Выполните: git config --global user.name `"Ваше имя`""
}

if (-not $GitEmail) {
    throw "Git user.email не настроен. Выполните: git config --global user.email `"you@example.com`""
}

# The user explicitly runs this release script, so save the current local work
# instead of aborting merely because the working tree is dirty.
$Dirty = git status --porcelain

if ($Dirty) {
    Write-Host "=== Сохраняю текущие изменения репозитория ==="
    git status --short
    git add -A
    git commit -m "Save StreamScope work before v0.6.1 release"

    if ($LASTEXITCODE -ne 0) {
        throw "Не удалось закоммитить текущие изменения."
    }
}

if (-not $SkipRepoDocs) {
    Require-File $Readme "README.md"
    Require-File $InstallDoc "docs\INSTALL.md"

    Write-Host "=== Обновляю README и документацию релиза ==="

    function Copy-IfDifferent([string]$Source, [string]$Destination) {
        $SourceFull = [System.IO.Path]::GetFullPath($Source)
        $DestinationFull = [System.IO.Path]::GetFullPath($Destination)

        if ($SourceFull -ieq $DestinationFull) {
            Write-Host "SKIP self-copy: $DestinationFull"
            return
        }

        $DestinationDir = Split-Path -Parent $DestinationFull
        if ($DestinationDir) {
            New-Item -ItemType Directory -Force $DestinationDir | Out-Null
        }

        Copy-Item $SourceFull $DestinationFull -Force
    }

    Copy-IfDifferent `
        $Readme `
        (Join-Path $RepoPath "README.md")

    $DocsDir = Join-Path $RepoPath "docs"
    New-Item -ItemType Directory -Force $DocsDir | Out-Null

    Copy-IfDifferent `
        $InstallDoc `
        (Join-Path $DocsDir "INSTALL.md")

    Copy-IfDifferent `
        $Notes `
        (Join-Path $RepoPath "RELEASE_NOTES_v0.6.1.md")

    git add README.md docs/INSTALL.md RELEASE_NOTES_v0.6.1.md

    $DocChanges = git status --porcelain

    if ($DocChanges) {
        git commit -m "Prepare StreamScope v0.6.1 release documentation"

        if ($LASTEXITCODE -ne 0) {
            throw "Не удалось закоммитить release documentation."
        }
    }
}

Write-Host "=== Синхронизация main ==="
git fetch origin

if ($LASTEXITCODE -ne 0) {
    throw "git fetch origin завершился с ошибкой."
}

# Rebase local commits on the current remote main. This avoids the previous
# non-fast-forward situation without using force push.
git pull --rebase origin main

if ($LASTEXITCODE -ne 0) {
    throw "git pull --rebase завершился конфликтом/ошибкой. Разрешите конфликт и повторите скрипт."
}

git push origin main

if ($LASTEXITCODE -ne 0) {
    throw "git push origin main завершился с ошибкой."
}

# GitHub CLI
$Gh = Get-Command gh.exe -ErrorAction SilentlyContinue

if (-not $Gh) {
    $Winget = Get-Command winget.exe -ErrorAction SilentlyContinue

    if (-not $Winget) {
        throw "GitHub CLI (gh) не установлен и winget не найден."
    }

    Write-Host "=== Устанавливаю GitHub CLI ==="
    winget install `
        --id GitHub.cli `
        --exact `
        --silent `
        --accept-package-agreements `
        --accept-source-agreements

    $Gh = Get-Command gh.exe -ErrorAction SilentlyContinue

    if (-not $Gh) {
        $PossibleGh = "$env:ProgramFiles\GitHub CLI\gh.exe"

        if (Test-Path $PossibleGh) {
            $Gh = Get-Item $PossibleGh
        } else {
            throw "GitHub CLI установлен, но gh.exe ещё не виден. Перезапустите PowerShell и снова запустите этот скрипт."
        }
    }
}

Write-Host "=== GitHub authentication ==="

# Windows PowerShell 5 can turn stderr from native gh.exe into a terminating
# NativeCommandError when $ErrorActionPreference = "Stop".
# Check auth status with native errors temporarily suppressed.
$SavedErrorActionPreference = $ErrorActionPreference
$ErrorActionPreference = "SilentlyContinue"

& $Gh.Source auth status *> $null
$GhAuthExitCode = $LASTEXITCODE

$ErrorActionPreference = $SavedErrorActionPreference

if ($GhAuthExitCode -ne 0) {
    Write-Host ""
    Write-Host "GitHub CLI ещё не авторизован."
    Write-Host "Открываю вход через браузер..."
    Write-Host ""

    & $Gh.Source auth login `
        --hostname github.com `
        --git-protocol https `
        --web

    if ($LASTEXITCODE -ne 0) {
        throw "Авторизация GitHub не завершена."
    }

    Write-Host ""
    Write-Host "Проверяю авторизацию..."

    $SavedErrorActionPreference = $ErrorActionPreference
    $ErrorActionPreference = "SilentlyContinue"

    & $Gh.Source auth status
    $GhAuthExitCode = $LASTEXITCODE

    $ErrorActionPreference = $SavedErrorActionPreference

    if ($GhAuthExitCode -ne 0) {
        throw "GitHub CLI всё ещё не авторизован после gh auth login."
    }
}

# Update basic repository presentation if permissions allow it.
& $Gh.Source repo edit $Repo `
    --description "UDP / SRT / HTTP / HLS / MPEG-TS broadcast stream analyzer" `
    --homepage "https://github.com/monkipnet-spec/StreamScope/releases/latest" `
    2>$null

Write-Host "=== GitHub Release $Tag ==="

# In Windows PowerShell 5, "gh release view" writes "release not found"
# to stderr and, with $ErrorActionPreference = "Stop", that becomes a
# terminating NativeCommandError before we can inspect $LASTEXITCODE.
$SavedErrorActionPreference = $ErrorActionPreference
$ErrorActionPreference = "SilentlyContinue"

& $Gh.Source release view $Tag --repo $Repo *> $null
$GhReleaseViewExitCode = $LASTEXITCODE

$ErrorActionPreference = $SavedErrorActionPreference

$ReleaseExists = ($GhReleaseViewExitCode -eq 0)

if ($ReleaseExists) {
    Write-Host "Release уже существует: заменяю installer и SHA256SUMS."

    & $Gh.Source release upload $Tag `
        $Installer `
        $HashFile `
        --repo $Repo `
        --clobber

    if ($LASTEXITCODE -ne 0) {
        throw "Не удалось заменить release assets."
    }

    & $Gh.Source release edit $Tag `
        --repo $Repo `
        --title $Title `
        --notes-file $Notes `
        --latest

    if ($LASTEXITCODE -ne 0) {
        throw "Не удалось обновить release metadata."
    }
}
else {
    Write-Host "Release $Tag ещё не существует — создаю новый release."

    & $Gh.Source release create $Tag `
        $Installer `
        $HashFile `
        --repo $Repo `
        --target main `
        --title $Title `
        --notes-file $Notes `
        --latest

    if ($LASTEXITCODE -ne 0) {
        throw "Не удалось создать GitHub Release."
    }
}

Write-Host ""
Write-Host "===================================================="
Write-Host "ГОТОВО"
Write-Host "===================================================="
Write-Host "Release:"
Write-Host "https://github.com/monkipnet-spec/StreamScope/releases/tag/v0.6.1"
Write-Host ""
Write-Host "Direct download:"
Write-Host "https://github.com/monkipnet-spec/StreamScope/releases/download/v0.6.1/StreamScope_Setup_0.6.1_x64.exe"
Write-Host ""
Write-Host "SHA256:"
Get-Content $HashFile
