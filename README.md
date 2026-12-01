# SIPL Interpreter & Visualization Toolkit (C++17)

<!-- CI_BADGE -->
[![CI](https://github.com/OWNER/REPO/actions/workflows/ci.yml/badge.svg)](https://github.com/OWNER/REPO/actions/workflows/ci.yml)

Навчальний інструментарій для SIPL з курсу «Теорія програмування». Реалізація на C++17, без IDE-плагінів, серверів, сторонніх графічних фреймворків. Основний код — бібліотека `sipl_core` і консольний застосунок `sipl`. Python використовується **тільки для автоматизованих тестів**, переносного набору conformance та вимірювання покриття.

## Обрані завдання

| ID | Бали | Реалізація |
|---|---:|---|
| CORE-01 | 0,5 | JSON-граматика, лексика, позитивні/негативні тести |
| CORE-02 | 1,5 | Рекурсивний спуск, CST, власний AST, SourceSpan |
| CORE-03 | 2 | Інтерпретатор і ліміт виконання |
| CORE-04 | 1 | Події та trace, JSON і callback API |
| CORE-05 | 1 | CLI та JSON Schema |
| CORE-06 | 1 | Незалежний переносний набір тестів |
| VIS-01 | 1,5 | CST: текст, JSON, DOT, SVG |
| VIS-02 | 1 | AST та порівняння CST ↔ AST у HTML |
| REL-01 | 0,5 | CI для PR: статичний аналіз, компіляція, тести, пакет |
| REL-02 | 0,5 | SemVer, CHANGELOG, Git tag, release workflow |
| **Разом** | **10,5** | **Максимальна оцінка 10** |

Віддалені CI і Release потрібно активувати публікацією у власному GitHub-репозиторії. Див. [інструкцію](docs/publish.md) та [перевірку критеріїв](docs/verification.md). До публікації badge містить шаблон OWNER/REPO.

## 1. Запуск на Windows (Visual Studio 2022)

1. У Visual Studio Installer перевірити workload **Desktop development with C++** та компоненти **MSVC v143**, **Windows SDK**, **C++ CMake tools for Windows**. Python уже може бути встановлений через Jupyter; він потрібен для тестів, не для роботи `sipl.exe`.
2. Відкрити **Developer PowerShell for VS 2022**. Перевірити `cmake --version`, `git --version`, `py --version` (або `python --version`).
3. Якщо vcpkg ще не встановлено, встановити один раз (приклад з офіційним репозиторієм):

```powershell
 git clone https://github.com/microsoft/vcpkg.git C:\vcpkg
 C:\vcpkg\bootstrap-vcpkg.bat
```

Якщо vcpkg вже встановлено, використовувати його фактичний шлях замість `C:\vcpkg`. Пакет `boost-multiprecision` буде встановлений автоматично з `vcpkg.json` при конфігурації.

4. Розпакувати проєкт у папку з простим шляхом, наприклад `C:\projects\sipl-cpp`, перейти в неї. Для повного набору тестів:

```powershell
py -m pip install -r requirements-dev.txt
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 "-DCMAKE_TOOLCHAIN_FILE=C:/vcpkg/scripts/buildsystems/vcpkg.cmake" -DVCPKG_TARGET_TRIPLET=x64-windows
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

Якщо `py` відсутній, скористатися `python`. Якщо потрібен лише запуск без тестів — додати `-DBUILD_TESTING=OFF` до першої команди CMake, Python тоді не потрібен. Visual Studio: **File → Open → Folder** і вибрати корінь проєкту; файли `.cpp` доступні для редагування без створення нового проєкту. Можна також відкрити `build/SIPLToolkit.sln`, створений CMake.

```powershell
.\build\Release\sipl.exe run examples/power.sipl --state-file examples/state-power.json --json
.\build\Release\sipl.exe visualize examples/power.sipl --tree compare --format html -o comparison.html
start comparison.html
```

Результат першої команди: стан `{"R":25,"X":5,"Y":0}`, 14 кроків. Приклад використовує файл стану, щоб уникнути особливостей екранування JSON у PowerShell.

## 2. Linux (GCC, CMake)

```sh
sudo apt-get install g++ cmake libboost-dev python3 python3-venv git
python3 -m venv .venv
. .venv/bin/activate
python -m pip install -r requirements-dev.txt
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug -DSIPL_COVERAGE=ON -DSIPL_STRICT=ON
cmake --build build --parallel 2
ctest --test-dir build --output-on-failure
python scripts/coverage.py build
./build/sipl run examples/power.sipl --state-file examples/state-power.json --json
```

Для release-збірки без тестів: `cmake -S . -B release-build -DBUILD_TESTING=OFF -DCMAKE_BUILD_TYPE=Release`, `cmake --build release-build`, `cpack --config release-build/CPackConfig.cmake -B packages`. Для чистої інсталяції `cmake --install release-build --prefix install`; виконуваний файл `install/bin/sipl` (на Windows додати `--config Release`, розширення `.exe`). Boost — єдина зовнішня бібліотека C++ (header-only для великих цілих), потрібна на етапі компіляції, а не при запуску. Вона не є частиною логіки парсера чи інтерпретатора.

## 3. Синтаксис і семантика

Джерела: Шишацька, Криволап, Шишацький, «Теорія програмування. Практикум» (2024), с. 8–10, 13–17; М. С. Нікітченко, «Теорія програмування», розділ 1 (табл. 1.2, 1.4–1.6, пріоритети с. 10, частковість с. 13, 17). Формальна специфікація з номерами продукцій — `grammar/sipl.json`; синтаксичні тести звіряють кожну продукцію реального CST з цим файлом.

```text
P ::= begin S end
S ::= x := a | S ; S | if b then S else S | while b do S | begin S end | skip
a ::= n | x | a + a | a - a | a * a | ( a )
b ::= a = a | a > a | b ∨ b | ¬ b | ( b )
```

Лексика: UTF-8, ідентифікатори `[A-Za-z][A-Za-z0-9_]*` (регістр важливий), зарезервовані `begin`, `end`, `if`, `then`, `else`, `while`, `do`, `skip`; десяткові цілі числа, мінус `-`, `−` або `–`. У від’ємному літералі мінус безпосередньо перед цифрами; загального унарного мінуса для виразів немає. Пробільні символи розділяють токени; коментарі, `div`, `mod`, інші арифметичні/булеві операції не додані до базової БНФ. `begin end` і зайва `;` перед `end` некоректні. Синтаксис імен — явно зафіксоване уточнення схеми `Var` курсу.

Пріоритет від вищого до нижчого: `*`, `+ -`, `= >`, `¬`, `∨`, `:=`, `while`, `if`, `;`. Бінарні оператори лівоасоціативні. Порівняння не можна ланцюжити. Послідовність у тілі `while` або в гілці `if` групується через `begin/end` (див. приклад степеня в практикумі).

Стан — часткова функція `Var → Int`, реалізована `map<string, Integer>`. Значення неініціалізованої змінної невизначене (а не 0). `AF_AS` змінює тільки задану змінну; `AF_SEQ` передає новий стан наступному оператору; `AF_IF` виконує тільки вибрану гілку; `AF_WH` перевіряє умову перед кожною ітерацією; `skip` — `id`. Суперпозиція `AF_S` строга: `1 = 1 ∨ Z = 0` невизначена, якщо `Z` немає у стані (не використовуємо коротке замикання для семантики `∨`).

Інженерні ліміти, а не правила SIPL: 10 000 кроків за замовчуванням (входи в оператори та перевірки умов), 10 000 токенів, 128 рівнів рекурсивного розбору, 256 рівнів дерева, 4000 символів числового літерала, 12000 бітів величини цілого. При перевищенні — діагностика `limit`, а не помилкова відповідь або твердження, що нескінченність доведено. Велика арифметика реалізована через `boost::multiprecision::cpp_int`, JSON зберігає цілі без округлення.

## 4. Архітектура

```text
include/sipl/sipl.hpp   публічні моделі та API
src/parser.cpp          lexer → рекурсивний спуск → CST → AST
src/runtime.cpp         AST + State → результат + Event
src/json.cpp            JSON-формат, читання об'єкта стану
src/visualization.cpp   обхід дерев, DOT/SVG, HTML
src/main.cpp            CLI: використовує sipl_core
conformance/            незалежні оракули, runner і адаптер CLI
examples/               power, gcd, factorial, maximum
tests/                  C++ API та інтеграційні тести
```

CST (`Tree`) зберігає кожен термінал і номер продукції. AST (`Ast`) — окрема власна структура з сильним типом вузла `enum class Kind`; не містить граматичних оболонок виразів. Замість ієрархії класів і ручних вказівників використано `vector<Ast>` зі сталими сигнатурами (порядок дітей):

| Kind | Діти | value |
|---|---|---|
| Program, Block | тіло | — |
| Assign | змінна, арифметичний вираз | — |
| Sequence | лівий, правий оператор | — |
| If | умова, then, else | — |
| While | умова, тіло | — |
| Skip | — | — |
| Number | — | десяткове ціле |
| Variable | — | ім'я |
| Arithmetic | лівий, правий вираз | +, -, * |
| Compare | лівий, правий вираз | =, > |
| Or | ліва, права умова | — |
| Not | умова | — |

`SourceSpan` у публічному API має назву `Span`: `start/end` — нульові напіввідкриті зміщення у Unicode code points, рядки/колонки з 1, `endLine/endColumn` — кінець без останнього символу. Внутрішні `byteStart/byteEnd` потрібні для вирізання UTF-8 у C++; у JSON вони не експортуються. CLI видаляє початковий UTF-8 BOM до парсингу. Рядки змінюються по LF, CRLF зберігається у джерелі.

Публічний API:

```cpp
auto parsed = sipl::parse("begin R := 2 + 3 * 4 end");
auto result = sipl::execute(parsed.ast, {}, 10000, true);
// result.state.at("R") == 14; result.events — події
```

`execute` приймає стан за значенням, тому вхідні дані не змінює. `sink` — необов'язковий callback для кожної події; `trace=true` також зберігає список. Події `Started`, `BeforeStatement`, `AfterStatement`, `VariableChanged`, `ConditionEvaluated`, `Finished` мають `id`, номер кроку, SourceSpan, snapshot стану. `Finished` фіксує статус і діагностику навіть при runtime-помилці.

## 5. CLI та JSON-контракт

`FILE` — UTF-8 файл або `-` (stdin). Для Linux приклади нижче використовують `sipl` (додайте шлях до виконуваного файла), Windows — `sipl.exe`.

```sh
sipl parse examples/power.sipl --json
sipl check examples/power.sipl
sipl run examples/power.sipl --state-file examples/state-power.json --json
sipl trace examples/power.sipl --state-file examples/state-power.json --max-steps 1000 --json
sipl visualize examples/power.sipl --tree parse --format text
sipl visualize examples/power.sipl --tree parse --format json
sipl visualize examples/power.sipl --tree parse --format dot -o tree.dot
sipl visualize examples/power.sipl --tree ast --format svg -o ast.svg
sipl visualize examples/power.sipl --tree compare --format html -o comparison.html
```

`run`/`trace` приймають `--state '{"X":5,"Y":2}'` або `--state-file FILE`; типовий стан `{}`. Дозволені лише JSON-об'єкти «ім'я → ціле число», без float, bool, дублікатів ключів. Обмежений JSON-reader не є універсальним JSON-парсером, оскільки для CLI цього не потрібно. `--max-steps N` — додатне ціле. `--json` виводить один об'єкт із `schema_version`, `command`, `status`, `result`, `diagnostics`; специфікація Draft 2020-12: `docs/cli.schema.json`. `parse` повертає AST і CST, `check` — `valid`, `run/trace` — `state`, `steps`, `events`, `visualize` — дерево/формат і вміст або шлях до файлу. При runtime-невизначеності/ліміті `state: null`, часткові стани доступні у trace.

| Exit code | status | Значення |
|---:|---|---|
| 0 | ok | успіх |
| 2 | syntax_error | синтаксична/лексична помилка |
| 3 | undefined | семантична невизначеність |
| 4 | limit | інженерний ліміт |
| 5 | input_error | некоректний аргумент, файл або стан |

Без `--json` parse виводить дерево, check — повідомлення, run — кінцевий стан, trace — JSON події по одній на рядок; помилки в stderr. Візуалізація генерується з реальних структур: координати джерела, підказки, самодостатній HTML з двома SVG, клік або Enter підсвічує відповідний фрагмент. Graphviz не потрібен для SVG; DOT можна відкрити окремо за бажанням.

## 6. Тести та захист

`ctest` запускає C++ API, інтеграційні тести (граматика, CLI, schema, trace, візуалізація), незалежний conformance suite. Для останнього можна запускати іншу реалізацію за тим самим адаптерним протоколом: [conformance/README.md](conformance/README.md). Усі приклади та результати в [docs/verification.md](docs/verification.md), короткі пояснення для захисту в [docs/defense.md](docs/defense.md).
