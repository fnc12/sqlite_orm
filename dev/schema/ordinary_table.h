#pragma once

/** @file
 *  Purpose: represent an ordinary table.
 *
 *  Intention: a node header of `schema/`, placed by `docs/internals/source-layout.md`; specializes the vocabulary axes
 *  in place, as `docs/internals/vocabulary-layer.md` holds, and is gathered by `node_definitions.h`.
 */

#ifndef SQLITE_ORM_IMPORT_STD_MODULE
#include <string>  //  std::string
#include <tuple>  //  std::tuple_element, std::get, std::apply, std::tuple_cat
#include <type_traits>  //  std::remove_const, std::true_type, std::false_type
#include <utility>  //  std::forward, std::move
#include <vector>  //  std::vector
#endif

#include "../functional/cxx_polyfill/type_traits.h"
#include "../functional/meta_util.h"
#include "../functional/mpl/convenience.h"
#include "../functional/tuple_helper/tuple_filter.h"
#include "../functional/tuple_helper/tuple_transformer.h"
#include "../vocabulary/node_algorithms.h"
#include "../vocabulary/node_traits.h"
#include "../vocabulary/traits/grammar_traits_fwd.h"  // Included to specialize traits
#include "column.h"  //  sqlite_orm::make_column
#include "constraints/generated_always.h"
#include "dbo_name.h"
#include "table_base.h"

SQLITE_ORM_EXPORT namespace sqlite_orm { struct table_xinfo; }

namespace sqlite_orm::internal {
    /** 
     *  Encapsulates ordinary table elements, i.e. columns and constraints for an ordinary table,
     *  and provides additional methods to those of a generic table definition in order to deal with foreign key and generated columns.
     */
    template<class... Cs>
    struct ordinary_table_definition : insertable_table_definition<Cs...> {
        using definition_base_type = insertable_table_definition<Cs...>;
        using elements_type = elements_type_t<definition_base_type>;

        const basic_generated_always::storage_type*
        find_column_generated_storage_type([[maybe_unused]] const std::string& name) const {
            const basic_generated_always::storage_type* result = nullptr;
#if SQLITE_VERSION_NUMBER >= 3031000
            iterate_tuple(
                this->elements,
                col_index_sequence_with<elements_type, is_generated_always>{},
                [&result, &name](auto& column) {
                    if (column.name != name) {
                        return;
                    }
                    using generated_op_index_sequence =
                        filter_tuple_sequence_t<std::remove_const_t<decltype(column.constraints)>, is_generated_always>;
                    constexpr size_t opIndex = index_sequence_value_at<0>(generated_op_index_sequence{});
                    result = &std::get<opIndex>(column.constraints)._storage;
                });
#endif
            return result;
        }

        /**
         *  Call passed lambda with all defined foreign keys.
         *  @param lambda Lambda called for each column. Function signature: `void(auto& column)`
         */
        template<class L>
        void for_each_foreign_key(L&& lambda) const {
            using fk_index_sequence = filter_tuple_sequence_t<elements_type, is_foreign_key>;
            iterate_tuple(this->elements, fk_index_sequence{}, lambda);
        }

        template<class Target, class L>
        void for_each_foreign_key_to(L&& lambda) const {
            using fk_index_sequence = filter_tuple_sequence_t<elements_type, is_foreign_key>;
            using filtered_index_sequence = filter_tuple_sequence_t<elements_type,
                                                                    check_if_is_type<Target>::template fn,
                                                                    target_type_t,
                                                                    fk_index_sequence>;
            iterate_tuple(this->elements, filtered_index_sequence{}, lambda);
        }
    };

    /**
     *  An ordinary table, whose rows SQLite itself stores; a view's rows are computed by its select, a virtual table's
     *  are provided by its module.
     *
     *  https://www.sqlite.org/schematab.html
     */
    template<class O, class WithoutRowId, class... Cs>
    struct ordinary_table : table_identifier,
                            ordinary_table_definition<Cs...>,
#ifdef SQLITE_ORM_CPP_DEDUCING_THIS_SUPPORTED
                            mapped_object_mixin<O>
#else
                            mapped_object_mixin<O, table_definition<Cs...>>
#endif
    {
        using definition_type = ordinary_table_definition<Cs...>;
        using object_type = O;
        using elements_type = typename definition_type::elements_type;
        using is_without_rowid = WithoutRowId;

        ordinary_table<O, std::true_type, Cs...> without_rowid() const& {
            return {this->name, this->elements};
        }

        ordinary_table<O, std::true_type, Cs...> without_rowid() && {
            return {std::move(this->name), std::move(this->elements)};
        }

        std::vector<table_xinfo> get_table_info() const;
    };

    template<class T>
    constexpr bool is_ordinary_table_v = polyfill::is_specialization_of_v<T, ordinary_table>;

