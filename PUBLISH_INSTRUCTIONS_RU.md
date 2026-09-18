# Публикация StreamScope v0.6.1

В этот пакет уже вложен переданный installer.

Публичное имя файла:

```text
StreamScope_Setup_0.6.1_x64.exe
```

## Публикация

Распакуйте архив и выполните:

```powershell
powershell -ExecutionPolicy Bypass `
  -File .\publish_release.ps1
```

По умолчанию локальный репозиторий:

```text
D:\PROJECTS\StreamScope
```

Если он находится в другом месте:

```powershell
powershell -ExecutionPolicy Bypass `
  -File .\publish_release.ps1 `
  -RepoPath "C:\Projects\StreamScope"
```

## Важное отличие от прошлого скрипта

Если в локальном репозитории есть незакоммиченные изменения, скрипт больше
не останавливается с сообщением "сначала закоммитьте".

При явном запуске `publish_release.ps1` он:

1. показывает `git status`;
2. делает `git add -A`;
3. сохраняет текущую работу отдельным commit;
4. обновляет README/docs;
5. делает `git fetch`;
6. делает `git pull --rebase origin main`;
7. делает обычный `git push origin main`;
8. создаёт или обновляет GitHub Release v0.6.1;
9. загружает installer и SHA256SUMS.txt;
10. при существующем release заменяет installer через `--clobber`.

Force push не используется.


## Исправление self-copy

Этот вариант безопасно работает даже если архив распакован прямо в:

```text
D:\PROJECTS\StreamScope
```

Если `README.md`, `docs\INSTALL.md` или `RELEASE_NOTES_v0.6.1.md` уже находятся
в целевом репозитории, скрипт увидит, что источник и назначение совпадают, и
выведет `SKIP self-copy` вместо ошибки `не может перезаписать сам себя`.


## Исправление авторизации GitHub CLI

В этой версии исправлена ошибка Windows PowerShell 5:

```text
gh.exe : You are not logged into any GitHub hosts
FullyQualifiedErrorId : NativeCommandError
```

`gh auth status` теперь проверяется без аварийного завершения скрипта.
Если GitHub CLI не авторизован, скрипт автоматически запускает:

```powershell
gh auth login --hostname github.com --git-protocol https --web
```

После успешного входа публикация продолжается автоматически.


## Исправление `release not found`

В Windows PowerShell 5 команда:

```powershell
gh release view v0.6.1
```

возвращает `release not found` в stderr, если релиз ещё не создан.
При `$ErrorActionPreference = "Stop"` это раньше аварийно останавливало скрипт.

В этой версии stderr для проверки существования релиза подавляется,
проверяется `$LASTEXITCODE`, и при отсутствии релиза скрипт автоматически
переходит к `gh release create`.
