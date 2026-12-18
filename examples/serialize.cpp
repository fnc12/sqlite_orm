/**
 *  This example demonstrates turning a database into bytes in memory and a storage back from them.
 *
 *  `storage.serialize()` returns a database as the bytes of an SQLite database file, e.g. to write it into a file
 *  format of the application, send it over the network or keep it in a BLOB column.
 *  `storage.deserialize(bytes)` makes a database of a copy of the bytes, which then lives in the storage's connection.
 *
 *  Both require `sqlite3_serialize()` and `sqlite3_deserialize()`: SQLite 3.36.0 or newer built without
 *  SQLITE_OMIT_DESERIALIZE, or SQLite 3.23.0 or newer built with SQLITE_ENABLE_DESERIALIZE.
 *
 *  For information about serialization see https://sqlite.org/c3ref/serialize.html
 */

#include <sqlite_orm/sqlite_orm.h>
#include <sqlite_orm/sqlite_orm_config.h>

#ifdef SQLITE_ORM_DESERIALIZE_SUPPORTED
#define ENABLE_THIS_EXAMPLE
#endif

#ifdef ENABLE_THIS_EXAMPLE
#include <iostream>
#include <string>
#include <system_error>
#include <vector>

using namespace sqlite_orm;
using std::cout;
using std::endl;

struct Marker {
    int id = 0;
    std::string name;
    double latitude = 0;
    double longitude = 0;
};

auto make_markers_storage(const std::string& path) {
    return make_storage(path,
                        make_table("markers",
                                   make_column("id", &Marker::id, primary_key()),
                                   make_column("name", &Marker::name),
                                   make_column("latitude", &Marker::latitude),
                                   make_column("longitude", &Marker::longitude)));
}
#endif

int main() {
#ifdef ENABLE_THIS_EXAMPLE
    std::vector<char> bytes;
    {
        auto storage = make_markers_storage(":memory:");
        storage.sync_schema();
        storage.insert(Marker{0, "Almaty", 43.24, 76.89});
        storage.insert(Marker{0, "Astana", 51.17, 71.45});

        //  the whole database, with its schema, as the bytes of a database file
        bytes = storage.serialize();
        cout << "serialized " << bytes.size() << " bytes" << endl;
    }

    //  a copy of the bytes becomes the database of this storage; writes go to that copy
    auto storage = make_markers_storage(":memory:");
    storage.deserialize(bytes);
    storage.sync_schema();
    storage.insert(Marker{0, "Shymkent", 42.32, 69.59});
    for (auto& marker: storage.get_all<Marker>()) {
        cout << marker.id << ' ' << marker.name << ' ' << marker.latitude << ' ' << marker.longitude << endl;
    }

    //  a read-only database: reading works, writing throws
    auto readonlyStorage = make_markers_storage(":memory:");
    readonlyStorage.deserialize_readonly(bytes);
    cout << "markers in the read-only copy: " << readonlyStorage.count<Marker>() << endl;
    try {
        readonlyStorage.insert(Marker{0, "Taraz", 42.90, 71.37});
    } catch (const std::system_error& e) {
        cout << "read-only: " << e.what() << endl;
    }
#endif  //  ENABLE_THIS_EXAMPLE
    return 0;
}
