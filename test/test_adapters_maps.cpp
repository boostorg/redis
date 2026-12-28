//
// Copyright (c) 2026 Marcelo Zimbres Silva (mzimbres@gmail.com),
// Ruben Perez Hidalgo (rubenperez038 at gmail dot com)
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE_1_0.txt or copy at http://www.boost.org/LICENSE_1_0.txt)
//

#include <boost/redis/adapter/adapt.hpp>
#include <boost/redis/error.hpp>
#include <boost/redis/resp3/parser.hpp>
#include <boost/redis/response.hpp>

#include <boost/assert/source_location.hpp>
#include <boost/core/lightweight_test.hpp>
#include <boost/system/error_code.hpp>

#include "std_operators.hpp"

#include <cmath>
#include <functional>
#include <iostream>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <unordered_map>
#include <utility>
#include <vector>

using namespace boost::redis;
using namespace std::literals;
using boost::redis::resp3::parse;
using boost::redis::resp3::parser;
using boost::system::error_code;

// Maps and attributes can be received in the following data types:
// (K and V are scalars: ints, double, bool, optional<T>...)
//   - std::map<K, V>
//   - std::multimap<K, V>
//   - std::unordered_map<K, V>
//   - std::unordered_multimap<K, V>
//   - std::vector<std::pair<K, V>>
//   - std::vector<V> <= this one is tested in test_adapters_array.cpp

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

// Lets us use std::vector<std::pair<K, V>> like the other map types
template <class K, class V>
using vector_of_pairs = std::vector<std::pair<K, V>>;

// Behavior common to all map-like containers
template <template <class...> class Map>
void test_maps()
{
   // Scalars
   do_test_success(
      "%1\r\n:123\r\n:456\r\n"sv,
      Map<int, int>{
         {123, 456}
   });

   do_test_success(
      "%1\r\n+123\r\n+456\r\n"sv,
      Map<int, int>{
         {123, 456}
   });  // int conversions work

   do_test_success(
      "%1\r\n:123\r\n+abc\r\n"sv,
      Map<int, std::string>{
         {123, "abc"}
   });

   do_test_success(
      "%1\r\n+abc\r\n:123\r\n"sv,
      Map<std::string, int>{
         {"abc", 123}
   });

   do_test_success(
      "%1\r\n+abc\r\n:123\r\n"sv,
      Map<std::string, std::string>{
         {"abc", "123"}
   });

   do_test_success(
      "%1\r\n:abc\r\n:def\r\n"sv,
      Map<std::string, std::string>{
         {"abc", "def"}
   });

   do_test_success(
      "%2\r\n:1\r\n#t\r\n:2\r\n#f\r\n"sv,
      Map<int, bool>{
         {1, true },
         {2, false}
   });

   do_test_success(
      "%2\r\n#t\r\n:1\r\n#f\r\n:2\r\n"sv,
      Map<bool, int>{
         {true,  1},
         {false, 2}
   });

   // Optionals
   do_test_success(
      "%1\r\n:123\r\n:456\r\n"sv,
      Map<int, std::optional<int>>{
         {123, {456}}
   });

   do_test_success(
      "%1\r\n:123\r\n_\r\n"sv,
      Map<int, std::optional<int>>{
         {123, std::nullopt}
   });

   do_test_success(
      "%2\r\n:1\r\n:10\r\n_\r\n:20\r\n"sv,
      Map<std::optional<int>, int>{
         {1,            10},
         {std::nullopt, 20}
   });

   do_test_success(
      "%1\r\n_\r\n_\r\n"sv,
      Map<std::optional<int>, std::optional<int>>{
         {std::nullopt, std::nullopt}
   });

   // Empty values
   do_test_success("%0\r\n"sv, Map<std::string, std::string>{});

   // Several key/value pairs
   do_test_success(
      "%2\r\n+ef\r\n+gh\r\n+ab\r\n+cd\r\n"sv,
      Map<std::string, std::string>{
         {"ef", "gh"},
         {"ab", "cd"}
   });

   // Custom type (boost_redis_from_bulk)
   do_test_success(
      "%2\r\n+magic\r\n:1\r\n+other\r\n:2\r\n"sv,
      Map<custom_value, int>{
         {custom_value{true},  1},
         {custom_value{false}, 2}
   });

   do_test_success(
      "%2\r\n:1\r\n+magic\r\n:2\r\n+other\r\n"sv,
      Map<int, custom_value>{
         {1, custom_value{true} },
         {2, custom_value{false}}
   });

   do_test_success(
      "%1\r\n+magic\r\n+other\r\n"sv,
      Map<custom_value, custom_value>{
         {custom_value{true}, custom_value{false}}
   });

   // TODO: optional here should work
   // // Optional, as key
   // do_test_success(
   //    "%2\r\n+magic\r\n:1\r\n_\r\n:2\r\n"sv,
   //    Map<std::optional<custom_value>, int>{
   //       {custom_value{true}, 1},
   //       {std::nullopt,       2}
   // });

   // // Optional, as value
   // do_test_success(
   //    "%2\r\n:1\r\n+magic\r\n:2\r\n_\r\n"sv,
   //    Map<int, std::optional<custom_value>>{
   //       {1, custom_value{true}},
   //       {2, std::nullopt      }
   // });
}

