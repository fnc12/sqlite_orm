#include <catch2/catch_all.hpp>
#include <sqlite_orm/sqlite_orm.h>
#include <sqlite_orm/sqlite_orm_config.h>

#include "catch_matchers.h"

#ifdef SQLITE_ORM_DESERIALIZE_SUPPORTED
#include <cstdio>  //  std::remove
#include <map>  //  std::map
#include <string>  //  std::string
#include <system_error>  //  std::system_error
#include <vector>  //  std::vector

using namespace sqlite_orm;

namespace {
    struct User {
        int64 id = 0;
        std::string name;

#ifdef SQLITE_ORM_CPP_DEFAULT_COMPARISONS_SUPPORTED
        friend bool operator==(const User&, const User&) = default;
#else
        friend bool operator==(const User& lhs, const User& rhs) {
            return lhs.id == rhs.id && lhs.name == rhs.name;
        }
#endif
    };

    auto make_users_storage(const std::string& path) {
        return make_storage(
            path,
            make_table("users", make_column("id", &User::id, primary_key()), make_column("name", &User::name)));
    }

    const std::string sqliteHeader{"SQLite format 3\0", 16};
}

TEST_CASE("serialize") {
    using Catch::Matchers::Equals;

    const std::vector<User> users{{1, "Ann"}, {2, "Bob"}};

    SECTION("in-memory database") {
        auto storage = make_users_storage(":memory:");
        storage.sync_schema();
        storage.replace_range(users.begin(), users.end());

        const std::vector<char> bytes = storage.serialize();
        REQUIRE(bytes.size() == 8192);
        REQUIRE(std::string(bytes.data(), 16) == sqliteHeader);
        REQUIRE(storage.serialize("main") == bytes);
    }
    SECTION("database file") {
        const std::string path = "serialize.sqlite";
        std::remove(path.c_str());
        {
            auto storage = make_users_storage(path);
            storage.sync_schema();
            storage.replace_range(users.begin(), users.end());
        }
        auto storage = make_users_storage(path);
        const std::vector<char> bytes = storage.serialize();
        REQUIRE_FALSE(storage.is_opened());
        REQUIRE(bytes.size() == 8192);
        REQUIRE(std::string(bytes.data(), 16) == sqliteHeader);

        auto copy = make_users_storage(":memory:");
        copy.deserialize(bytes);
        REQUIRE_THAT(copy.get_all<User>(), Equals(users));
        std::remove(path.c_str());
    }
    SECTION("unknown schema") {
        auto storage = make_users_storage(":memory:");
        REQUIRE_THROWS_MATCHES(storage.serialize("nope"),
                               std::system_error,
                               ErrorCodeExceptionMatcher(sqlite_errc(SQLITE_ERROR)));
    }
    SECTION("temp schema not used yet") {
        auto storage = make_users_storage(":memory:");
        REQUIRE(storage.serialize("temp").empty());
    }
    SECTION("database file locked by another connection") {
        const std::string path = "serialize_busy.sqlite";
        std::remove(path.c_str());
        auto writer = make_users_storage(path);
        writer.sync_schema();
        writer.begin_exclusive_transaction();
        writer.replace_range(users.begin(), users.end());

        auto storage = make_users_storage(path);
        REQUIRE_THROWS_MATCHES(storage.serialize(),
                               std::system_error,
                               ErrorCodeExceptionMatcher(sqlite_errc(SQLITE_BUSY)));
        writer.rollback();
        std::remove(path.c_str());
    }
}

