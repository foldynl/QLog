<!-- codebase-memory-mcp:start -->
For structural codebase exploration, use the installed `codebase-memory` skill.
<!-- codebase-memory-mcp:end -->

# QLog Agent Instructions

## Working Agreement

QLog is a C++11 amateur radio logger built with qmake for Qt5 and Qt6 on Linux, Windows, and macOS.
Protect correctness and data integrity first. Prefer simple, readable code with the fewest changes needed to meet the requirement. Keep the existing design when a local change solves the problem cleanly.

- Reviews, diagnoses, explanations, and designs are read-only unless the user also requests implementation. Approval of a plan alone does not authorize implementation in a later task.
- When implementation is requested and clear, carry it through verification. Respect the exact scope, numbered selections, and user corrections. Revisit a rejected approach only with new evidence and a clear reason.
- Preserve manual workflows, defaults, stored settings and data, public behavior, wire protocols, schemas, and persisted formats unless the request requires changing them.
- Preserve user changes. If an unexpected change overlaps the files or behavior needed, stop and ask how to proceed. Leave unrelated work untouched.
- Read-only Git inspection is allowed. Change Git state only when requested. Always use `git mv` to move or rename tracked files and directories. Never use destructive commands such as `git reset --hard` or `git checkout --` without an explicit request.
- Leave user documentation, wiki, release notes, and changelogs alone unless requested.
- Before choosing a solution, read the applicable rules in [ui/AGENTS.md](ui/AGENTS.md), [models/AGENTS.md](models/AGENTS.md), [tests/AGENTS.md](tests/AGENTS.md), and [res/sql/AGENTS.md](res/sql/AGENTS.md). Apply the UI rules to every QLog application `.ui` file, including forms outside `ui/`.

## Before the First Code Change

Choose the depth of analysis by the impact of the change, even for a one-line edit.

- **Local change with unchanged behavior.** Inspect the affected code, its immediate dependencies, and the local pattern. Stop there if the effect is clearly contained.
- **Behavior change.** Trace the workflow from its entry point to the observable result. Identify the closest case that must remain unchanged.
- **Shared or architectural change.** Also trace affected callers, ownership, and dependencies across components. Check compatibility, persistence, and event ordering where relevant.

Apply the relevant steps below before editing production code. Expand the investigation if evidence shows a wider impact.

1. **Clarify the goal.** Distinguish the requested outcome, explicit technical constraints, and suggested approaches. Honor explicit requirements. Establish current and expected behavior through the normal entry point. Reproduce a bug when practical or trace the exact failure in source.
2. **Find the cause and owner.** Read the affected functions in full, their declarations, relevant callers, base and derived implementations, and signal connections. Trace the data to the visible or persisted result. Locate the first divergence, the component responsible for the rule, and any later writes that could override it.
3. **Find reusable behavior.** Check what the affected class and Qt already handle in the actual configuration. Before adding logic, look for it in nearby components, shared services, and analogous workflows. Search by purpose, domain terms, inputs, and outputs to find differently named or embedded logic.
4. **Compare viable solutions.** First consider changing an existing condition, property, or call at the source. For non-trivial work, weigh realistic alternatives by correctness, reuse, affected components, new dependencies and state, readability, runtime cost, and regression risk. Choose the simplest complete option.
5. **Challenge the design.** What concrete case would fail without each new mechanism? Omit any that lack a clear purpose. Check who owns each value, which input wins when another is missing or rejected, and when consumers see the result. Check direct and queued delivery when order matters.
6. **Choose focused checks.** Define expected results for the requested case, a similar case that must stay unchanged, and relevant boundaries or failures such as cancellation or a failed write. When practical, confirm the original code fails the regression check for the expected reason. If it passes unexpectedly, revisit the diagnosis and the check.

If a decision depends on uncertain behavior, use a small isolated probe or benchmark of the actual mechanism, such as Qt signal delivery or SQL on representative data.

For non-trivial work, briefly state what will change, where, what can be reused, the main regression risk, and the focused check before editing. Follow the closest working QLog pattern. If departing from it, identify the example and explain why it falls short. Proceed without routine confirmation.

## Source Discovery

