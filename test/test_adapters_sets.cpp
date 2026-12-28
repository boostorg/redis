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
using boost::redis::resp3::parse;
using boost::redis::resp3::parser;
using boost::system::error_code;

// Sets can be received in the following data types:
// (T is a scalar: ints, double, bool, string, optional<T>...)
//   - std::set<T>
//   - std::multiset<T>
//   - std::unordered_set<T>
//   - std::unordered_multiset<T>

namespace {

// A user-defined type, to check that adapters use the boost_redis_from_bulk customization point
struct custom_value {
   bool is_magic{false};

   friend bool operator==(custom_value lhs, custom_value rhs) noexcept
   {
      return lhs.is_magic == rhs.is_magic;
   }
   friend bool operator<(custom_value lhs, custom_value rhs) noexcept
   {
      return lhs.is_magic < rhs.is_magic;
   }
   friend std::ostream& operator<<(std::ostream& os, custom_value v)
   {
      return os << "custom_value{" << v.is_magic << "}";
   }
};

void boost_redis_from_bulk(custom_value& to, resp3::node_view const& node, error_code&)
{
   to.is_magic = node.value == "magic";
}

}  // namespace

namespace std {

template <>
struct hash<custom_value> {
   std::size_t operator()(custom_value v) const noexcept { return std::hash<bool>{}(v.is_magic); }
};

}  // namespace std

namespace {

// TODO: duplicated
template <class T>
error_code do_parse(std::string_view from, T& into)
{
   parser p;
   error_code ec;
   auto adapter = boost_redis_adapt(into);
   bool done = parse(p, from, adapter, ec);
   if (!done)
      return std::make_error_code(std::errc::bad_message);
   if (ec)
      return ec;
   return {};
}

template <class T>
void do_test_success(
   std::string_view input,
   T expected,
   boost::source_location loc = BOOST_CURRENT_LOCATION)
{
   response<T> value;
   bool ok = true;
   ok &= BOOST_TEST_EQ(do_parse(input, value), error_code());
   ok &= BOOST_TEST_EQ(value, response<T>{std::move(expected)});
   if (!ok)
      std::cerr << "  Called from " << loc << std::endl;
}

// Behavior common to all set-like containers
template <template <class...> class Set>
void test_sets()
{
   // Scalars. The usual conversions for the element types apply
   do_test_success("~2\r\n+ab\r\n$2\r\ncd\r\n"sv, Set<std::string>{"ab", "cd"});
   do_test_success("~2\r\n:1\r\n:2\r\n"sv, Set<int>{1, 2});
   do_test_success("~2\r\n+1\r\n$1\r\n2\r\n"sv, Set<int>{1, 2});
   do_test_success("~2\r\n:1\r\n:2\r\n"sv, Set<std::string>{"1", "2"});
   do_test_success("~2\r\n,1.5\r\n+2.5\r\n"sv, Set<double>{1.5, 2.5});
   do_test_success("~2\r\n#t\r\n#f\r\n"sv, Set<bool>{true, false});

   // Optionals
   do_test_success("~3\r\n:1\r\n_\r\n:3\r\n"sv, Set<std::optional<int>>{1, std::nullopt, 3});
   do_test_success("~2\r\n_\r\n+ab\r\n"sv, Set<std::optional<std::string>>{std::nullopt, "ab"});

   // Custom type (boost_redis_from_bulk)
   do_test_success(
      "~2\r\n+magic\r\n+other\r\n"sv,
      Set<custom_value>{custom_value{true}, custom_value{false}});

   // TODO: optional here should work
   // do_test_success(
   //    "~2\r\n+magic\r\n_\r\n"sv,
   //    Set<std::optional<custom_value>>{custom_value{true}, std::nullopt});

   // Empty values
   do_test_success("~0\r\n"sv, Set<std::string>{});
   do_test_success("~0\r\n"sv, Set<int>{});
}

// Duplicates: the behavior depends on the container
void test_duplicates()
{
   constexpr auto input = "~3\r\n+ab\r\n+cd\r\n+ab\r\n"sv;

   // Unique-key containers keep a single copy
   do_test_success(input, std::set<std::string>{"ab", "cd"});
   do_test_success(input, std::unordered_set<std::string>{"ab", "cd"});

   // Multi-key containers keep all values
   do_test_success(input, std::multiset<std::string>{"ab", "ab", "cd"});
   do_test_success(input, std::unordered_multiset<std::string>{"ab", "ab", "cd"});
}

// Containers with custom allocators, comparison functions and hashes are supported
template <class T>
struct custom_allocator : std::allocator<T> {
   custom_allocator() = default;
   template <class U>
   custom_allocator(custom_allocator<U> const&) noexcept
   { }

