#include <catch2/catch_all.hpp>
#include <cstdint>  //  std::int32_t
#include <sqlite3.h>
#include <sqlite_orm/sqlite_orm.h>
#include <sqlite_orm/sqlite_orm_config.h>

extern "C" int sqlite3_series_init(sqlite3*, char**, const sqlite3_api_routines*);

namespace {
    constexpr auto compareColumnName = [](const std::string* foundValue, std::string expectedValue) {
        if (!foundValue) {
            return false;
        }
        return *foundValue == expectedValue;
    };
}

using namespace sqlite_orm;

#ifdef SQLITE_ORM_FTS5_SUPPORTED
TEST_CASE("fts5 virtual table schema") {
    using Catch::Matchers::UnorderedEquals;
    struct Post {
        std::string title;
        std::string body;

        using hidden = fts5::hidden_fields_of<Post>;

#ifdef SQLITE_ORM_CPP_DEFAULT_COMPARISONS_SUPPORTED
        bool operator==(const Post&) const = default;
#else
        bool operator==(const Post& other) const {
            return this->title == other.title && this->body == other.body;
        }
#endif
    };
    constexpr auto post_table = c<Post>();

    auto virtualTable =
        make_virtual_table("posts", using_fts5(make_column("title", &Post::title), make_column("body", &Post::body)));

    SECTION("eponymous") {
        SECTION("definition") {
            REQUIRE(compareColumnName(virtualTable.find_column_name(&Post::title), std::string("title")));
            REQUIRE(compareColumnName(virtualTable.find_column_name(&Post::body), std::string("body")));
            REQUIRE(compareColumnName(virtualTable.find_column_name(&fts5::hidden::any), std::string("posts")));
            REQUIRE(compareColumnName(virtualTable.find_column_name(&fts5::hidden::rank), std::string("rank")));
        }
    }
    SECTION("storage") {

        /// CREATE VIRTUAL TABLE posts
        /// USING FTS5(title, body);
        auto storage = make_storage("", std::move(virtualTable));

        storage.sync_schema();
        storage.sync_schema_simulate();
        REQUIRE(storage.table_exists("posts"));

        const std::vector<Post> postsToInsert = {
            {"Learn SQlite FTS5", "This tutorial teaches you how to perform full-text search in SQLite using FTS5"},
            {"Advanced SQlite Full-text Search", "Show you some advanced techniques in SQLite full-text searching"},
            {"SQLite Tutorial", "Help you learn SQLite quickly and effectively"},
        };

        /// INSERT INTO posts(title,body)
        /// VALUES('Learn SQlite FTS5','This tutorial teaches you how to perform full-text search in SQLite using FTS5'),
        /// ('Advanced SQlite Full-text Search','Show you some advanced techniques in SQLite full-text searching'),
        /// ('SQLite Tutorial','Help you learn SQLite quickly and effectively');
        storage.insert_range(postsToInsert.begin(), postsToInsert.end());

        /// SELECT * FROM posts;
        auto posts = storage.get_all<Post>();

        //  check that all the posts are there
        REQUIRE_THAT(posts, UnorderedEquals(postsToInsert));

        /// SELECT *
        /// FROM posts
        /// WHERE posts MATCH 'fts5';
        auto specificPosts = storage.get_all<Post>(where(match<Post>("fts5")));
        decltype(specificPosts) expectedSpecificPosts = {
            {"Learn SQlite FTS5", "This tutorial teaches you how to perform full-text search in SQLite using FTS5"},
        };
        REQUIRE(specificPosts == expectedSpecificPosts);
        specificPosts = storage.get_all<Post>(where(match(post_table->*&fts5::hidden::any, "fts5")));
        REQUIRE(specificPosts == expectedSpecificPosts);
        specificPosts = storage.get_all<Post>(where(match(Post::hidden::any_field, "fts5")));
        REQUIRE(specificPosts == expectedSpecificPosts);
        specificPosts = storage.get_all<Post>(from(post_table("fts5")));
        REQUIRE(specificPosts == expectedSpecificPosts);

        ///    SELECT *
        ///    FROM posts
        ///    WHERE posts = 'fts5';
        auto specificPosts2 = storage.get_all<Post>(where(is_equal<Post>("fts5")));
        REQUIRE(specificPosts2 == specificPosts);
        specificPosts2 = storage.get_all<Post>(where(post_table->*Post::hidden::any_field == "fts5"));
        REQUIRE(specificPosts2 == specificPosts);

        ///    SELECT *
        ///    FROM posts
        ///    WHERE posts MATCH 'text'
        ///    ORDER BY rank;
        auto orderedPosts = storage.get_all<Post>(where(match<Post>("fts5")), order_by(rank()));
        orderedPosts =
            storage.get_all<Post>(where(match(Post::hidden::any_field, "fts5")), order_by(Post::hidden::rank_field));

        ///    SELECT highlight(posts, 0, '<b>', '</b>'),
        ///           highlight(posts, 1, '<b>', '</b>')
        ///    FROM posts
        ///    WHERE posts MATCH 'SQLite'
        ///    ORDER BY rank;
        ///
        auto highlightedPosts =
            storage.select(columns(highlight<Post>(0, "<b>", "</b>"), highlight<Post>(1, "<b>", "</b>")),
                           where(match<Post>("SQLite")),
                           order_by(rank()));
        highlightedPosts = storage.select(columns(highlight(Post::hidden::any_field, 0, "<b>", "</b>"),
                                                  highlight(Post::hidden::any_field, 1, "<b>", "</b>")),
                                          where(match(Post::hidden::any_field, "SQLite")),
                                          order_by(Post::hidden::rank_field));

        ///    SELECT snippet(posts, 0, '[', ']', '...', 10)
        ///    FROM posts
        ///    WHERE posts MATCH 'fts5';
        ///
        ///    the title of the only matching post is short enough to come back whole,
        ///    which keeps the expectation independent of the snippet-picking algorithm
        auto snippets = storage.select(snippet(Post::hidden::any_field, 0, "[", "]", "...", 10),
                                       where(match(Post::hidden::any_field, "fts5")));
        decltype(snippets) expectedSnippets{"Learn SQlite [FTS5]"};
        REQUIRE(snippets == expectedSnippets);

        ///    SELECT bm25(posts), bm25(posts, 10.0, 5.0)
        ///    FROM posts
        ///    WHERE posts MATCH 'fts5'
        ///    ORDER BY bm25(posts);
        auto ranks = storage.select(columns(bm25(Post::hidden::any_field), bm25(Post::hidden::any_field, 10.0, 5.0)),
                                    where(match(Post::hidden::any_field, "fts5")),
                                    order_by(bm25(Post::hidden::any_field)));
        REQUIRE(ranks.size() == 1);
        //  the exact scores depend on the SQLite version; better matches make them more negative
        REQUIRE(std::get<0>(ranks[0]) < 0.0);
        REQUIRE(std::get<1>(ranks[0]) < 0.0);
    }
}

