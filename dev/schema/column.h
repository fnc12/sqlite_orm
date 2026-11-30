#pragma once

/** @file
 *  Purpose: represent a column of a table.
 *
 *  Intention: a node header of `schema/`, placed by `docs/internals/source-layout.md`; specializes the vocabulary axes
 *  in place, as `docs/internals/vocabulary-layer.md` holds, and is gathered by `node_definitions.h`.
 */

#ifndef SQLITE_ORM_IMPORT_STD_MODULE
#include <optional>  //  std::optional
#include <string>  //  std::string
#include <tuple>  //  std::tuple
#include <type_traits>  //  std::enable_if, std::is_same, std::is_member_object_pointer, std::is_signed
#include <utility>  //  std::move, std::index_sequence, std::make_index_sequence
#ifdef SQLITE_ORM_CPP_REFLECTION_SUPPORTED
#include <meta>  //  std::meta::info, std::meta::identifier_of
#endif
#endif

#include "../functional/cxx_polyfill/type_traits.h"
#include "../functional/member_traits.h"
#include "../functional/meta_util.h"
#include "../functional/mpl/convenience.h"
#include "../functional/type_traits.h"
#include "../sqlite3/sqlite3_types.h"  //  int64
#include "../type_mapping/type_is_nullable.h"
#include "../vocabulary/node_algorithms.h"
#include "../vocabulary/node_traits.h"
#include "../vocabulary/traits/grammar_traits_fwd.h"  // Included to specialize traits
#include "column_identifier.h"

namespace sqlite_orm::internal {
    struct empty_setter {};

    /*
     *  Encapsulates object member pointers that are used as column fields,
     *  and whose object is mapped to storage.
     *  
     *  G is a member object pointer or member function pointer
     *  S is a member function pointer or `empty_setter`
     */
    template<class G, class S>
    struct column_field {
        using member_pointer_t = G;
        using setter_type = S;
        using object_type = member_object_type_t<G>;
        using field_type = member_field_type_t<G>;

        /**
         *  Member pointer used to read a field value.
         *  If it is a object member pointer it is also used to write a field value.
         */
        const member_pointer_t member_pointer;

        /**
         *  Setter member function to write a field value
         */
        SQLITE_ORM_NOUNIQUEADDRESS
        const setter_type setter;

        /**
         *  Simplified interface for `NOT NULL` constraint
         */
        constexpr bool is_not_null() const {
            return !type_is_nullable<field_type>::value;
        }
    };

    /*
     *  Encapsulates a tuple of column constraints.
     *  
     *  Op... is a constraints pack, e.g. primary_key_t, unique_t etc
     */
    template<class... Op>
    struct column_constraints {
        using constraints_type = std::tuple<Op...>;

        SQLITE_ORM_NOUNIQUEADDRESS
        constraints_type constraints;

        /**
         *  Checks whether constraints contain specified type.
         */
        template<template<class...> class Trait>
        constexpr static bool is() {
            return tuple_has<constraints_type, Trait>::value;
        }

        /**
         *  Simplified interface for `DEFAULT` constraint
         *  @return string representation of default value if it exists, otherwise an empty optional
         */
        std::optional<std::string> default_value() const;
    };

    /**
     *  Column definition.
     *  
     *  It is a composition of orthogonal information stored in different base classes.
     */
    template<class G, class S, class... Op>
    struct column_t : column_identifier, column_field<G, S>, column_constraints<Op...> {};

    template<class T>
    constexpr bool is_column_v = polyfill::is_specialization_of<T, column_t>::value;

    /**
     *  Definition of a hidden column.
     *  
     *  Implementation note: it is a separate type to make coding easier - hidden columns do not participate in normal column handling,
     *  e.g. they are not counted as columns when constructing objects, and are only needed when finding columns or for table-valued functions.
     */
    template<class G, class S, class... Op>
    struct hidden_column : column_identifier, column_field<G, S>, column_constraints<Op...> {};

    template<class T>
    constexpr bool is_hidden_column_v = polyfill::is_specialization_of<T, hidden_column>::value;
}

namespace sqlite_orm::internal {
    // Custom type:
    // It is the programmer's responsibility to ensure data integrity in the value range of the custom type
    // and in purview of SQLite using a 64-bit signed integer.
    template<class F, class SFINAE = void>
    struct check_pkcol {
        static constexpr void validate_column_primary_key_with_autoincrement() {}
    };

    // For integer types: further checks
    template<class F>
    struct check_pkcol<F, std::enable_if_t<std::is_integral<F>::value>> {
        // For 64-bit signed integer type: valid
        template<
            class X = F,
            std::enable_if_t<sizeof(X) == sizeof(int64) && std::is_signed<X>::value == std::is_signed<int64>::value,
                             bool> = true>
        static constexpr void validate_column_primary_key_with_autoincrement() {}

        // Design decision for integral types other than 64-bit signed integer:
        // It is the programmer's responsibility to ensure data integrity in the value range of the integral type
        // and in purview of SQLite using a 64-bit signed integer.
        template<
            class X = F,
            std::enable_if_t<sizeof(X) != sizeof(int64) || std::is_signed<X>::value != std::is_signed<int64>::value,
                             bool> = true>
        static constexpr void validate_column_primary_key_with_autoincrement() {}
    };

    // For non-integer types: static_assert failure
    template<class F>
    struct check_pkcol<F, std::enable_if_t<!is_integer_mapped_v<F>>> {
        static constexpr void validate_column_primary_key_with_autoincrement() {
            static_assert(polyfill::always_false_v<F>,
                          R"(AUTOINCREMENT is only allowed on an INTEGER PRIMARY KEY as an alias for the "rowid" key)");
        }
    };

