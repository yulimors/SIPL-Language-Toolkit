# Публікація REL-01 і REL-02

У локальному архіві підготовлено конфігурації, історію Git, тег та пакет для Linux. Реальна публікація потребує GitHub-акаунта. Віддалені CI та Release не можна вважати прийнятими, доки вони не пройшли на GitHub.

1. Створити порожній репозиторій GitHub (без автоматичного README). Скопіювати його URL.
2. У терміналі, поза папкою розпакованого проєкту, клонувати bundle (вкажіть реальний шлях):

```powershell
git clone C:/projects/sipl-cpp/release/sipl-cpp.bundle sipl-cpp-github
cd sipl-cpp-github
git log --oneline
git tag
git remote set-url origin https://github.com/OWNER/REPO.git
```

3. Замість `OWNER/REPO` у README вказати власника й назву репозиторію (двічі у badge). За потреби перевірити `git config user.name` та `git config user.email`. Зробити коміт. Пересунути **ще не опублікований** локальний тег на остаточну версію README:

```powershell
git add README.md
git commit -m "Configure CI badge for project repository"
git tag -f -a v1.0.0 -m "SIPL Toolkit C++ 1.0.0"
git push -u origin main
```

4. На вкладці Actions перевірити CI Linux/Windows. Для PR перевірити workflow на окремій гілці, наприклад невелике уточнення README, створити PR і перевірити зелені статуси. Якщо CI виявить проблему, виправити, перевірити локально і лише після цього зафіксувати фінальний тег.
5. Коли CI проходить, опублікувати тег:

```powershell
git push origin v1.0.0
```

Release workflow збере обидва пакети, запустить тести, створить GitHub Release із ZIP та release notes. На вкладці Releases перевірити наявність тегу, опису та артефактів, завантажити пакет відповідної ОС і запустити приклад. Якщо workflow не може створити release через налаштування прав репозиторію, перевірити Settings → Actions → General → Workflow permissions. Не публікувати локальний Linux-бінарник як Windows-пакет. Не перезаписувати публічний тег: після публікації зміни випускаються новою версією.

README badge має показувати фактичний статус CI; для захисту показати коміти/PR, зелений workflow і сторінку релізу.
