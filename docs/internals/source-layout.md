# Source layout

Where a header under `dev/` belongs, folder by folder: what belongs there, where its boundary
to the neighbouring folders runs, and a few examples. Read this before adding, moving or
renaming a header. Traits and algorithms follow [the vocabulary layer](vocabulary-layer.md),
which takes precedence where both apply.

## Schema and DSL

- `dev/schema/` - The definitions of database objects: tables, columns, views, virtual tables,
  indexes, triggers (`ordinary_table.h`, `column.h`, `virtual_table.h`, ...); one header per constraint
  in `constraints/`, and beside them one header per virtual table module for that module's options
  (`fts5_options.h`), which move into a folder of their own once a second module's options arrive;
  algorithms across the whole schema in `algorithms/` (`sync_order.h`, `table_lookup.h`).
- `dev/ast/` - The nodes of queries, DML and other statements and their clauses and
  expressions (`select_t`, `where`, `binary_condition.h`, `join.h`, ...), including the call
  nodes of functions (`builtin_function.h`, `app_function.h` for application-defined ones);
  one header per CRUD statement kind in `crud/`, in both its object and raw DML spellings, with
  the clause nodes only it takes (`into`, `set`, `upsert_clause`).
- `dev/builtin/` - The stock instances SQLite provides of the kinds of named objects
  applications can register more of: the built-in SQL functions in `functions/`, one header
  per family as SQLite documents them (definitions, not nodes), the collations
  (`collations.h`), the VFS names (`vfs.h`), and in `dbos/` the database objects - the schema
  table, the eponymous virtual tables, their bundles (`make_builtin_tables()`,
  `make_pragma_tables()`) and the virtual table modules (fts5, rtree). Enums of grammar
  keywords or PRAGMA values do not belong here; they stay with their nodes or settings.
- `dev/cte_db_objects.h` - The database objects of a WITH clause: its CTEs mapped as tables,
  prepended to the schema's.

## Vocabulary and traversal

- `dev/vocabulary/` - Traits, projections and algorithms classifying a single node; its
  manifests `dev/node_definitions.h` and `dev/node_algorithm_definitions.h` sit next to it.
- `dev/traversal/` - Walking an expression tree: `ast_iterator.h` visits its nodes,
  `node_tuple.h` flattens it into a tuple. Traversal, not vocabulary: neither classifies a node.

## From expressions to SQL and values

- `dev/serialization/` - Writing SQL text: the statement serializer, its context, quoting
  (`quoting.h`), the streaming of SQL text (`streaming.h`), and the collectors walking an
  expression for what serialization needs (`table_name_collector.h`). The storage and the nodes
  that serialize their own entries use them too. The customization points it calls belong to
  type mapping and marshaling.
- `dev/type_mapping/` - The type-level mapping of C++ types onto SQLite's, as public
  customization points: the declared SQLite type (`type_printer.h`), nullability
  (`type_is_nullable.h`, `is_std_ptr.h`). Converting values is not type mapping but marshaling.
- `dev/marshaling/` - Moving values across the boundary to the C library, in both directions:
  the public customization points binding, extracting and printing values (`statement_binder.h`,
  `row_extractor.h`, `field_printer.h`), what assembles or disassembles several values at once
  (`parameter_binders.h`, `struct_extractor.h`, `values_to_tuple.h`), and the pointer-passing
  interface's values (`pointer_passing.h`, the `"carray"` pointer type in
  `carray_pointer_passing.h`), which exist only to be bound and extracted.
- `dev/result_set/` - What a query yields and how it is iterated: the C++ result type of an
  expression (`column_result.h`), the column expressions of a select (`column_expression.h`)
  and the references to them (`column_reference.h`), the lazy views over a select or the
  objects of a table (`result_set_view.h`, `mapped_view.h`), and the cursor that fetches the rows
  of such a view one at a time from a coroutine (`async_cursor.h`).

## Execution

- `dev/execution/` - Running SQL against a live database, i.e. what holds or drives the state
  of a connection: the connection and its options (`connection_holder.h`), transactions
  (`transaction_guard.h`), PRAGMAs and their values (`pragma.h`), prepared statements
  (`prepared_statement.h`), the function runtime (`udf_proxy.h`), the storage on top
  (`storage.h`, `storage_base.h`), and the asynchronous storage over it
  (`async_storage.h`). The VFSes sqlite_orm implements go in `vfs/`: the one routing a
  connection's file I/O through the asynchronous runtime (`async_vfs.h`); SQLite's own
  VFSes are named in `dev/builtin/vfs.h`. Converting values and iterating result rows also happen at
  runtime, but are marshaling and result sets.

## Foundations

- `dev/sqlite3/` - sqlite_orm's interface to the SQLite C library, under the umbrella
  `dev/sqlite3_interface.h`: the configuration derived from `<sqlite3.h>`, the types
  republished from it (`sqlite3_types.h`), its result codes as `std::error_code`s, deleters,
  the destructor callback convention (`sqlite3_xdestroy.h`) and statement execution. A header
  belongs here only if both hold: it depends on nothing in sqlite_orm but `functional/` and
  other `sqlite3/` headers, and its content is the C library's vocabulary - handles, calls,
  result codes, callback conventions - rather than sqlite_orm's own concepts. Merely using the
  C API does not qualify: `prepared_statement.h` owns a `sqlite3_stmt`, but is a storage concept
  carrying a DSL expression.
- `dev/config/` - The configuration, macros only: the public set in `config.h`, one header per
  tier (the toolchain detection, the SQLite features of `sqlite3/sqlite3_config.h` and
  sqlite_orm's capability macros `SQLITE_ORM_WITH_*`), also published as
  `<sqlite_orm/sqlite_orm_config.h>` for consumers of the named module, the macros sqlite_orm's
  own code is spelled with in `internal_macros.h`, and the `prologue.h`/`epilogue.h` pair around
  the library. `toolchain/` holds the detection of the C++ language, standard library, compiler
  and platform sqlite_orm is used with, the check of its prerequisites, and in
  `compiler_quirks.h` the internal tier: the workarounds for compiler defects, published with the
  rest only because the public tiers rest on them.
- `dev/functional/` - General-purpose C++ utilities with no SQL or DSL meaning: the prelude
  `cxx_universal.h` that the umbrella header includes after the configuration,
  stand-ins in `cxx_polyfill/` for standard library facilities the C++ version in use lacks,
  metaprogramming in `mpl/`, reflection helpers (`meta_util.h`), pointer-to-member mechanics
  (`member_traits.h`, `field_of.h`), in `tuple_helper/` type- and value-level operations on
  `std::tuple`, and in `coroutines/` coroutine types and their helpers (`task.h`, `when_all.h`,
  `fire_and_forget.h`, `result_box.h`).
- `dev/async/` - The asynchronous runtime, with no SQL or storage meaning: the event loop of a
  thread (`io_context.h`) and of several threads (`io_pool.h`), the scheduler running fibers on
  one thread (`scheduler.h`), the I/O requests they wait for (`io_operation.h`) and the engine
  submitting them (`io_uring_engine.h`), and the fibers in `fiber/`.