#if SQLITE_VERSION_NUMBER >= 3034000  //  the `trigram` tokenizer was added in SQLite 3.34.0
TEST_CASE("issue1410") {
    struct NormalTable {
        int64 id;
        std::string text;
        int otherValue;
    };

    struct SearchTable {
        int64 normal_table_id;
        std::string text;
    };

    auto storage =
        make_storage("",
                     make_table("normal_table",
                                make_column("id", &NormalTable::id, primary_key().autoincrement()),
                                make_column("path", &NormalTable::text),
                                make_column("other_value", &NormalTable::otherValue)),

                     make_virtual_table("search_table",
                                        using_fts5(make_column("text", &SearchTable::text),
                                                   make_column("normal_table_id", &SearchTable::normal_table_id),
                                                   tokenize("trigram"))));
    storage.sync_schema();
    auto rows = storage.iterate<NormalTable>(
        where(eq(&NormalTable::id, select(&SearchTable::normal_table_id, where(match<SearchTable>("Some Text"))))));

    for (const auto& row: rows) {
        std::ignore = row;
    }  // must compile
}
#endif
#endif

#ifdef SQLITE_ORM_DBSTAT_SUPPORTED
TEST_CASE("dbstat virtual table schema") {
    SECTION("eponymous") {
        SECTION("definition") {
            auto virtualTable = make_dbstat_table();
            REQUIRE(compareColumnName(virtualTable.find_column_name(&dbstat::name), "name"));
            REQUIRE(compareColumnName(virtualTable.find_column_name(&dbstat::pgsize), "pgsize"));
            REQUIRE(compareColumnName(virtualTable.find_column_name(&dbstat::hidden::schema), "schema"));
#if SQLITE_VERSION_NUMBER >= 3031000
            REQUIRE(compareColumnName(virtualTable.find_column_name(&dbstat::hidden::aggregate), "aggregate"));
#endif
        }
        SECTION("storage") {
            auto storage = make_storage("", make_dbstat_table());
            storage.sync_schema();
            // eponymous virtual tables must not get created
            REQUIRE_FALSE(storage.table_exists("dbstat"));

            auto dbstatRows = storage.get_all<dbstat>();
            REQUIRE(dbstatRows.size() == 0);

            dbstatRows = storage.get_all<dbstat>(where(dbstat_table->*&dbstat::hidden::schema == "main"));
            REQUIRE(dbstatRows.size() == 0);

#ifdef SQLITE_ORM_WITH_CPP20_ALIASES
            dbstatRows = storage.select(object<dbstat_table>(), from(dbstat_table("main")));
            REQUIRE(dbstatRows.size() == 0);
#endif
        }
    }

    SECTION("virtual table instance") {
        struct mystat : dbstat {};
        constexpr auto mystat_table = c<mystat>();

        SECTION("definition") {
            auto virtualTable = make_virtual_table<mystat>("mystat", using_dbstat());
            REQUIRE(compareColumnName(virtualTable.find_column_name(&dbstat::name), "name"));
            REQUIRE(compareColumnName(virtualTable.find_column_name(&dbstat::pgsize), "pgsize"));
            REQUIRE(compareColumnName(virtualTable.find_column_name(&dbstat::hidden::schema), "schema"));
        }
        SECTION("storage") {
            auto storage = make_storage("", make_virtual_table<mystat>("mystat", using_dbstat()));
            storage.sync_schema();
            storage.sync_schema_simulate();
            REQUIRE(storage.table_exists("mystat"));
            REQUIRE_FALSE(storage.table_exists("dbstat"));

            auto mystatRows = storage.get_all<mystat>();
            REQUIRE(mystatRows.size() == 1);

            mystatRows = storage.get_all<mystat>(where(mystat_table->*&dbstat::hidden::schema == "main"));
            REQUIRE(mystatRows.size() == 1);
        }
    }
}
#endif

