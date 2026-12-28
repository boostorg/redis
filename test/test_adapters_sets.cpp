//
// Copyright (c) 2026 Marcelo Zimbres Silva (mzimbres@gmail.com),
// Ruben Perez Hidalgo (rubenperez038 at gmail dot com)
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE_1_0.txt or copy at http://www.boost.org/LICENSE_1_0.txt)
//

#include <boost/redis/adapter/adapt.hpp>
#include <boost/redis/adapter/result.hpp>
#include <boost/redis/error.hpp>
#include <boost/redis/resp3/parser.hpp>
#include <boost/redis/resp3/type.hpp>
#include <boost/redis/response.hpp>

#include <boost/assert/source_location.hpp>
#include <boost/core/lightweight_test.hpp>
#include <boost/system/error_code.hpp>

#include "adapter_utils.hpp"
#include "std_operators.hpp"

#include <functional>
#include <iostream>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <system_error>
#include <unordered_set>

using namespace boost::redis;
using namespace std::literals;
using boost::system::error_code;
using boost::redis::test::custom_allocator;
using boost::redis::test::custom_equal;
using boost::redis::test::custom_hash;
using boost::redis::test::custom_value;
using boost::redis::test::check_parse_error;
using boost::redis::test::parse_and_check;

// Sets can be received in the following data types:
// (T is a scalar: ints, double, bool, string, optional<T>...)
//   - std::set<T>
//   - std::multiset<T>
//   - std::unordered_set<T>
//   - std::unordered_multiset<T>

