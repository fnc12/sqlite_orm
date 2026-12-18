# Serialization

> Purpose: tell users of sqlite_orm how to turn a database into bytes in memory and a storage back from them.
>
> Intention: the user documentation of `serialize()`, `deserialize()` and `deserialize_readonly()` of a storage,
> built on SQLite's [`sqlite3_serialize()` and `sqlite3_deserialize()`](https://sqlite.org/c3ref/serialize.html):
> what they require, what they return and own, and how they combine with `make_storage()`, `open_forever()` and
> `sync_schema()`. The example it refers to is `examples/serialize.cpp`.

## Requirements

`sqlite3_serialize()` and `sqlite3_deserialize()` exist as of SQLite 3.23.0. Until 3.36.0 SQLite has them only when
built with `SQLITE_ENABLE_DESERIALIZE`; since 3.36.0 it has them unless built with `SQLITE_OMIT_DESERIALIZE`.
sqlite_orm reads these macros and the version from `<sqlite3.h>` and defines `SQLITE_ORM_DESERIALIZE_SUPPORTED`
when the functions are there. Otherwise calling one of the member functions below fails to compile with a
`static_assert` naming what is missing. A distribution that omits the functions has to define the macro in a
header the consumer sees, as vcpkg does; otherwise sqlite_orm cannot tell, and the program fails to link.

## Usage

```cpp
auto storage = make_storage("app.db", make_table("users", ...));

std::vector<char> bytes = storage.serialize();  //  database "main"; or serialize("aux") for an attached one

auto copy = make_storage("", make_table("users", ...));
copy.deserialize(bytes);           //  a writable copy
copy.sync_schema();                //  as with any database
copy.deserialize_readonly(bytes);  //  a read-only copy
```

### `serialize(schemaName = "main")`

Returns the database as the bytes of an SQLite database file, the same bytes the database would have on disk.
They are a `std::vector<char>`, which is how sqlite_orm maps a BLOB: they can be bound or stored in a BLOB column
directly. SQLite's memory is copied and freed inside; no raw pointer leaves the function.

- Any storage works: in-memory, a database file opened forever or opened on demand (the file is opened for the call
  only).
- A database without pages gives empty bytes. Whether a fresh empty database has pages depends on the SQLite version:
  3.37 serializes it as no bytes, 3.51 as one empty page. Both deserialize into an empty database.
- An unknown schema throws `std::system_error` with `SQLITE_ERROR`. `temp` that has not been used yet gives empty
  bytes.
- Any other failure throws `std::system_error` with the code SQLite reports, e.g. `SQLITE_BUSY` while another
  connection holds an exclusive lock on the database file: retry later or set `busy_timeout()`.

### `deserialize(bytes, schemaName = "main")` and `deserialize_readonly(bytes, schemaName = "main")`

Replace the database with a copy of `bytes`. The copy is allocated with `sqlite3_malloc64()` and handed to SQLite
with `SQLITE_DESERIALIZE_FREEONCLOSE`, so the caller's vector can go away right after the call. `deserialize()`
passes `SQLITE_DESERIALIZE_RESIZEABLE`: the database grows with writes like any other.
`deserialize_readonly()` passes `SQLITE_DESERIALIZE_READONLY` instead: writes fail with `SQLITE_READONLY`.

- The database lives in the storage's connection only, so the storage keeps that connection open from now on, as
  with `open_forever()`. Without it a storage opening its database file on demand would lose the database at the
  end of the call.
- A database file the schema was opened from is left untouched; the storage works with the copy in memory.
  To write the copy to a file, use `backup_to()`.
- Bytes of a database in WAL mode (`PRAGMA journal_mode = WAL`; bytes 18 and 19 of the header are 2) load in
  rollback journal mode: an in-memory database has no WAL, and SQLite cannot open such bytes as they are
  (`SQLITE_CANTOPEN`). `deserialize()` changes the two bytes to 1 in its copy; `serialize()` returns the bytes as
  they are.
- The tables are the ones in the bytes, whatever the storage declares. `sync_schema()` brings them to the storage's
  schema as usual; on bytes from a storage with the same schema it reports `already_in_sync` for every table.
- The usual way to get a storage from bytes is an in-memory storage:
  `auto storage = make_storage("", ...); storage.deserialize(bytes);`.
- The connection-wide settings of the storage stay: user-defined functions, collations, limits, the busy handler and
  `PRAGMA foreign_keys`.
- Errors throw `std::system_error` and leave the database as it was: bytes that do not start with the header of an
  SQLite database file (`SQLITE_NOTADB`), an unknown schema and `temp` (`SQLITE_ERROR`). Bytes with a valid header
  but corrupt contents are found by SQLite when it reads them (`SQLITE_CORRUPT`).
- Call them from a single-threaded context, as `open_forever()`.

`async_storage` mirrors the three functions as `co_await storage.serialize()` and so on.