#if SQLITE_VERSION_NUMBER >= 3008012
TEST_CASE("generate_series virtual table schema") {
    using Catch::Matchers::Equals, Catch::Matchers::UnorderedEquals;

    SECTION("eponymous") {
        SECTION("definition") {
            auto virtualTable = make_generate_series_table();
            REQUIRE(compareColumnName(virtualTable.find_column_name(&generate_series::value), "value"));
            REQUIRE(compareColumnName(virtualTable.find_column_name(&generate_series::hidden::step), "step"));
        }
        SECTION("storage") {
            struct Customer {
                int64 id = 0;
                std::string name;
            };
            constexpr auto customer_table = c<Customer>();

            auto storage = make_storage("",
                                        make_generate_series_table(),
                                        make_table("customer",
                                                   make_column("id", &Customer::id, primary_key()),
                                                   make_column("name", &Customer::name)),
                                        on_open([](sqlite3* db) {
                                            sqlite3_series_init(db, nullptr, nullptr);
                                        }));
            storage.sync_schema();
            storage.insert(into<Customer>(),
                           columns(&Customer::id, &Customer::name),
                           values(std::tuple(1, "c1"),
                                  std::tuple(100, "c100"),
                                  std::tuple(15000, "c15000"),
                                  std::tuple(15100, "c15100"),
                                  std::tuple(20100, "c20100")));
            SECTION("eponymous") {
                // eponymous virtual tables must not get created
                REQUIRE_FALSE(storage.table_exists("generate_series"));
            }
            SECTION("equivalent query") {
                auto rows = storage.select(&generate_series::value,
                                           where(c(&generate_series::hidden::start) == 5 and
                                                 c(&generate_series::hidden::stop) == 30 and
                                                 c(&generate_series::hidden::step) == 5));
                REQUIRE_THAT(rows, Equals(std::vector<int>{5, 10, 15, 20, 25, 30}));
            }
            SECTION("series") {
                auto sql = storage.dump(select(&generate_series::value, from(generate_series_table(5, 30, 5))), true);
                auto rows = storage.select(&generate_series::value, from(generate_series_table(5, 30, 5)));
                REQUIRE_THAT(rows, Equals(std::vector<int>{5, 10, 15, 20, 25, 30}));
            }
            SECTION("random") {
                auto rows = storage.select(sqlite_orm::random(), from(generate_series_table(1, 6)));
                REQUIRE(rows.size() == 6);
            }
            SECTION("customer 1") {
                auto rows = storage.select(
                    &Customer::name,
                    from(customer_table, generate_series_table(10000, 20000, 100)),
                    where(customer_table->*&Customer::id == generate_series_table->*&generate_series::value));
                REQUIRE_THAT(rows, UnorderedEquals(std::vector<std::string>{"c15000", "c15100"}));
            }
            SECTION("customer 2") {
                auto rows = storage.select(&Customer::name,
                                           from(customer_table),
                                           where(in(customer_table->*&Customer::id,
                                                    select(generate_series_table->*&generate_series::value,
                                                           from(generate_series_table(10000, 20000, 100))))));
                REQUIRE_THAT(rows, UnorderedEquals(std::vector<std::string>{"c15000", "c15100"}));
            }
        }
    }
}
#endif