   friend bool operator==(custom_allocator, custom_allocator) noexcept { return true; }
   friend bool operator!=(custom_allocator, custom_allocator) noexcept { return false; }
};

struct custom_hash : std::hash<int> { };

struct custom_equal : std::equal_to<> { };

void test_custom_allocator()
{
   constexpr auto input = "~2\r\n:1\r\n:2\r\n"sv;
   using alloc = custom_allocator<int>;

   do_test_success(input, std::set<int, std::less<int>, alloc>{1, 2});
   do_test_success(input, std::multiset<int, std::less<int>, alloc>{1, 2});
   do_test_success(input, std::unordered_set<int, std::hash<int>, std::equal_to<int>, alloc>{1, 2});
   do_test_success(
      input,
      std::unordered_multiset<int, std::hash<int>, std::equal_to<int>, alloc>{1, 2});
}

void test_custom_compare()
{
   constexpr auto input = "~2\r\n:1\r\n:2\r\n"sv;

   do_test_success(input, std::set<int, std::greater<>>{1, 2});
   do_test_success(input, std::multiset<int, std::greater<>>{1, 2});
}

void test_custom_hash()
{
   constexpr auto input = "~2\r\n:1\r\n:2\r\n"sv;

   do_test_success(input, std::unordered_set<int, custom_hash, custom_equal>{1, 2});
   do_test_success(input, std::unordered_multiset<int, custom_hash, custom_equal>{1, 2});
}

template <class T>
void do_test_error(
   std::string_view input,
   error_code expected,
   boost::source_location loc = BOOST_CURRENT_LOCATION)
{
   response<T> value;
   if (!BOOST_TEST_EQ(do_parse(input, value), expected))
      std::cerr << "  Called from " << loc << std::endl;
}

// Sets accept only RESP3 sets
// Use strings as values because they accept all types.
template <template <class...> class Set>
void test_unrelated_resp3_types()
{
   using T = Set<std::string>;

   // aggregates
   do_test_error<T>("*2\r\n+ab\r\n+cd\r\n"sv, error::expects_resp3_set);  // array
   do_test_error<T>(">2\r\n+ab\r\n+cd\r\n"sv, error::expects_resp3_set);  // push
   do_test_error<T>("%1\r\n+ab\r\n+cd\r\n"sv, error::expects_resp3_set);  // map
   do_test_error<T>("|1\r\n+ab\r\n+cd\r\n"sv, error::expects_resp3_set);  // attribute

   // simple types
   do_test_error<T>("+ab\r\n"sv, error::expects_resp3_set);            // simple_string
   do_test_error<T>(":42\r\n"sv, error::expects_resp3_set);            // number
   do_test_error<T>(",4.2\r\n"sv, error::expects_resp3_set);           // doublean
   do_test_error<T>("#t\r\n"sv, error::expects_resp3_set);             // boolean
   do_test_error<T>("(1234\r\n"sv, error::expects_resp3_set);          // big_number
   do_test_error<T>("=7\r\ntxt:abc\r\n"sv, error::expects_resp3_set);  // verbatim_string
   do_test_error<T>("$2\r\nab\r\n"sv, error::expects_resp3_set);       // blob_string
   do_test_error<T>(";2\r\nab\r\n"sv, error::expects_resp3_set);       // streamed_string_part

   // TODO: streamed strings are accepted as if they were a set:
   // the streamed_string node has depth 1 and is not an aggregate, so the depth check doesn't catch it
   // do_test_error<T>("$?\r\n;2\r\nab\r\n;0\r\n"sv, error::expects_resp3_set);  // streamed_string
}

// If an element fails parsing, the error is propagated
template <template <class...> class Set>
void test_values_error()
{
   using T = Set<int>;

   do_test_error<T>("~2\r\n:1\r\n+abc\r\n"sv, error::not_a_number);
   do_test_error<T>("~2\r\n:1\r\n#t\r\n"sv, error::not_a_number);
   do_test_error<T>("~2\r\n:1\r\n_\r\n"sv, error::resp3_null);
   // TODO: I'm not convinced that this is the right error code
   do_test_error<T>("~2\r\n:1\r\n*1\r\n:2\r\n"sv, error::expects_resp3_set);
   // TODO: nested aggregates should probably yield nested_aggregate_not_supported, like std::array.
   // Nested non-sets yield expects_resp3_set, and nested sets are accepted and flattened (this yields {1, 2})
   // do_test_error<T>("~2\r\n:1\r\n~1\r\n:2\r\n"sv, error::nested_aggregate_not_supported);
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
