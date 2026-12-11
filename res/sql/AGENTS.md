# QLog SQL Migration Agent Instructions

These rules apply to schema and data migration files in `res/sql/` and supplement the repository-root `AGENTS.md`.

Before writing a migration, inspect the most recent comparable migration and the current schema. Identify triggers, indexes, and views that depend on the affected tables or columns. Follow the established pattern for preserving or recreating them.

For every new migration, including data-only updates, complete these steps.

- Add the next sequential `migration_NNN.sql` file and register it in `res/res.qrc`.
- Increment `DBSchemaMigration::latestVersion`. Check that it matches the new file number independently of the test loop, which uses the same limit as the application.
- Add a step to `DBSchemaMigration::functionMigration()` only when the transformation cannot be applied safely through QLog's SQL loader.
- Update the non-GUI migration tests to cover the intended change and representative data that must remain unchanged.

## Migration Safety

- Keep migrations forward-only and deterministic for every supported existing schema version.
- Preserve existing user data and explicitly handle failure and rollback of partial transformations.
- Verify the upgrade through `DBSchemaMigration::run()` on a populated test database from an earlier version. Check the expected version, changed and preserved values, and affected triggers, indexes, and views.
- Prefer SQL for schema and set-based data changes. Check statements against `DBSchemaMigration::runSqlFile()`, which splits input at semicolons even inside trigger bodies.
- Do not edit an already released migration to change deployed behavior; add a new migration unless the user explicitly confirms that the migration has never shipped.
- Avoid relying on SQLite behavior or syntax without checking compatibility with the SQLite versions bundled or used across QLog's supported platforms.
