# Changelog

## 1.0.0 — C++ edition

- Перенесено базову SIPL-граматику, парсер, AST та інтерпретатор на C++17.
- Збережено JSON-контракт 1.0, коди завершення, модель trace та переносні conformance cases.
- Додано підтримку цілих довільної точності через Boost.Multiprecision.
- Реалізовано експорт CST/AST у Text, JSON, DOT, SVG та порівняння у HTML.
- Додано CMake/CTest, vcpkg manifest, CI і release workflow.

Нумерація версій C++-видання починається з 1.0.0 окремо від Python-видання.