TEST_CASE("deserialize") {
    using Catch::Matchers::Equals;

    const std::vector<User> users{{1, "Ann"}, {2, "Bob"}};
    std::vector<char> bytes;
    {
        auto source = make_users_storage(":memory:");
        source.sync_schema();
        source.replace_range(users.begin(), users.end());
        bytes = source.serialize();
    }

    SECTION("round trip into in-memory database") {
        auto storage = make_users_storage("");
        storage.deserialize(bytes);
        REQUIRE_THAT(storage.get_all<User>(), Equals(users));
        REQUIRE(storage.sync_schema() ==
                std::map<std::string, sync_schema_result>{{"users", sync_schema_result::already_in_sync}});

        storage.insert(User{0, "Cid"});
        REQUIRE_THAT(storage.get_all<User>(), Equals(std::vector<User>{{1, "Ann"}, {2, "Bob"}, {3, "Cid"}}));
        REQUIRE(storage.serialize() != bytes);
    }
    SECTION("replaces the tables") {
        auto storage = make_storage(":memory:", make_table("other", make_column("id", &User::id)));
        storage.sync_schema();
        storage.deserialize(bytes);
        REQUIRE(storage.table_names() == std::vector<std::string>{"users"});
    }
    SECTION("database file stays untouched") {
        const std::string path = "deserialize.sqlite";
        std::remove(path.c_str());
        {
            auto storage = make_users_storage(path);
            storage.sync_schema();
            storage.insert(User{0, "File"});
        }
        {
            auto storage = make_users_storage(path);
            REQUIRE_FALSE(storage.is_opened());
            storage.deserialize(bytes);
            REQUIRE(storage.is_opened());
            storage.insert(User{0, "Cid"});
            REQUIRE(storage.count<User>() == 3);
        }
        auto storage = make_users_storage(path);
        REQUIRE_THAT(storage.get_all<User>(), Equals(std::vector<User>{{1, "File"}}));
        std::remove(path.c_str());
    }
    SECTION("database in WAL mode") {
        const std::string path = "deserialize_wal.sqlite";
        std::remove(path.c_str());
        std::vector<char> walBytes;
        {
            auto storage = make_users_storage(path);
            storage.open_forever();
            storage.pragma.journal_mode(journal_mode::WAL);
            storage.sync_schema();
            storage.replace_range(users.begin(), users.end());
            walBytes = storage.serialize();
        }
        REQUIRE(walBytes.at(18) == 2);
        REQUIRE(walBytes.at(19) == 2);

        auto storage = make_users_storage(":memory:");
        storage.deserialize(walBytes);
        REQUIRE_THAT(storage.get_all<User>(), Equals(users));
        storage.insert(User{0, "Cid"});
        REQUIRE(storage.count<User>() == 3);
        const std::vector<char> bytesAfter = storage.serialize();
        REQUIRE(bytesAfter.at(18) == 1);
        REQUIRE(bytesAfter.at(19) == 1);

        auto readonlyStorage = make_users_storage(":memory:");
        readonlyStorage.deserialize_readonly(walBytes);
        REQUIRE_THAT(readonlyStorage.get_all<User>(), Equals(users));
        std::remove(path.c_str());
        std::remove((path + "-wal").c_str());
        std::remove((path + "-shm").c_str());
    }
    SECTION("empty database") {
        auto empty = make_users_storage(":memory:");
        const std::vector<char> emptyBytes = empty.serialize();

        auto storage = make_users_storage(":memory:");
        storage.deserialize(bytes);
        storage.deserialize(emptyBytes);
        REQUIRE(storage.table_names().empty());
        REQUIRE(storage.sync_schema() ==
                std::map<std::string, sync_schema_result>{{"users", sync_schema_result::new_table_created}});
        storage.insert(User{0, "Ann"});
        REQUIRE_THAT(storage.get_all<User>(), Equals(std::vector<User>{{1, "Ann"}}));
    }
    SECTION("no bytes") {
        auto storage = make_users_storage(":memory:");
        storage.deserialize(bytes);
        storage.deserialize({});
        REQUIRE(storage.table_names().empty());
        REQUIRE(storage.serialize().empty());
    }
    SECTION("read-only") {
        auto storage = make_users_storage(":memory:");
        storage.deserialize_readonly(bytes);
        REQUIRE_THAT(storage.get_all<User>(), Equals(users));
        REQUIRE_THROWS_MATCHES(storage.insert(User{0, "Cid"}),
                               std::system_error,
                               ErrorCodeExceptionMatcher(sqlite_errc(SQLITE_READONLY)));
        REQUIRE(storage.serialize() == bytes);
    }
    SECTION("not a database") {
        auto storage = make_users_storage(":memory:");
        storage.deserialize(bytes);
        const std::vector<char> garbage{'h', 'e', 'l', 'l', 'o'};
        REQUIRE_THROWS_MATCHES(storage.deserialize(garbage),
                               std::system_error,
                               ErrorCodeExceptionMatcher(sqlite_errc(SQLITE_NOTADB)));
        REQUIRE_THAT(storage.get_all<User>(), Equals(users));
    }
    SECTION("unknown schema") {
        auto storage = make_users_storage(":memory:");
        REQUIRE_THROWS_MATCHES(storage.deserialize(bytes, "nope"),
                               std::system_error,
                               ErrorCodeExceptionMatcher(sqlite_errc(SQLITE_ERROR)));
    }
    SECTION("temp schema") {
        auto storage = make_users_storage(":memory:");
        REQUIRE_THROWS_MATCHES(storage.deserialize(bytes, "temp"),
                               std::system_error,
                               ErrorCodeExceptionMatcher(sqlite_errc(SQLITE_ERROR)));
    }
}
#endif