// Duplicate keys: the behavior depends on the container
void test_duplicate_keys()
{
   constexpr auto input = "%2\r\n+ab\r\n+cd\r\n+ab\r\n+ef\r\n"sv;

   // Unique-key containers keep the last value
   do_test_success(
      input,
      std::map<std::string, std::string>{
         {"ab", "ef"}
   });
   do_test_success(
      input,
      std::unordered_map<std::string, std::string>{
         {"ab", "ef"}
   });

   // Multi-key containers keep all values, in the order they were received
   // TODO: this is not the case today, but it should probably be, fix is trivial.
   do_test_success(
      input,
      std::multimap<std::string, std::string>{
         {"ab", "ef"},
         {"ab", "cd"},
   });
   do_test_success(
      input,
      std::unordered_multimap<std::string, std::string>{
         {"ab", "cd"},
         {"ab", "ef"}
   });
   do_test_success(
      input,
      vector_of_pairs<std::string, std::string>{
         {"ab", "cd"},
         {"ab", "ef"}
   });
   do_test_success(input, std::vector<std::string>{"ab", "cd", "ab", "ef"});
}

// Parsing several messages into the same object appends the elements
template <template <class...> class Map>
void test_several_messages()
{
   response<Map<std::string, std::string>> value;

   BOOST_TEST_EQ(do_parse("%1\r\n+key1\r\n+value1\r\n"sv, value), error_code());
   BOOST_TEST_EQ(do_parse("%1\r\n+key2\r\n+value2\r\n"sv, value), error_code());
   Map<std::string, std::string> expected{
      {"key1", "value1"},
      {"key2", "value2"}
   };
   BOOST_TEST_EQ(value, (response<Map<std::string, std::string>>{expected}));
}

// The RESP3 attribute type accepts the same container types and is handled like a map
void test_attribute()
{
   // map
   do_test_success(
      "|1\r\n+ab\r\n+cd\r\n"sv,
      std::map<std::string, std::string>{
         {"ab", "cd"}
   });

   // multimap
   do_test_success(
      "|2\r\n+ab\r\n+cd\r\n+ab\r\n+ef\r\n"sv,
      std::multimap<std::string, std::string>{
         {"ab", "ef"},
         {"ab", "cd"},
   });

   // vector of pairs
   do_test_success(
      "|2\r\n+ef\r\n+gh\r\n+ab\r\n+cd\r\n"sv,
      vector_of_pairs<std::string, std::string>{
         {"ef", "gh"},
         {"ab", "cd"}
   });

   // vector
   do_test_success("|1\r\n+ab\r\n+cd\r\n"sv, std::vector<std::string>{"ab", "cd"});

   // int keys
   do_test_success(
      "|1\r\n:123\r\n+abc\r\n"sv,
      std::map<int, std::string>{
         {123, "abc"}
   });

   // optional
   do_test_success(
      "|2\r\n+ab\r\n:1\r\n+cd\r\n_\r\n"sv,
      std::map<std::string, std::optional<int>>{
         {"ab", 1           },
         {"cd", std::nullopt}
   });

   // custom type
   do_test_success(
      "|1\r\n+magic\r\n+other\r\n"sv,
      std::map<custom_value, custom_value>{
         {custom_value{true}, custom_value{false}}
   });
}

// Containers with custom allocators, comparison functions and hashes are supported
template <class T>
struct custom_allocator : std::allocator<T> {
   friend bool operator==(custom_allocator, custom_allocator) noexcept { return true; }
   friend bool operator!=(custom_allocator, custom_allocator) noexcept { return false; }
};

struct custom_hash : std::hash<int> { };

struct custom_equal : std::equal_to<> { };

void test_custom_allocator()
{
   constexpr auto input = "%2\r\n:1\r\n:10\r\n:2\r\n:20\r\n"sv;
   using pair_alloc = custom_allocator<std::pair<int const, int>>;

   do_test_success(
      input,
      std::map<int, int, std::less<int>, pair_alloc>{
         {1, 10},
         {2, 20}
   });

   do_test_success(
      input,
      std::multimap<int, int, std::less<int>, pair_alloc>{
         {1, 10},
         {2, 20}
   });

   // TODO: unordered containers with custom allocators should work.
   // impl_map's unordered_map/unordered_multimap specializations lack the mapped type
   // do_test_success(
   //    input,
   //    std::unordered_map<int, int, std::hash<int>, std::equal_to<int>, pair_alloc>{
   //       {1, 10},
   //       {2, 20}
   // });

   // do_test_success(
   //    input,
   //    std::unordered_multimap<int, int, std::hash<int>, std::equal_to<int>, pair_alloc>{
   //       {1, 10},
   //       {2, 20}
   // });

   do_test_success(
      input,
      std::vector<std::pair<int, int>, custom_allocator<std::pair<int, int>>>{
         {1, 10},
         {2, 20}
   });

   do_test_success(input, std::vector<int, custom_allocator<int>>{1, 10, 2, 20});
}