#if SQLITE_VERSION_NUMBER >= 3016000 && defined(SQLITE_ORM_CPP_REFLECTION_SUPPORTED)
TEST_CASE("pragma_table_info virtual table") {
    using Catch::Matchers::Equals;
    using row_type = std::tuple<int, std::string, std::string, bool, std::string, int>;
    constexpr auto to_tuple = [](const table_info& row) {
        return row_type{row.cid, row.name, row.type, row.notnull, row.dflt_value, row.pk};
    };
    struct User {
        int64 id = 0;
        std::string name;
        std::string nickname;
    };

    auto storage = make_storage("",
                                make_pragma_tables(),
                                make_table("users",
                                           make_column("id", &User::id, primary_key()),
                                           make_column("name", &User::name, default_value("")),
                                           make_column("nickname", &User::nickname)));
    storage.sync_schema();

    SECTION("eponymous") {
        REQUIRE(storage.tablename<table_info>() == "pragma_table_info");
        REQUIRE_FALSE(storage.table_exists("pragma_table_info"));
    }
    SECTION("table-valued function") {
        auto rows = storage.select(&table_info::name, from(pragma_table_info("users")));
        REQUIRE_THAT(rows, Equals(std::vector<std::string>{"id", "name", "nickname"}));
    }
    SECTION("schema argument") {
        auto rows = storage.select(&table_info::name, from(pragma_table_info("users", "main")));
        REQUIRE_THAT(rows, Equals(std::vector<std::string>{"id", "name", "nickname"}));
    }
    SECTION("objects") {
        auto rows = storage.select(object<table_info>(), from(pragma_table_info("users")));
        auto expected = storage.pragma.table_info("users");
        std::vector<row_type> actualRows;
        std::vector<row_type> expectedRows;
        for (const auto& row: rows) {
            actualRows.push_back(to_tuple(row));
        }
        for (const auto& row: expected) {
            expectedRows.push_back(to_tuple(row));
        }
        REQUIRE_THAT(actualRows, Equals(expectedRows));
    }
    SECTION("hidden columns") {
        auto names = storage.select(&table_info::name, where(c(&table_info::hidden::arg) == "users"));
        REQUIRE_THAT(names, Equals(std::vector<std::string>{"id", "name", "nickname"}));

        auto args = storage.select(&table_info::hidden::arg, from(pragma_table_info("users")));
        REQUIRE_THAT(args, Equals(std::vector<std::string>{"users", "users", "users"}));
    }
    SECTION("default value") {
        //  `DEFAULT ''` is reported as the SQL expression text `''`, no default as an empty string (NULL)
        auto rows =
            storage.select(columns(&table_info::name, &table_info::dflt_value), from(pragma_table_info("users")));
        REQUIRE_THAT(
            rows,
            Equals(std::vector<std::tuple<std::string, std::string>>{{"id", ""}, {"name", "''"}, {"nickname", ""}}));
    }
}

