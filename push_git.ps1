$ErrorActionPreference = "Stop"

$ProjectRoot = Split-Path -Parent $MyInvocation.MyCommand.Path
Set-Location $ProjectRoot

$RepoUrl = "https://github.com/monkipnet-spec/StreamScope.git"

if (-not (Test-Path ".git")) {
    git init
}

git branch -M main

$remotes = @(git remote)
if ($remotes -contains "origin") {
    git remote set-url origin $RepoUrl
} else {
    git remote add origin $RepoUrl
}

git add .

$changes = git status --porcelain

if ($changes) {
    git commit -m "StreamScope v0.3.1 compact layout and larger PID workspace"
} else {
    Write-Host "Nothing new to commit."
}

git push -u origin main
