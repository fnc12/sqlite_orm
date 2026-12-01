#pragma once

/** @file
 *  Purpose: represent the FTS5 virtual table module.
 *
 *  Intention: a database object SQLite or an extension provides, placed by `docs/internals/source-layout.md`; built on
 *  the nodes of `schema/`, gathered by `builtin/dbos.h`, and `.claude/skills/add-virtual-table/SKILL.md` adds others of
 *  its kind.
 */

#ifndef SQLITE_ORM_IMPORT_STD_MODULE
#ifdef SQLITE_ORM_FTS5_SUPPORTED
#include <optional>  //  std::optional
#include <tuple>  //  std::tuple_size, std::make_tuple, std::get, std::tuple_cat, std::apply
#include <utility>  //  std::forward, std::move
#include <vector>
#endif
#endif

#include "../../functional/gsl.h"
#include "../../functional/member_traits.h"
#include "../../schema/virtual_table.h"
#include "../../vocabulary/node_algorithms.h"
#include "../../vocabulary/node_traits.h"

#ifdef SQLITE_ORM_FTS5_SUPPORTED
namespace sqlite_orm::internal {
    struct fts5_module_tag {
        // simplify conceptual/meta programming
        using module_type = fts5_module_tag;

        static constexpr orm_gsl::czstring name() {
            return "fts5";
        }
    };

    template<class... Cs>
    constexpr void validate_fts5_definition() {
        static_assert((is_fts5_table_element_or_constraint<Cs>::value && ...),
                      "Incorrect table elements or constraints");
    }

    template<class... Cs>
    virtual_table_definition<fts5_module_tag, Cs...> make_fts5_definition(Cs... definition) {
        return {{std::make_tuple(std::move(definition)...)}};
    }
}

SQLITE_ORM_EXPORT namespace sqlite_orm {
    /** 
     *  Class namespace for hidden `fts5` columns.
     *
     *  https://www.sqlite.org/fts5.html
     */
    struct fts5 {
        /** 
         *  Hidden columns of the `fts5` virtual table, which can be referred to using a 'column pointer' or using `hidden_fields_of<>` fields.
         */
        struct hidden {
            /**
             *  Hidden column with the same name as the table itself. It is a blob only meaningful when matching any of the other FTS5 columns.
             *  An FTS5 auxiliary function takes its table through this column: SQLite reads `bm25(posts)` as a
             *  reference to it, and like any column it names its table for the FROM clause.
             */
            std::vector<char> any;
            std::optional<int> rank;

            /** 
             *  Internal meta programming helper to rebind hidden columns to a specific object type.
             */
            template<class O>
            struct _of;
        };

        /** 
         *  Map hidden columns to a specific object type to simplify programming.

         *  Example:
         *  struct Post {
         *   using hidden = fts5::hidden_fields_of<Post>;
         *  };
         */
        template<class O>
        struct hidden_fields_of {
            static constexpr auto any_field = internal::as_field_of<hidden::_of<O>>(&fts5::hidden::any);
            static constexpr auto rank_field = internal::as_field_of<hidden::_of<O>>(&fts5::hidden::rank);

            hidden_fields_of() = delete;
        };

        fts5() = delete;
    };

    template<class O>
    struct fts5::hidden::_of : fts5::hidden {
        using enclosing_type = O;
    };

    /**
     *  Factory function for a FTS5 virtual table definition.
     *  
     *  The hidden FTS5 columns 'any' [as a placeholder for the column with the same name as the table] and 'rank' are mapped into each table definition.
     *
     *  https://www.sqlite.org/fts5.html
     */
    template<class... Cs>
    auto using_fts5(Cs... definition) {
        using namespace ::sqlite_orm::internal;
        validate_fts5_definition<Cs...>();
        return make_fts5_definition(std::forward<Cs>(definition)...,
                                    // note: eponymous column name is filled in later in `make_virtual_table()`
                                    make_hidden_column("", &fts5::hidden::any),
                                    make_hidden_column("rank", &fts5::hidden::rank));
    }

    /**
     *  Factory function for a FTS5 virtual table definition.
     *  
     *  The mapped object type is explicitly specified.
     *  
     *  [Deprecation notice] This factory function is deprecated and will be removed in v1.11.
     *
     *  https://www.sqlite.org/fts5.html
     */
    template<class T, class... Cs>
    [[deprecated("Specify the explicit object type when calling `make_virtual_table()`.")]]
    internal::virtual_table_description<T, internal::fts5_module_tag, Cs...> using_fts5(Cs... definition) {
        internal::validate_fts5_definition<Cs...>();

        return {std::make_tuple(std::forward<Cs>(definition)...)};
    }

#ifdef SQLITE_ORM_CPP_REFLECTION_SUPPORTED
    /**
     *  Factory function for a FTS5 virtual table definition.
     *
     *  The columns are reflected from the non-static data members of O and their annotations,
     *  and precede the table options.
     *
     *  Example: `make_virtual_table(using_fts5<Post>(tokenize("porter")))`
     *
     *  https://www.sqlite.org/fts5.html
     */
    template<class O, class... Cs>
        requires (internal::col_index_sequence_of<std::tuple<Cs...>>::size() == 0)
    auto using_fts5(Cs... options) {
        return std::apply(
            [](auto&&... definition) static {
                return using_fts5(std::forward<decltype(definition)>(definition)...);
            },
            std::tuple_cat(internal::make_reflected_columns<O>(), std::tuple<Cs...>{std::move(options)...}));
    }
#endif

    template<class O, class... Cs>
    internal::virtual_table<O, internal::fts5_module_tag, Cs...>
    make_virtual_table(std::string tableName,
                       internal::virtual_table_definition<internal::fts5_module_tag, Cs...> definition) {
        using namespace ::sqlite_orm::internal;

        constexpr size_t eponymous_column_index =
            std::tuple_size<elements_type_t<virtual_table_traits<fts5_module_tag, Cs...>>>::value - 2;
        // fill in the eponymous hidden column name
        std::get<eponymous_column_index>(definition.elements).name = tableName;

        return {std::move(tableName), std::move(definition)};
    }
}
#endif