#if SQLITE_VERSION_NUMBER >= 3026000
TEST_CASE("pragma_table_xinfo virtual table") {
    using Catch::Matchers::Equals;
    using row_type = std::tuple<int, std::string, std::string, bool, std::string, int, int>;
    constexpr auto to_tuple = [](const table_xinfo& row) {
        return row_type{row.cid, row.name, row.type, row.notnull, row.dflt_value, row.pk, row.hidden};
    };
    struct User {
        int64 id = 0;
        std::string name;
    };

    auto storage = make_storage(
        "",
        make_pragma_tables(),
        make_table("users", make_column("id", &User::id, primary_key()), make_column("name", &User::name)));
    storage.sync_schema();

    SECTION("eponymous") {
        REQUIRE(storage.tablename<table_xinfo>() == "pragma_table_xinfo");
        REQUIRE_FALSE(storage.table_exists("pragma_table_xinfo"));
    }
    SECTION("table-valued function") {
        auto rows =
            storage.select(columns(&table_xinfo::name, &table_xinfo::hidden), from(pragma_table_xinfo("users")));
        REQUIRE_THAT(rows, Equals(std::vector<std::tuple<std::string, int>>{{"id", 0}, {"name", 0}}));
    }
    SECTION("objects") {
        auto rows = storage.select(object<table_xinfo>(), from(pragma_table_xinfo("users", "main")));
        auto expected = storage.pragma.table_xinfo("users");
        std::vector<row_type> actualRows;
        std::vector<row_type> expectedRows;
        for (const auto& row: rows) {
            actualRows.push_back(to_tuple(row));
        }
        for (const auto& row: expected) {
            expectedRows.push_back(to_tuple(row));
        }
        REQUIRE_THAT(actualRows, Equals(expectedRows));
    }
    SECTION("hidden columns") {
        auto names = storage.select(
            &table_xinfo::name,
            where(c(&table_xinfo::hidden::arg) == "users" and c(&table_xinfo::hidden::schema) == "main"));
        REQUIRE_THAT(names, Equals(std::vector<std::string>{"id", "name"}));
    }
    SECTION("join with hidden columns of the same name") {
        auto names =
            storage.select(&table_xinfo::name,
                           inner_join<table_info>(on(c(&table_info::name) == &table_xinfo::name)),
                           where(c(&table_xinfo::hidden::arg) == "users" and c(&table_info::hidden::arg) == "users"));
        REQUIRE_THAT(names, Equals(std::vector<std::string>{"id", "name"}));
    }
}
#endif
#endif

#ifdef SQLITE_ORM_RTREE_SUPPORTED
TEST_CASE("rtree virtual table schema") {
    struct DemoIndex {
        int64 id;
        float minX;
        float maxX;
        float minY;
        float maxY;
    };

    auto virtualTable = make_virtual_table("demo_index",
                                           using_rtree(make_column("id", &DemoIndex::id, primary_key()),
                                                       make_column("minX", &DemoIndex::minX),
                                                       make_column("maxX", &DemoIndex::maxX),
                                                       make_column("minY", &DemoIndex::minY),
                                                       make_column("maxY", &DemoIndex::maxY)));

    SECTION("eponymous") {
        SECTION("definition") {
            REQUIRE(compareColumnName(virtualTable.find_column_name(&DemoIndex::id), "id"));
            REQUIRE(compareColumnName(virtualTable.find_column_name(&DemoIndex::maxY), "maxY"));
        }
    }
    SECTION("storage") {
        auto storage = make_storage("", std::move(virtualTable));
        storage.sync_schema();
        storage.sync_schema_simulate();
        REQUIRE(storage.table_exists("demo_index"));

        storage.insert(into<DemoIndex>(),
                       columns(&DemoIndex::id, &DemoIndex::minX, &DemoIndex::maxX, &DemoIndex::minY, &DemoIndex::maxY),
                       values(std::tuple(28269, -80.851471, -80.735718, 35.272560, 35.407925)));

        auto rows = storage.select(&DemoIndex::id, where(c(&DemoIndex::id) == 28269));
        REQUIRE(rows == std::vector<int64>{28269});
    }
}
#endif

#ifdef SQLITE_ORM_CPP_REFLECTION_SUPPORTED
#ifdef SQLITE_ORM_FTS5_SUPPORTED
namespace {
    struct[[= "reflected_posts"_orm_name]] ReflectedPost {
        std::string title;
        std::string body;