    template<class G, class... Op>
    constexpr void validate_column_definition() {
        using constraints_type = std::tuple<Op...>;

        static_assert((is_column_constraint<Op>::value && ...), "Incorrect column constraints");

        if constexpr (tuple_has<constraints_type, is_autoincrement_pk>::value) {
            check_pkcol<member_field_type_t<G>>::validate_column_primary_key_with_autoincrement();
        }
    }

    /**
     *  Factory function for a column definition from a member object pointer for hidden virtual table columns.
     */
    template<class M, class... Op, satisfies<std::is_member_object_pointer, M> = true>
    hidden_column<M, empty_setter, Op...> make_hidden_column(std::string name, M memberPointer, Op... constraints) {
        static_assert((is_column_constraint<Op>::value && ...), "Incorrect column constraints");

        // attention: do not use `std::make_tuple()` for constructing the tuple member `[[no_unique_address]] column_constraints::constraints`,
        // as this will lead to UB with Clang on MinGW!
        return {std::move(name), memberPointer, {}, std::tuple<Op...>{std::move(constraints)...}};
    }
}

SQLITE_ORM_EXPORT namespace sqlite_orm {
    /**
     *  Factory function for a column definition from a member object pointer of the object to be mapped.
     *
     *  https://www.sqlite.org/lang_createtable.html#tablecoldef
     */
    template<class M, class... Op, internal::satisfies<std::is_member_object_pointer, M> = true>
    internal::column_t<M, internal::empty_setter, Op...>
    make_column(std::string name, M memberPointer, Op... constraints) {
        internal::validate_column_definition<M, Op...>();

        // attention: do not use `std::make_tuple()` for constructing the tuple member `[[no_unique_address]] column_constraints::constraints`,
        // as this will lead to UB with Clang on MinGW!
        return {std::move(name), memberPointer, {}, std::tuple<Op...>{std::move(constraints)...}};
    }

    /**
     *  Factory function for a column definition from "setter" and "getter" member function pointers of the object to be mapped.
     *
     *  https://www.sqlite.org/lang_createtable.html#tablecoldef
     */
    template<class G,
             class S,
             class... Op,
             internal::satisfies<internal::is_getter, G> = true,
             internal::satisfies<internal::is_setter, S> = true>
    internal::column_t<G, S, Op...> make_column(std::string name, S setter, G getter, Op... constraints) {
        static_assert(std::is_same<internal::setter_field_type_t<S>, internal::getter_field_type_t<G>>::value,
                      "Getter and setter must get and set same data type");
        internal::validate_column_definition<G, Op...>();

        // attention: do not use `std::make_tuple()` for constructing the tuple member `[[no_unique_address]] column_constraints::constraints`,
        // as this will lead to UB with Clang on MinGW!
        return {std::move(name), getter, setter, std::tuple<Op...>{std::move(constraints)...}};
    }

    /**
     *  Factory function for a column definition from "getter" and "setter" member function pointers of the object to be mapped.
     *
     *  https://www.sqlite.org/lang_createtable.html#tablecoldef
     */
    template<class G,
             class S,
             class... Op,
             internal::satisfies<internal::is_getter, G> = true,
             internal::satisfies<internal::is_setter, S> = true>
    internal::column_t<G, S, Op...> make_column(std::string name, G getter, S setter, Op... constraints) {
        static_assert(std::is_same<internal::setter_field_type_t<S>, internal::getter_field_type_t<G>>::value,
                      "Getter and setter must get and set same data type");
        internal::validate_column_definition<G, Op...>();

        // attention: do not use `std::make_tuple()` for constructing the tuple member `[[no_unique_address]] column_constraints::constraints`,
        // as this will lead to UB with Clang on MinGW!
        return {std::move(name), getter, setter, std::tuple<Op...>{std::move(constraints)...}};
    }
}

#ifdef SQLITE_ORM_CPP_REFLECTION_SUPPORTED
namespace sqlite_orm::internal {
    /**
     *  The columns of the non-static data members of `O`: named after the members' identifiers,
     *  with the members' annotations as column constraints.
     */
    template<class O>
    auto make_reflected_columns() {
        static /*gcc*/ constexpr auto members = extract_members<O>();

        return []<size_t... I>(std::index_sequence<I...>) static {
            return std::tuple {
                []<std::meta::info member>() static {
                    return std::apply(
                        [](auto&&... columnConstraints) static {
                            return sqlite_orm::make_column(std::string(std::meta::identifier_of(member)),
                                                           splice_member_pointer<member>(),
                                                           std::move(columnConstraints)...);
                        },
                        splice_annotations<member>());
                }.template operator()<members[I]>()...
            };
        }(std::make_index_sequence<members.size()>{});
    }

    /**
     *  The hidden columns of the non-static data members of `O`'s nested `hidden` struct, if there is one,
     *  named after the members' identifiers.
     */
    template<class O>
    auto make_reflected_hidden_columns() {
        static /*gcc*/ constexpr std::meta::info hidden = extract_nested_class<O>("hidden");

        if constexpr (hidden == std::meta::info{}) {
            return std::tuple<>{};
        } else {
            static /*gcc*/ constexpr auto members = extract_members<spliced_type_t<hidden>>();

            return []<size_t... I>(std::index_sequence<I...>) static {
                return std::tuple {
                    []<std::meta::info member>() static {
                        return make_hidden_column(std::string(std::meta::identifier_of(member)),
                                                  splice_member_pointer<member>());
                    }.template operator()<members[I]>()...
                };
            }(std::make_index_sequence<members.size()>{});
        }
    }
}
#endif