    template<class... Cs>
    constexpr void validate_ordinary_table_definition() {
        static_assert((is_ordinary_table_element_or_constraint<Cs>::value && ...),
                      "Incorrect ordinary table elements or constraints");

        using elements_type = std::tuple<Cs...>;
        using pk_index_sequence = filter_tuple_sequence_t<elements_type, is_primary_key>;
        using pkcol_index_sequence = col_index_sequence_with<elements_type, is_primary_key>;

        static_assert(pk_index_sequence::size() + pkcol_index_sequence::size() <= 1,
                      "An ordinary table can only have 1 primary key definition");
        if constexpr (pk_index_sequence::size() > 0) {
            constexpr size_t nTablePrimaryKeyColumns =
                nested_tuple_size_for_t<columns_tuple_t, elements_type, pk_index_sequence>::value;

            static_assert(nTablePrimaryKeyColumns > 0, "Table primary key definition must contain one column");
        }
    }

#ifdef SQLITE_ORM_CPP_REFLECTION_SUPPORTED
    template<class O, class... Cs>
    auto make_reflected_table(Cs... constraints) {
        auto classAnnotations = extract_type_annotations<O>();
        std::string tableName{resolve_dbo_name<O>(classAnnotations)};
        auto annotationConstraints = filter_out_dbo_name(std::move(classAnnotations));
        auto columns = make_reflected_columns<O>();

        return [&tableName]<class... Es>(std::tuple<Es...>&& definition) {
            validate_ordinary_table_definition<Es...>();
            return ordinary_table<O, std::false_type, Es...>{std::move(tableName), std::move(definition)};
        }(std::tuple_cat(std::move(columns),
                         std::move(annotationConstraints),
                         std::tuple<Cs...>{std::move(constraints)...}));
    }
#endif
}

SQLITE_ORM_EXPORT namespace sqlite_orm {
    /**
     *  Factory function for an ordinary table.
     *  
     *  The mapped object type is determined implicitly from the first column definition.
     *
     *  https://www.sqlite.org/lang_createtable.html
     *  https://www.sqlite.org/schematab.html
     */
    template<class... Cs, class T = typename std::tuple_element_t<0, std::tuple<Cs...>>::object_type>
    internal::ordinary_table<T, std::false_type, Cs...> make_table(std::string name, Cs... definition) {
        internal::validate_ordinary_table_definition<Cs...>();
        return {std::move(name), std::tuple{std::forward<Cs>(definition)...}};
    }

    /**
     *  Factory function for an ordinary table.
     *  
     *  The mapped object type is explicitly specified.
     *
     *  https://www.sqlite.org/lang_createtable.html
     *  https://www.sqlite.org/schematab.html
     */
    template<class T, class... Cs>
    internal::ordinary_table<T, std::false_type, Cs...> make_table(std::string name, Cs... definition) {
        internal::validate_ordinary_table_definition<Cs...>();
        return {std::move(name), std::tuple{std::forward<Cs>(definition)...}};
    }

#ifdef SQLITE_ORM_WITH_CPP20_ALIASES
    /**
     *  Factory function for an ordinary table.
     *
     *  The mapped object type is explicitly specified.
     *
     *  https://www.sqlite.org/lang_createtable.html
     *  https://www.sqlite.org/schematab.html
     */
    template<orm_table_reference auto table, class... Cs>
    auto make_table(std::string name, Cs... definition) {
        return make_table<internal::auto_decay_table_ref_t<table>>(std::move(name), std::forward<Cs>(definition)...);
    }
#endif
}

#ifdef SQLITE_ORM_CPP_REFLECTION_SUPPORTED
SQLITE_ORM_EXPORT namespace sqlite_orm {
    /**
     *  Factory function for an ordinary table.
     *
     *  The mapped object type is explicitly specified, columns and column constraints are deferred from
     *  the object type's non-static data members and their annotations. Class-scope annotations on
     *  the object type contribute table-level constraints; the optional `[[=orm_name("...")]]` annotation
     *  overrides the table name (otherwise the type's reflected identifier is used).
     *
     *  Variadic `constraints` carry table-level constraints that either cannot be expressed as annotations
     *  (e.g. `check()`) or that the user prefers to pass at the call site. Columns are rejected by
     *  the `requires` clause - column-level constraints come from annotations only.
     *  Table-level constraints naming the object type's members (composite primary key, foreign key,
     *  multi-column unique) cannot be class-scope annotations: a class-head annotation is parsed before
     *  the class name is declared.
     *
     *  Annotation values are constant expressions of literal types: a string default is spelled
     *  `[[= default_value("text")]]`, not with a `std::string`.
     *
     *  https://www.sqlite.org/lang_createtable.html
     *  https://www.sqlite.org/schematab.html
     */
    template<class T, class... Cs>
        requires (internal::is_ordinary_table_constraint<Cs>::value && ...)
    auto make_table(Cs... tableConstraints) {
        return internal::make_reflected_table<T>(std::forward<Cs>(tableConstraints)...);
    }

#ifdef SQLITE_ORM_WITH_CPP20_ALIASES
    /**
     *  Factory function for an ordinary table.
     *
     *  The mapped object type is explicitly specified, columns and column constraints are deferred from
     *  the object type's non-static data members and their annotations. Class-scope annotations on
     *  the object type contribute table-level constraints; the optional `[[=orm_name("...")]]` annotation
     *  overrides the table name (otherwise the type's reflected identifier is used).
     *
     *  Variadic `constraints` carry table-level constraints that either cannot be expressed as annotations
     *  (e.g. `check()`) or that the user prefers to pass at the call site. Columns are rejected by
     *  the `requires` clause - column-level constraints come from annotations only.
     *  Table-level constraints naming the object type's members (composite primary key, foreign key,
     *  multi-column unique) cannot be class-scope annotations: a class-head annotation is parsed before
     *  the class name is declared.
     *
     *  Annotation values are constant expressions of literal types: a string default is spelled
     *  `[[= default_value("text")]]`, not with a `std::string`.
     *
     *  https://www.sqlite.org/lang_createtable.html
     *  https://www.sqlite.org/schematab.html
     */
    template<orm_table_reference auto table, class... Cs>
        requires (internal::is_ordinary_table_constraint<Cs>::value && ...)
    auto make_table(Cs... tableConstraints) {
        return internal::make_reflected_table<internal::auto_decay_table_ref_t<table>>(
            std::forward<Cs>(tableConstraints)...);
    }
#endif
}
#endif