        using hidden = fts5::hidden_fields_of<ReflectedPost>;
    };
}

TEST_CASE("reflection-based fts5 virtual table") {
    auto virtualTable = make_virtual_table(using_fts5<ReflectedPost>(tokenize("porter ascii")));
    using elements_type = decltype(virtualTable.elements);
    STATIC_REQUIRE(internal::col_index_sequence_of<elements_type>::size() == 2);
    STATIC_REQUIRE(internal::hidden_col_index_sequence_of<elements_type>::size() == 2);

    SECTION("definition") {
        REQUIRE(virtualTable.name == "reflected_posts");
        REQUIRE(compareColumnName(virtualTable.find_column_name(&ReflectedPost::title), "title"));
        REQUIRE(compareColumnName(virtualTable.find_column_name(&ReflectedPost::body), "body"));
        REQUIRE(compareColumnName(virtualTable.find_column_name(&fts5::hidden::any), "reflected_posts"));
        REQUIRE(compareColumnName(virtualTable.find_column_name(&fts5::hidden::rank), "rank"));
    }
    SECTION("storage") {
        auto storage = make_storage("", std::move(virtualTable));
        storage.sync_schema();
        REQUIRE(storage.table_exists("reflected_posts"));

        storage.insert(ReflectedPost{"Learn SQlite FTS5", "full-text search in SQLite using FTS5"});
        storage.insert(ReflectedPost{"SQLite Tutorial", "Help you learn SQLite quickly"});

        auto titles = storage.select(&ReflectedPost::title, where(match(ReflectedPost::hidden::any_field, "fts5")));
        REQUIRE(titles == std::vector<std::string>{"Learn SQlite FTS5"});
    }
}
#endif

#ifdef SQLITE_ORM_RTREE_SUPPORTED
namespace {
    struct[[= "reflected_demo_index"_orm_name]] ReflectedDemoIndex {
        [[= primary_key()]] int64 id;
        float minX;
        float maxX;
        float minY;
        float maxY;
    };

    struct ReflectedDemoIndexI32 {
        int64 id;
        std::int32_t minX;
        std::int32_t maxX;
    };
}

TEST_CASE("reflection-based rtree virtual table") {
    SECTION("explicit table name") {
        auto virtualTable = make_virtual_table("demo_index", using_rtree<ReflectedDemoIndex>());
        STATIC_REQUIRE(std::is_same<decltype(virtualTable)::object_type, ReflectedDemoIndex>::value);
        REQUIRE(virtualTable.name == "demo_index");
    }
    SECTION("rtree") {
        auto virtualTable = make_virtual_table(using_rtree<ReflectedDemoIndex>());
        using elements_type = decltype(virtualTable.elements);
        STATIC_REQUIRE(internal::col_index_sequence_of<elements_type>::size() == 5);
        REQUIRE(virtualTable.name == "reflected_demo_index");
        REQUIRE(compareColumnName(virtualTable.find_column_name(&ReflectedDemoIndex::id), "id"));
        REQUIRE(compareColumnName(virtualTable.find_column_name(&ReflectedDemoIndex::maxY), "maxY"));

        auto storage = make_storage("", std::move(virtualTable));
        storage.sync_schema();
        REQUIRE(storage.table_exists("reflected_demo_index"));

        storage.insert(into<ReflectedDemoIndex>(),
                       columns(&ReflectedDemoIndex::id,
                               &ReflectedDemoIndex::minX,
                               &ReflectedDemoIndex::maxX,
                               &ReflectedDemoIndex::minY,
                               &ReflectedDemoIndex::maxY),
                       values(std::tuple(28269, -80.851471, -80.735718, 35.272560, 35.407925)));
        auto rows = storage.select(&ReflectedDemoIndex::id, where(c(&ReflectedDemoIndex::id) == 28269));
        REQUIRE(rows == std::vector<int64>{28269});
    }
    SECTION("rtree_i32") {
        auto virtualTable = make_virtual_table(using_rtree_i32<ReflectedDemoIndexI32>());
        REQUIRE(virtualTable.name == "ReflectedDemoIndexI32");

        auto storage = make_storage("", std::move(virtualTable));
        storage.sync_schema();
        REQUIRE(storage.table_exists("ReflectedDemoIndexI32"));
    }
}
#endif
#endif