- Use the installed `codebase-memory` skill and its MCP tools for initial structural discovery. Use `rg` and `rg --files` for text and file searches, including literals, configuration, SQL, and `.ui` content.
- For structural exploration with MCP, check all evidence paths in one `check_index_coverage` call. Include relevant scopes for exhaustive or absence claims. Read uncovered or stale source directly. Clean coverage only means the index recorded no gap. Missing results do not prove absence.
- Verify material conclusions about references, dependencies, and impact in source with `rg`, especially indirect Qt connections and apparent missing implementations. If MCP or the index is unavailable, continue with direct inspection and report remaining gaps.
- Expand beyond related workflows only to follow a concrete dependency or resolve a question that could change the decision. Read whole files when needed. Stop once the cause, ownership, reuse options, and affected behavior are clear. Keep edits within scope.

## Implementation and Reuse

- Fix incorrect state at its source. Keep validation, normalization, and ranges in the component responsible for the data. Avoid coupling independent components, mirroring state, or compensating in consumers.
- Reuse existing code when its behavior, side effects, and error handling fit. Extend it only within its responsibility. Avoid copying a rule that already has an owner.
- Similarity alone does not justify a refactor. Extract shared logic only when it simplifies real callers or keeps a single rule consistent. Keep distinct behavior local. Avoid extra layers, caller-specific flags, and speculative extensions.
- Derive values from existing state where practical. Reuse QObject ownership, notifications, and lifecycle before adding fields, signals, timers, event filters, or registries. A new class needs a distinct responsibility. Every branch, flag, enum value, and API must serve a concrete case.
- Keep helpers private unless an existing caller needs wider access. Extract a helper to isolate a rule, remove meaningful duplication, or materially improve readability. Avoid hidden state or extra passes, allocations, copies, conversions, and queries.
- Apply coding rules to new and changed code. Match adjacent code where these rules leave a choice. Keep the diff focused. Avoid unrelated cleanup, legacy rewrites, broad formatting, and incidental whitespace changes.
- Write repository documentation, comments, identifiers, and developer messages in English. Explain non-obvious intent, invariants, or constraints in concise comments and keep them current. Omit narration of obvious code.

### Performance

- Consider how often the changed path runs and how cost scales with logbook or spot volume. Check CPU, memory, startup, database access, signal volume, and GUI responsiveness where relevant.
- Avoid N+1 queries, repeated parsing, regular-expression construction in loops, repeated scans, unnecessary temporary containers, and avoidable deep copies. Batch database work, model notifications, and signals when semantics allow.
- Keep blocking work off the GUI thread. Reuse an existing worker or asynchronous path. Avoid threading machinery for cheap operations.
- Measure before adopting a more complex optimization. A cache or precomputed index requires a demonstrated need, measurable benefit, and clear invalidation rules. Prefer the simpler solution when gains are speculative or negligible.

## Verification and Completion

- For comments and similarly trivial non-behavioral edits, inspect the text and diff directly. Skip builds, tests, linters, and formatters.
- Run the planned checks through normal entry points. Verify the final result, unchanged behavior, and data consistency after failures. For refactors, compare the same observable results before and after. Follow [tests/AGENTS.md](tests/AGENTS.md) for regression tests. Keep checks focused unless the user requests broader verification.
- If a result is unexpected, check the setup and revisit the original assumption before adding another fix. If the design caused the problem, simplify or replace your own change at the source. Add a guard only for a verified case that still requires it.
- When changing shared logic, check the existing callers as well as the new use. Verify that callers retain their own defaults, error handling, and side effects.
- For non-trivial changes, review the finished diff separately against the original behavior. Recheck the requested and at-risk scenarios, failure handling, local conventions, and applicable integration rules. Remove unnecessary mechanisms and fix confirmed regressions. Repeat affected checks after edits.
- Stop when the requirement is met, the identified workflows are preserved, and available checks reveal no outstanding issue in scope. Avoid further rewrites for equivalent alternatives or speculative gains.
- Report the result, any departure from an established pattern, what each check established, and relevant limits. Distinguish source analysis, builds, isolated probes, and runtime evidence. State which relevant checks were skipped, including unverified platforms, interactive GUI, hardware, services, packaging, or signing.

## Code Review Rules