void test_custom_compare()
{
   constexpr auto input = "%2\r\n:1\r\n:10\r\n:2\r\n:20\r\n"sv;

   do_test_success(
      input,
      std::map<int, int, std::greater<>>{
         {1, 10},
         {2, 20}
   });

   do_test_success(
      input,
      std::multimap<int, int, std::greater<>>{
         {1, 10},
         {2, 20}
   });
}

void test_custom_hash()
{
   constexpr auto input = "%2\r\n:1\r\n:10\r\n:2\r\n:20\r\n"sv;

   do_test_success(
      input,
      std::unordered_map<int, int, custom_hash, custom_equal>{
         {1, 10},
         {2, 20}
   });

   do_test_success(
      input,
      std::unordered_multimap<int, int, custom_hash, custom_equal>{
         {1, 10},
         {2, 20}
   });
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

template <template <class...> class Map>
void test_maps_error()
{
   // Key parsing fails
   do_test_error<Map<int, int>>("%1\r\n+abc\r\n:1\r\n"sv, error::not_a_number);
   do_test_error<Map<int, int>>("%1\r\n#t\r\n:1\r\n"sv, error::not_a_number);
   do_test_error<Map<int, int>>("%1\r\n_\r\n:1\r\n"sv, error::resp3_null);
   // TODO: I'm not convinced that this is the right error code
   do_test_error<Map<int, int>>("%1\r\n*1\r\n:1\r\n:2\r\n"sv, error::expects_resp3_map);
   // TODO: this should fail. Today it tries to flatten. This yields {{1, 2}, {3, 0}})
   // do_test_error<Map<int, int>>("%1\r\n%1\r\n:1\r\n:2\r\n:3\r\n"sv, error::nested_aggregate_not_supported);

   // Value parsing fails
   do_test_error<Map<int, int>>("%1\r\n:1\r\n+abc\r\n"sv, error::not_a_number);
   do_test_error<Map<int, int>>("%1\r\n:1\r\n#t\r\n"sv, error::not_a_number);
   do_test_error<Map<int, int>>("%1\r\n:1\r\n_\r\n"sv, error::resp3_null);
   // TODO: see above
   do_test_error<Map<int, int>>("%1\r\n:1\r\n*1\r\n:2\r\n"sv, error::expects_resp3_map);
   // do_test_error<Map<int, int>>("%1\r\n:1\r\n%1\r\n:2\r\n:3\r\n"sv, error::nested_aggregate_not_supported);

   // Unrelated RESP3 types. Use strings as keys and values because they accept all types
   using string_map = Map<std::string, std::string>;

   // aggregates, even with an even number of elements
   do_test_error<string_map>("*2\r\n+ab\r\n+cd\r\n"sv, error::expects_resp3_map);  // array
   do_test_error<string_map>(">2\r\n+ab\r\n+cd\r\n"sv, error::expects_resp3_map);  // push
   do_test_error<string_map>("~2\r\n+ab\r\n+cd\r\n"sv, error::expects_resp3_map);  // set

   // simple types
   do_test_error<string_map>("+ab\r\n"sv, error::expects_resp3_map);            // simple_string
   do_test_error<string_map>(":42\r\n"sv, error::expects_resp3_map);            // number
   do_test_error<string_map>(",4.2\r\n"sv, error::expects_resp3_map);           // doublean
   do_test_error<string_map>("#t\r\n"sv, error::expects_resp3_map);             // boolean
   do_test_error<string_map>("(1234\r\n"sv, error::expects_resp3_map);          // big_number
   do_test_error<string_map>("=7\r\ntxt:abc\r\n"sv, error::expects_resp3_map);  // verbatim_string
   do_test_error<string_map>("$2\r\nab\r\n"sv, error::expects_resp3_map);       // blob_string
   // TODO: streamed strings are accepted as if they were a map:
   // the streamed_string node has depth 1 and is not an aggregate
   // do_test_error<string_map>("$?\r\n;2\r\nab\r\n;2\r\ncd\r\n;0\r\n"sv, error::expects_resp3_map);  // streamed_string
   do_test_error<string_map>(";2\r\nab\r\n"sv, error::expects_resp3_map);  // streamed_string_part
}

}  // namespace

int main()
{
   test_maps<std::map>();
   test_maps<std::unordered_map>();
   test_maps<std::multimap>();
   test_maps<std::unordered_multimap>();
   test_maps<vector_of_pairs>();
   test_duplicate_keys();
   test_several_messages<std::map>();
   test_several_messages<std::unordered_map>();
   test_several_messages<std::multimap>();
   test_several_messages<std::unordered_multimap>();
   test_several_messages<vector_of_pairs>();
   test_attribute();
   test_custom_allocator();
   test_custom_compare();
   test_custom_hash();

   test_maps_error<std::map>();
   test_maps_error<std::unordered_map>();
   test_maps_error<std::multimap>();
   test_maps_error<std::unordered_multimap>();
   test_maps_error<vector_of_pairs>();

   return boost::report_errors();
}