namespace {

// Behavior common to all set-like containers
template <template <class...> class Set>
void test_sets()
{
   // Scalars. The usual conversions for the element types apply
   parse_and_check("~2\r\n+ab\r\n$2\r\ncd\r\n"sv, Set<std::string>{"ab", "cd"});
   parse_and_check("~2\r\n:1\r\n:2\r\n"sv, Set<int>{1, 2});
   parse_and_check("~2\r\n+1\r\n$1\r\n2\r\n"sv, Set<int>{1, 2});
   parse_and_check("~2\r\n:1\r\n:2\r\n"sv, Set<std::string>{"1", "2"});
   parse_and_check("~2\r\n,1.5\r\n+2.5\r\n"sv, Set<double>{1.5, 2.5});
   parse_and_check("~2\r\n#t\r\n#f\r\n"sv, Set<bool>{true, false});

   // Optionals
   parse_and_check("~3\r\n:1\r\n_\r\n:3\r\n"sv, Set<std::optional<int>>{1, std::nullopt, 3});
   parse_and_check("~2\r\n_\r\n+ab\r\n"sv, Set<std::optional<std::string>>{std::nullopt, "ab"});

   // Custom type (boost_redis_from_bulk)
   parse_and_check(
      "~2\r\n+magic\r\n+other\r\n"sv,
      Set<custom_value>{
         custom_value{resp3::type::simple_string, "magic"},
         custom_value{resp3::type::simple_string, "other"}
   });

   // TODO: optional here should work
   // parse_and_check(
   //    "~2\r\n+magic\r\n_\r\n"sv,
   //    Set<std::optional<custom_value>>{
   //       custom_value{resp3::type::simple_string, "magic"},
   //       std::nullopt});

   // Empty values
   parse_and_check("~0\r\n"sv, Set<std::string>{});
   parse_and_check("~0\r\n"sv, Set<int>{});
}

// Duplicates: the behavior depends on the container
void test_duplicates()
{
   constexpr auto input = "~3\r\n+ab\r\n+cd\r\n+ab\r\n"sv;

   // Unique-key containers keep a single copy
   parse_and_check(input, std::set<std::string>{"ab", "cd"});
   parse_and_check(input, std::unordered_set<std::string>{"ab", "cd"});

   // Multi-key containers keep all values
   parse_and_check(input, std::multiset<std::string>{"ab", "ab", "cd"});
   parse_and_check(input, std::unordered_multiset<std::string>{"ab", "ab", "cd"});
}

// Containers with custom allocators, comparison functions and hashes are supported
void test_custom_allocator()
{
   constexpr auto input = "~2\r\n:1\r\n:2\r\n"sv;
   using alloc = custom_allocator<int>;

   parse_and_check(input, std::set<int, std::less<int>, alloc>{1, 2});
   parse_and_check(input, std::multiset<int, std::less<int>, alloc>{1, 2});
   parse_and_check(input, std::unordered_set<int, std::hash<int>, std::equal_to<int>, alloc>{1, 2});
   parse_and_check(
      input,
      std::unordered_multiset<int, std::hash<int>, std::equal_to<int>, alloc>{1, 2});
}

void test_custom_compare()
{
   constexpr auto input = "~2\r\n:1\r\n:2\r\n"sv;

   parse_and_check(input, std::set<int, std::greater<>>{1, 2});
   parse_and_check(input, std::multiset<int, std::greater<>>{1, 2});
}

void test_custom_hash()
{
   constexpr auto input = "~2\r\n:1\r\n:2\r\n"sv;

   parse_and_check(input, std::unordered_set<int, custom_hash, custom_equal>{1, 2});
   parse_and_check(input, std::unordered_multiset<int, custom_hash, custom_equal>{1, 2});
}

// Sets accept only RESP3 sets
// Use strings as values because they accept all types.
template <template <class...> class Set>
void test_unrelated_resp3_types()
{
   using T = Set<std::string>;

   // aggregates
   check_parse_error<T>("*2\r\n+ab\r\n+cd\r\n"sv, error::expects_resp3_set);  // array
   check_parse_error<T>(">2\r\n+ab\r\n+cd\r\n"sv, error::expects_resp3_set);  // push
   check_parse_error<T>("%1\r\n+ab\r\n+cd\r\n"sv, error::expects_resp3_set);  // map
   check_parse_error<T>("|1\r\n+ab\r\n+cd\r\n"sv, error::expects_resp3_set);  // attribute

   // simple types
   check_parse_error<T>("+ab\r\n"sv, error::expects_resp3_set);            // simple_string
   check_parse_error<T>(":42\r\n"sv, error::expects_resp3_set);            // number
   check_parse_error<T>(",4.2\r\n"sv, error::expects_resp3_set);           // doublean
   check_parse_error<T>("#t\r\n"sv, error::expects_resp3_set);             // boolean
   check_parse_error<T>("(1234\r\n"sv, error::expects_resp3_set);          // big_number
   check_parse_error<T>("=7\r\ntxt:abc\r\n"sv, error::expects_resp3_set);  // verbatim_string
   check_parse_error<T>("$2\r\nab\r\n"sv, error::expects_resp3_set);       // blob_string
   check_parse_error<T>(";2\r\nab\r\n"sv, error::expects_resp3_set);       // streamed_string_part

   // TODO: streamed strings are accepted as if they were a set:
   // the streamed_string node has depth 1 and is not an aggregate, so the depth check doesn't catch it
   // check_parse_error<T>("$?\r\n;2\r\nab\r\n;0\r\n"sv, error::expects_resp3_set);  // streamed_string
}

// If an element fails parsing, the error is propagated
template <template <class...> class Set>
void test_values_error()
{
   using T = Set<int>;

   check_parse_error<T>("~2\r\n:1\r\n+abc\r\n"sv, error::not_a_number);
   check_parse_error<T>("~2\r\n:1\r\n#t\r\n"sv, error::not_a_number);
   check_parse_error<T>("~2\r\n:1\r\n_\r\n"sv, error::resp3_null);
   // TODO: I'm not convinced that this is the right error code
   check_parse_error<T>("~2\r\n:1\r\n*1\r\n:2\r\n"sv, error::expects_resp3_set);
   // TODO: nested aggregates should probably yield nested_aggregate_not_supported, like std::array.
   // Nested non-sets yield expects_resp3_set, and nested sets are accepted and flattened (this yields {1, 2})
   // check_parse_error<T>("~2\r\n:1\r\n~1\r\n:2\r\n"sv, error::nested_aggregate_not_supported);
}

}  // namespace

int main()
{
   test_sets<std::set>();
   test_sets<std::multiset>();
   test_sets<std::unordered_set>();
   test_sets<std::unordered_multiset>();
   test_duplicates();
   test_custom_allocator();
   test_custom_compare();
   test_custom_hash();

   test_unrelated_resp3_types<std::set>();
   test_unrelated_resp3_types<std::multiset>();
   test_unrelated_resp3_types<std::unordered_set>();
   test_unrelated_resp3_types<std::unordered_multiset>();

   test_values_error<std::set>();
   test_values_error<std::multiset>();
   test_values_error<std::unordered_set>();
   test_values_error<std::unordered_multiset>();

   return boost::report_errors();
}