Report findings first, ordered by severity, with file and line references where available. Describe the triggering scenario and impact. Prioritize data loss, crashes, loops, failure paths, regressions, compatibility, and performance. Separate verified facts from hypotheses.

## Repository and Build

- You may run qmake, compile and launch QLog, and build and run focused tests as needed for verification without further confirmation. Run the complete test suite only when explicitly requested.
- Run builds and checks from `build/`, using separate directories for different Qt versions and toolchains. Use isolated settings and test data when launching QLog for verification.
- Rebuild stale binaries before relying on their results. If a rebuild is unavailable, check the source and report what remains untested.
- The operator's build command is `cd build && qmake ../QLog.pro && make -j$(nproc)`.

### Project Map

- `core/` holds application infrastructure. `LogDatabase::instance()` owns database lifecycle, `DBSchemaMigration` manages `res/sql/migration_NNN.sql` resources, and `LogParam` caches settings backed by `log_param`.
- `data/` holds domain types, profiles, and shared services. `awards/` contains award calculations and `logformat/` handles import and export.
- `ui/` holds widgets, controllers, and Designer forms. Signals and slots connect UI and core. `models/` contains Qt SQL and item models.
- `rig/`, `rotator/`, and `cwkey/` handle hardware. Online services in `service/` share `GenericQSOUploader`, `GenericQSLDownloader`, and `GenericCallbook`.
- `tests/` contains Qt Test projects. `i18n/` contains translation catalogs.

## C++ and Qt Style

- Keep C++11 unless the user explicitly requests a project-wide standard change.
- Use `PascalCase` for classes, enums, and type aliases. Use `camelCase` for methods, variables, parameters, and members without an `m_` prefix. Use `UPPER_SNAKE_CASE` for constants and enum values.
- Prefer Qt APIs, ownership, and types such as `QString`, `QByteArray`, `QList`, `QMap`, `QHash`, `QStringList`, `QPair`, `QFile`, and `QDir`. Avoid unnecessary conversions. Use STL when Qt lacks a suitable equivalent, an external API requires it, or STL is clearly safer or more efficient.
- Use explicit types. Do not introduce `auto` unless the user explicitly permits it.
- Pass non-trivial objects by `const &` unless transferring ownership or modifying them. Mark non-mutating methods `const` and prefer `const` locals for values that do not change.
- Prefer guard clauses and early returns. Use range-for where appropriate. Do not use `Q_FOREACH` or `std::for_each`.
- Do not introduce anonymous namespaces. Prefer private member functions, private static members, or class-local constants. Leave existing anonymous namespaces alone unless in scope.

### Formatting

Use Allman braces and spaces inside condition and loop parentheses. Omit braces for a single-statement body.

```cpp
if ( condition )
{
    prepareData();
    saveData();
}

if ( condition )
    doSomething();
```

### Logging and Identification

- In each new production `.cpp` outside `models/`, place the module identifier after the includes and before implementation code.

```cpp
MODULE_IDENTIFICATION("qlog.<folder>.<classname_lowercase>");
```

- Start every new or modified out-of-line production function with `FCT_IDENTIFICATION;` wherever meaningful, including constructors, destructors, slots, and private helpers. Test and model files follow adjacent conventions and need neither macro unless explicitly requested.
- Log diagnostically useful input parameters immediately after the function identifier when they help trace behavior.

```cpp
FCT_IDENTIFICATION;
qCDebug(function_parameters) << parameter1 << parameter2;
```

- Never log secrets or credentials. Avoid large payloads, high-frequency values, and hot-loop logging without a concrete diagnostic need.
- Use `qCDebug(runtime)` selectively for useful state, decisions, and transitions. Avoid duplicate or routine noise.
- Use `qCWarning(runtime)` for recoverable warnings and categorized critical logging for serious failures. Do not add uncategorized `qDebug()`, `qWarning()`, `std::cout`, or `std::cerr` in production.

### Signals and Slots

Use typed C++ connections. Do not add `SIGNAL()` or `SLOT()` macro connections.

```cpp
connect(source, &Source::signalName, target, &Target::slotName);
```

Connect directly when forwarding unchanged arguments. Use lambdas for argument adaptation or local behavior. Prefer existing notification paths and avoid broad rewiring.

### Ownership, Threads, and Reentrancy

- Prefer QObject parent-child ownership. Keep parent and child in the same thread, including during moves. Do not manually delete parent-owned objects or duplicate Qt cleanup.
- Raw pointers are acceptable for non-owning references. Use owning smart pointers only for explicit ownership where Qt parenting is unsuitable.
- For shared access, establish one owner and check construction and destruction order. Encode lifetime requirements in the API before considering any global pointer or registry.
- Do not introduce `QCoreApplication::processEvents()`, a nested `QEventLoop`, or `Qt::BlockingQueuedConnection` unless a verified requirement makes one unavoidable. Keep such use local and document the specific reentrancy or deadlock constraint.

### Internationalization

- Use `tr()` for every user-visible C++ string in every layer, including errors, status text, model data, service responses, import/export feedback, and messages passed to the GUI. Keep user-visible `.ui` text translatable.
- Translation catalogs are maintained manually at release time. Leave `i18n/*.ts` unchanged unless explicitly asked to maintain translations.

### Portability

Check code, tests, build scripts, and UI against supported Qt5 and Qt6 minor versions on Linux, Windows, and macOS. Consider compiler and linker differences, dependency paths, file handling, and platform APIs. Prefer shared APIs. Use `#if QT_VERSION` only for small, local, behaviorally equivalent differences when required.

| Avoid in new code | Use |
| --- | --- |
| `QRegExp` | `QRegularExpression` |
| `QString::sprintf()` | `QString::asprintf()` |
| `QString::null` | `QString()` |
| `QStringRef` | `QStringView` or `QString` |
| `QLinkedList` | `QList` |
| `QHash::insertMulti()` | `QMultiHash` |
| `QMap::insertMulti()` | `QMultiMap` |
| `QDesktopWidget` | `QScreen` or `QApplication::primaryScreen()` |
| `QFontMetrics::width()` | `horizontalAdvance()` with a compatibility guard where required |
| `QWheelEvent::delta()` | `angleDelta().y()` |
| `QMouseEvent::pos()` | `position().toPoint()` with a Qt version guard where required |
| `Qt::MidButton` | `Qt::MiddleButton` |

## SQL and Database Rules

- Use prepared queries and `bindValue()` for data. Never concatenate data or user input into SQL. Use only controlled, validated identifiers when binding is impossible.
- Check database open, `prepare()`, `exec()`, transaction, commit, and rollback results when correctness depends on them. Log failures with `qCWarning(runtime)` and the relevant `query.lastError()` or database error.
- Roll back failed partial writes and propagate write failures to callers that depend on the result.
- Access each `QSqlDatabase` connection and its queries only in the owning thread. Create a separate named connection in each thread needing database access.
- Follow [res/sql/AGENTS.md](res/sql/AGENTS.md) for every schema or data migration, including updates that only change stored values.

## Project Integration

- Register production `.cpp`, `.h`, and `.ui` files in `SOURCES`, `HEADERS`, and `FORMS` in `QLog.pro` and embedded resources in the appropriate `.qrc`.
- When production dependencies change, check the standalone test projects that compile the affected sources as described in [tests/AGENTS.md](tests/AGENTS.md).
- Update declarations, definitions, callers, `.ui` connections, resources, and build files consistently when renaming. Remove unused declarations, resources, branches, and incomplete wiring introduced by the change.
- Edit authoritative sources. Never hand-edit generated files such as `Makefile`, `ui_*.h`, `moc_*`, `qrc_*`, object files, or output under `build/`. Regenerate in `build/`.
- New third-party libraries, bundled sources, runtime executables, system services, and package dependencies require explicit approval. Verify Qt5/Qt6 support, platform availability, packaging impact, maintenance, and license compatibility before adding them.

### Runtime Providers

When changing Activity, antenna, or station profiles, or rig or rotator status, review the corresponding `ActivityRuntimeProvider`, `AntennaRuntimeProvider`, `StationRuntimeProvider`, `RigRuntimeProvider`, or `RotatorRuntimeProvider`.
Expose fields relevant to LLM decisions through the existing bridge. Update getters and metadata when meaning, availability, units, or relationships change. Collect values in the authoritative owner's thread and keep metadata in fixed English. QLog defines these fields and metadata. The generic QLog-MCP client normally needs no change for additional fields.
